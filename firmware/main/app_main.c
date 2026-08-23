#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#include "esp_chip_info.h"
#include "esp_err.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_idf_version.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "oma_ble_service.h"
#include "oma_boot_gate.h"
#include "oma_core.h"
#include "oma_state_store.h"

#define OMA_FIRMWARE_VERSION "0.1.0"
#define OMA_HEARTBEAT_INTERVAL_MS 5000
#define OMA_LOOP_INTERVAL_MS 20

static const char *TAG = "oma";
static oma_core_t oma_core;
static nvs_handle_t oma_nvs_handle;
static uint32_t oma_state_generation;
static uint8_t oma_state_slot;

typedef struct {
    oma_gatt_frame_slot_t slot;
    uint8_t response_id[OMA_MESSAGE_ID_BYTES];
    oma_frame_t frame;
    oma_core_effects_t effects;
    oma_persisted_state_t state_before;
    oma_persisted_state_t state_after;
} oma_command_workspace_t;

static oma_command_workspace_t oma_command_workspace;

static bool id_is_nonzero(const uint8_t oma_id[OMA_ID_BYTES])
{
    size_t index;

    for (index = 0U; index < OMA_ID_BYTES; ++index) {
        if (oma_id[index] != 0U) {
            return true;
        }
    }
    return false;
}

static esp_err_t read_state_record(
    const char *key,
    uint8_t record[OMA_STATE_RECORD_BYTES],
    size_t *length
)
{
    esp_err_t result;

    *length = OMA_STATE_RECORD_BYTES;
    result = nvs_get_blob(oma_nvs_handle, key, record, length);
    if (result == ESP_ERR_NVS_NOT_FOUND) {
        *length = 0U;
        return ESP_OK;
    }
    if (result == ESP_ERR_NVS_INVALID_LENGTH) {
        return ESP_OK;
    }
    return result;
}

static esp_err_t write_state_record(
    const char *key,
    const oma_persisted_state_t *state,
    uint32_t generation
)
{
    uint8_t record[OMA_STATE_RECORD_BYTES];

    if (oma_state_record_encode(state, generation, record, sizeof(record)) !=
        OMA_STATE_STORE_OK) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t result = nvs_set_blob(oma_nvs_handle, key, record, sizeof(record));
    return result == ESP_OK ? nvs_commit(oma_nvs_handle) : result;
}

static esp_err_t load_or_create_oma_state(oma_persisted_state_t *state)
{
    uint8_t slot_a[OMA_STATE_RECORD_BYTES];
    uint8_t slot_b[OMA_STATE_RECORD_BYTES];
    size_t slot_a_length;
    size_t slot_b_length;
    esp_err_t result = nvs_flash_init();

    if (result != ESP_OK) {
        return result;
    }
    result = nvs_open("oma", NVS_READWRITE, &oma_nvs_handle);
    if (result != ESP_OK) {
        return result;
    }
    result = read_state_record("state_a", slot_a, &slot_a_length);
    if (result == ESP_OK) {
        result = read_state_record("state_b", slot_b, &slot_b_length);
    }
    if (result != ESP_OK) {
        return result;
    }

    if (oma_state_store_select(
            slot_a, slot_a_length, slot_b, slot_b_length,
            state, &oma_state_generation, &oma_state_slot) == OMA_STATE_STORE_OK) {
        return ESP_OK;
    }

    memset(state, 0, sizeof(*state));
    do {
        esp_fill_random(state->oma_id, OMA_ID_BYTES);
    } while (!id_is_nonzero(state->oma_id));
    state->mood = 50U;
    state->energy = 50U;
    oma_state_generation = 1U;
    oma_state_slot = 0U;
    return write_state_record("state_a", state, oma_state_generation);
}

static esp_err_t persist_core_state(void)
{
    oma_persisted_state_t state;
    const uint8_t next_slot = oma_state_slot == 0U ? 1U : 0U;
    const uint32_t next_generation = oma_state_generation + 1U;
    const char *const key = next_slot == 0U ? "state_a" : "state_b";
    esp_err_t result;

    oma_state_from_core(&oma_core, &state);
    result = write_state_record(key, &state, next_generation);
    if (result == ESP_OK) {
        oma_state_slot = next_slot;
        oma_state_generation = next_generation;
    }
    return result;
}

static void make_response_message_id(uint8_t message_id[OMA_MESSAGE_ID_BYTES])
{
    esp_fill_random(message_id, OMA_MESSAGE_ID_BYTES);
}

static void publish_effects(
    const oma_core_effects_t *effects,
    uint32_t connection_generation
)
{
    uint8_t wire[OMA_FRAME_MAX_BYTES];
    uint8_t index;

    for (index = 0U; index < effects->frame_count; ++index) {
        size_t wire_length = 0U;
        if (oma_protocol_encode(
                &effects->frames[index], wire, sizeof(wire), &wire_length) != OMA_PROTOCOL_OK ||
            oma_ble_service_queue_event(connection_generation, wire, wire_length) != OMA_GATT_OK) {
            ESP_LOGW(TAG, "cannot queue protocol response");
        }
    }
}

static void update_ble_status(void)
{
    uint8_t status[OMA_CORE_STATUS_BYTES];

    if (oma_core_write_status(&oma_core, 0U, 1U, 0U,
            OMA_STATE_SCHEMA_VERSION, status) == OMA_CORE_OK) {
        (void)oma_ble_service_update_status(status);
    }
}

static void process_ble_commands(void)
{
    oma_command_workspace_t *const workspace = &oma_command_workspace;

    while (oma_ble_service_pop_command(&workspace->slot) == OMA_GATT_OK) {
        oma_core_status_t result;

        ESP_LOGI(TAG, "BLE_COMMAND dequeued generation=%" PRIu32, workspace->slot.connection_generation);

        if (oma_protocol_decode(
                workspace->slot.bytes,
                workspace->slot.length,
                &workspace->frame) != OMA_PROTOCOL_OK) {
            ESP_LOGW(TAG, "queued command failed canonical validation");
            continue;
        }
        make_response_message_id(workspace->response_id);
        oma_state_from_core(&oma_core, &workspace->state_before);
        result = oma_core_receive_frame(
            &oma_core,
            &workspace->frame,
            (uint32_t)(esp_timer_get_time() / 1000U),
            workspace->response_id,
            &workspace->effects);
        if (result == OMA_CORE_OK) {
            oma_state_from_core(&oma_core, &workspace->state_after);
            if (memcmp(
                    &workspace->state_before,
                    &workspace->state_after,
                    sizeof(workspace->state_before)) != 0 &&
                persist_core_state() != ESP_OK) {
                ESP_LOGE(TAG, "cannot persist Oma state");
            }
            publish_effects(
                &workspace->effects,
                workspace->slot.connection_generation);
            ESP_LOGI(TAG, "BLE_COMMAND effects=%u", workspace->effects.frame_count);
            update_ble_status();
        } else {
            ESP_LOGW(TAG, "command rejected by core: %d", result);
        }
    }
}

static const char *reset_reason_name(esp_reset_reason_t reason)
{
    switch (reason) {
        case ESP_RST_POWERON:
            return "power_on";
        case ESP_RST_SW:
            return "software";
        case ESP_RST_PANIC:
            return "panic";
        case ESP_RST_INT_WDT:
            return "interrupt_watchdog";
        case ESP_RST_TASK_WDT:
            return "task_watchdog";
        case ESP_RST_WDT:
            return "watchdog";
        case ESP_RST_BROWNOUT:
            return "brownout";
        case ESP_RST_EXT:
            return "external";
        default:
            return "other";
    }
}

void app_main(void)
{
    esp_chip_info_t chip_info = {0};
    uint32_t flash_bytes = 0;
    oma_persisted_state_t persisted_state;
    uint8_t status[OMA_CORE_STATUS_BYTES];

    esp_chip_info(&chip_info);
    const esp_err_t flash_error = esp_flash_get_size(NULL, &flash_bytes);

    const size_t psram_bytes = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
    const size_t psram_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    const size_t internal_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    const oma_boot_facts_t boot_facts = {
        .target_is_esp32s3 = chip_info.model == CHIP_ESP32S3,
        .flash_query_ok = flash_error == ESP_OK,
        .flash_bytes = flash_bytes,
        .psram_bytes = psram_bytes,
    };
    const oma_boot_status_t boot_status = oma_boot_gate_check(&boot_facts);

    ESP_LOGI(TAG, "Oma recovery shell");
    ESP_LOGI(TAG, "idf_version=%s", esp_get_idf_version());
    ESP_LOGI(TAG, "reset_reason=%s", reset_reason_name(esp_reset_reason()));
    ESP_LOGI(TAG, "cores=%u revision=%u", chip_info.cores, chip_info.revision);
    ESP_LOGI(TAG, "flash_bytes=%" PRIu32, flash_bytes);
    ESP_LOGI(TAG, "psram_bytes=%zu psram_free=%zu", psram_bytes, psram_free);
    ESP_LOGI(TAG, "internal_free=%zu", internal_free);

    if (boot_status != OMA_BOOT_READY) {
        ESP_LOGE(
            TAG,
            "OMA_BOOT_FAILED status=%d flash_error=%s flash_bytes=%" PRIu32 " psram_bytes=%zu",
            boot_status,
            esp_err_to_name(flash_error),
            flash_bytes,
            psram_bytes
        );
        abort();
    }

    ESP_LOGI(
        TAG,
        "OMA_BOOT_READY protocol=%u firmware=%s target=esp32s3 flash_bytes=%" PRIu32 " psram_bytes=%zu",
        OMA_PROTOCOL_VERSION,
        OMA_FIRMWARE_VERSION,
        flash_bytes,
        psram_bytes
    );

    if (load_or_create_oma_state(&persisted_state) != ESP_OK ||
        oma_state_apply_to_core(&persisted_state, &oma_core) != OMA_CORE_OK ||
        oma_core_write_status(&oma_core, 0U, 1U, 0U,
            OMA_STATE_SCHEMA_VERSION, status) != OMA_CORE_OK ||
        oma_ble_service_start(status) != ESP_OK) {
        ESP_LOGE(TAG, "OMA_SERVICE_FAILED");
        abort();
    }
    ESP_LOGI(TAG, "OMA_SERVICE_READY");

    while (true) {
        static uint64_t next_heartbeat_ms;
        const uint64_t uptime_ms = (uint64_t)esp_timer_get_time() / 1000U;

        process_ble_commands();
        (void)oma_core_tick(&oma_core, (uint32_t)uptime_ms);
        update_ble_status();
        if (uptime_ms >= next_heartbeat_ms) {
            ESP_LOGI(
                TAG,
                "OMA_HEARTBEAT uptime_ms=%" PRIu64 " internal_free=%zu psram_free=%zu",
                uptime_ms,
                heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                heap_caps_get_free_size(MALLOC_CAP_SPIRAM)
            );
            next_heartbeat_ms = uptime_ms + OMA_HEARTBEAT_INTERVAL_MS;
        }
        vTaskDelay(pdMS_TO_TICKS(OMA_LOOP_INTERVAL_MS));
    }
}
