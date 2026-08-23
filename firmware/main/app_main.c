#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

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
#include "oma_command.h"
#include "oma_core.h"
#include "oma_message_id.h"
#include "oma_peer_directory.h"
#include "oma_session_tracker.h"
#include "oma_state_store.h"
#include "oma_ui_model_adapter.h"
#include "oma_ui_platform.h"

#define OMA_FIRMWARE_VERSION "0.1.0"
#define OMA_HEARTBEAT_INTERVAL_MS 5000
#define OMA_LOOP_INTERVAL_MS 20

static const char *TAG = "oma";
static oma_core_t oma_core;
static nvs_handle_t oma_nvs_handle;
static uint32_t oma_state_generation;
static uint8_t oma_state_slot;
static oma_message_id_generator_t response_message_ids;
static oma_peer_directory_t peer_directory;
static oma_ui_view_state_t ui_view;
static oma_ui_model_t last_ui_model;
static bool last_ui_model_valid;
static bool ui_available;
static oma_session_tracker_t ble_session_tracker;
static uint32_t peer_directory_generation;

typedef struct {
    oma_gatt_frame_slot_t slot;
    uint8_t response_id[OMA_MESSAGE_ID_BYTES];
    oma_frame_t frame;
    oma_peer_directory_t peer_candidate;
    oma_command_workspace_t command;
    oma_core_effects_t effects;
    uint8_t wire[OMA_FRAME_MAX_BYTES];
} oma_app_workspace_t;

/* Only the main task accesses this bounded command-processing workspace. */
static oma_app_workspace_t command_workspace;

typedef struct {
    oma_core_t candidate;
    oma_core_effects_t effects;
    uint8_t message_id[OMA_MESSAGE_ID_BYTES];
    uint8_t wire[OMA_FRAME_MAX_BYTES];
} oma_ui_action_workspace_t;

static oma_ui_action_workspace_t ui_action_workspace;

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
    oma_state_store_status_t store_result;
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

    store_result = oma_state_store_select(
        slot_a, slot_a_length, slot_b, slot_b_length,
        state, &oma_state_generation, &oma_state_slot);
    if (store_result == OMA_STATE_STORE_OK) {
        return ESP_OK;
    }
    if (store_result != OMA_STATE_STORE_NOT_FOUND) {
        ESP_LOGE(TAG, "invalid persisted Oma state: %d", store_result);
        return ESP_ERR_INVALID_STATE;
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

static bool persist_command_state(
    void *context,
    const oma_persisted_state_t *state
)
{
    const uint8_t next_slot = oma_state_slot == 0U ? 1U : 0U;
    const uint32_t next_generation = oma_state_generation + 1U;
    const char *const key = next_slot == 0U ? "state_a" : "state_b";
    const esp_err_t result = write_state_record(key, state, next_generation);

    (void)context;
    if (result == ESP_OK) {
        oma_state_slot = next_slot;
        oma_state_generation = next_generation;
        return true;
    }
    return false;
}

static bool reset_response_message_ids(void)
{
    uint8_t nonce[OMA_MESSAGE_ID_NONCE_BYTES];

    esp_fill_random(nonce, sizeof(nonce));
    return oma_message_id_generator_init(&response_message_ids, nonce) == OMA_MESSAGE_ID_OK;
}

static bool make_response_message_id(uint8_t message_id[OMA_MESSAGE_ID_BYTES])
{
    oma_message_id_status_t result =
        oma_message_id_generator_next(&response_message_ids, message_id);

    if (result == OMA_MESSAGE_ID_EXHAUSTED && reset_response_message_ids()) {
        result = oma_message_id_generator_next(&response_message_ids, message_id);
    }
    return result == OMA_MESSAGE_ID_OK;
}

static bool publish_effects(
    const oma_core_effects_t *effects,
    uint32_t connection_generation,
    uint8_t wire[OMA_FRAME_MAX_BYTES]
)
{
    uint8_t index;

    for (index = 0U; index < effects->frame_count; ++index) {
        size_t wire_length = 0U;
        if (oma_protocol_encode(
                &effects->frames[index], wire, OMA_FRAME_MAX_BYTES, &wire_length) !=
                OMA_PROTOCOL_OK ||
            oma_ble_service_queue_event(connection_generation, wire, wire_length) !=
                OMA_GATT_OK) {
            ESP_LOGW(TAG, "cannot queue protocol frame for session");
            return false;
        }
    }
    return true;
}

static void update_ble_status(void)
{
    uint8_t status[OMA_CORE_STATUS_BYTES];

    if (oma_core_write_status(&oma_core, 0U, 1U, 0U,
            OMA_STATE_SCHEMA_VERSION, status) == OMA_CORE_OK) {
        (void)oma_ble_service_update_status(status);
    }
}

static esp_err_t start_oma_ui(void)
{
    oma_ble_session_t session = {0};
    oma_ui_model_t model;

    oma_peer_directory_init(&peer_directory);
    peer_directory_generation = 0U;
    oma_session_tracker_init(&ble_session_tracker);
    if (!oma_ble_service_session_snapshot(&session)) {
        return ESP_ERR_INVALID_STATE;
    }
    (void)oma_session_tracker_update(
        &ble_session_tracker, session.connected, session.generation);
    memset(&ui_view, 0, sizeof(ui_view));
    if (!oma_ui_model_build(
            &oma_core,
            &peer_directory,
            session.connected,
            &ui_view,
            (uint32_t)(esp_timer_get_time() / 1000U),
            &model)) {
        return ESP_ERR_INVALID_STATE;
    }
    if (oma_ui_platform_start(&model) != ESP_OK) {
        return ESP_FAIL;
    }
    last_ui_model = model;
    last_ui_model_valid = true;
    return ESP_OK;
}

static void update_oma_ui(uint32_t now_ms)
{
    oma_ble_session_t session = {0};
    oma_ui_model_t model;

    if (!oma_ble_service_session_snapshot(&session)) {
        return;
    }
    if (!session.connected || peer_directory_generation != session.generation) {
        ui_view.peer_select_open = false;
        if (peer_directory_generation != session.generation) {
            oma_peer_directory_init(&peer_directory);
            peer_directory_generation = 0U;
        }
    }
    if (!oma_ui_model_build(
            &oma_core,
            &peer_directory,
            session.connected,
            &ui_view,
            now_ms,
            &model)) {
        ESP_LOGE(TAG, "cannot build UI model");
        return;
    }
    if (!last_ui_model_valid || memcmp(&model, &last_ui_model, sizeof(model)) != 0) {
        if (!oma_ui_platform_render(&model)) {
            ESP_LOGW(TAG, "cannot queue UI model");
            return;
        }
        last_ui_model = model;
        last_ui_model_valid = true;
    }
}

static void set_result_view(
    uint8_t result,
    const uint8_t peer_id[OMA_ID_BYTES]
)
{
    uint8_t index;

    ui_view.peer_select_open = false;
    ui_view.result_pending = true;
    ui_view.result_peer_valid = false;
    memset(&ui_view.result_peer, 0, sizeof(ui_view.result_peer));
    if (peer_id != NULL && id_is_nonzero(peer_id)) {
        ui_view.result_peer_valid = true;
        memcpy(ui_view.result_peer.oma_id, peer_id, OMA_ID_BYTES);
        ui_view.result_peer.profile = OMA_UI_PROFILE_UNKNOWN;
        ui_view.result_peer.presence = OMA_UI_PRESENCE_OFFLINE;
        for (index = 0U; index < peer_directory.count; ++index) {
            if (memcmp(
                    peer_directory.peers[index].oma_id,
                    peer_id,
                    OMA_ID_BYTES) == 0) {
                ui_view.result_peer.presence =
                    peer_directory.peers[index].presence == OMA_PRESENCE_ONLINE ?
                        OMA_UI_PRESENCE_ONLINE :
                    peer_directory.peers[index].presence == OMA_PRESENCE_BUSY ?
                        OMA_UI_PRESENCE_BUSY : OMA_UI_PRESENCE_OFFLINE;
                break;
            }
        }
    }
    switch (result) {
        case OMA_RESULT_ACCEPTED:
            ui_view.result_scene = OMA_UI_RESULT_ACCEPTED;
            break;
        case OMA_RESULT_REJECTED:
            ui_view.result_scene = OMA_UI_RESULT_REJECTED;
            break;
        case OMA_RESULT_TIMEOUT:
            ui_view.result_scene = OMA_UI_RESULT_OTHER;
            ui_view.other_result = OMA_UI_RESULT_TIMEOUT;
            break;
        case OMA_RESULT_UNAVAILABLE:
            ui_view.result_scene = OMA_UI_RESULT_OTHER;
            ui_view.other_result = OMA_UI_RESULT_UNAVAILABLE;
            break;
        default:
            ui_view.result_scene = OMA_UI_RESULT_OTHER;
            ui_view.other_result = OMA_UI_RESULT_FAILED;
            break;
    }
}

static void process_ble_connection_state(void)
{
    oma_ble_session_t session = {0};

    if (!oma_ble_service_session_snapshot(&session)) {
        return;
    }
    if (oma_session_tracker_update(
            &ble_session_tracker, session.connected, session.generation)) {
        uint8_t cancelled_peer[OMA_ID_BYTES];
        memcpy(cancelled_peer, oma_core.active_peer_id, OMA_ID_BYTES);
        const bool interaction_cancelled =
            oma_core_cancel_active_interaction(&oma_core);

        if (interaction_cancelled) {
            set_result_view(OMA_RESULT_UNAVAILABLE, cancelled_peer);
        }
        oma_peer_directory_init(&peer_directory);
        peer_directory_generation = 0U;
        ui_view.peer_select_open = false;
        if (interaction_cancelled) {
            update_ble_status();
            ESP_LOGI(TAG, "OMA_INTERACTION_CANCELLED transport=ble");
        }
    }
}

static void process_ui_intents(uint32_t now_ms)
{
    oma_ui_intent_t intent;
    oma_ui_action_workspace_t *const workspace = &ui_action_workspace;

    while (oma_ui_platform_pop_intent(&intent)) {
        oma_ble_session_t session = {0};
        oma_core_status_t result;
        const bool session_available =
            oma_ble_service_session_snapshot(&session) && session.connected;
        const bool peer_session_current =
            session_available && peer_directory_generation == session.generation;

        switch (intent) {
            case OMA_UI_INTENT_OPEN_PEER_SELECT:
                if (peer_session_current && peer_directory.count > 0U) {
                    ui_view.peer_select_open = true;
                }
                break;
            case OMA_UI_INTENT_PREVIOUS_PEER:
                if (peer_session_current && ui_view.peer_select_open) {
                    (void)oma_peer_directory_select_previous(&peer_directory);
                }
                break;
            case OMA_UI_INTENT_NEXT_PEER:
                if (peer_session_current && ui_view.peer_select_open) {
                    (void)oma_peer_directory_select_next(&peer_directory);
                }
                break;
            case OMA_UI_INTENT_SEND_GREET:
                if (!peer_session_current ||
                    peer_directory.count == 0U ||
                    peer_directory.selected >= peer_directory.count ||
                    !make_response_message_id(workspace->message_id)) {
                    break;
                }
                workspace->candidate = oma_core;
                result = oma_core_start_greet(
                    &workspace->candidate,
                    peer_directory.peers[peer_directory.selected].oma_id,
                    workspace->message_id,
                    &workspace->effects);
                if (result == OMA_CORE_OK &&
                    publish_effects(
                        &workspace->effects, session.generation, workspace->wire)) {
                    oma_core = workspace->candidate;
                    ui_view.peer_select_open = false;
                    ui_view.result_pending = false;
                    update_ble_status();
                }
                break;
            case OMA_UI_INTENT_ACCEPT_GREET:
            case OMA_UI_INTENT_REJECT_GREET:
                if (!session_available ||
                    !make_response_message_id(workspace->message_id)) {
                    break;
                }
                workspace->candidate = oma_core;
                result = oma_core_decide(
                    &workspace->candidate,
                    intent == OMA_UI_INTENT_ACCEPT_GREET,
                    now_ms,
                    workspace->message_id,
                    &workspace->effects);
                if (result == OMA_CORE_OK &&
                    publish_effects(
                        &workspace->effects, session.generation, workspace->wire)) {
                    oma_core = workspace->candidate;
                    update_ble_status();
                }
                break;
            case OMA_UI_INTENT_DISMISS:
                ui_view.peer_select_open = false;
                ui_view.result_pending = false;
                ui_view.result_peer_valid = false;
                break;
            default:
                break;
        }
    }
}

static void process_ble_commands(void)
{
    oma_app_workspace_t *const workspace = &command_workspace;

    while (oma_ble_service_pop_command(&workspace->slot) == OMA_GATT_OK) {
        oma_command_status_t result;

        if (oma_protocol_decode(
                workspace->slot.bytes,
                workspace->slot.length,
                &workspace->frame) != OMA_PROTOCOL_OK) {
            ESP_LOGW(TAG, "queued command failed canonical validation");
            continue;
        }
        if (!make_response_message_id(workspace->response_id)) {
            ESP_LOGE(TAG, "cannot create response message id");
            continue;
        }
        if (workspace->frame.type == OMA_MESSAGE_PEER_LIST) {
            oma_peer_directory_status_t peer_result;
            bool commit_peer_list = false;

            if (!oma_ble_service_session_is_current(
                    workspace->slot.connection_generation)) {
                ESP_LOGW(TAG, "discarding stale peer list");
                continue;
            }
            workspace->peer_candidate = peer_directory;
            peer_result = oma_peer_directory_apply(
                &workspace->peer_candidate,
                oma_core.oma_id,
                &workspace->frame);

            if (peer_result == OMA_PEER_DIRECTORY_APPLIED) {
                if ((workspace->frame.flags & OMA_FLAG_ACK_REQUIRED) != 0U) {
                    commit_peer_list =
                        oma_core_make_ack_response(
                            &oma_core,
                            &workspace->frame,
                            workspace->response_id,
                            0x01U,
                            &workspace->effects) == OMA_CORE_OK &&
                        publish_effects(
                            &workspace->effects,
                            workspace->slot.connection_generation,
                            workspace->wire);
                } else {
                    commit_peer_list = oma_ble_service_session_is_current(
                        workspace->slot.connection_generation);
                }
                if (commit_peer_list && oma_ble_service_session_is_current(
                        workspace->slot.connection_generation)) {
                    peer_directory = workspace->peer_candidate;
                    peer_directory_generation = workspace->slot.connection_generation;
                    if (peer_directory.count == 0U) {
                        ui_view.peer_select_open = false;
                    }
                    ESP_LOGI(
                        TAG,
                        "OMA_PEER_LIST_APPLIED count=%u generation=%" PRIu32,
                        (unsigned int)peer_directory.count,
                        peer_directory_generation);
                } else {
                    ESP_LOGW(TAG, "peer list session changed before commit");
                }
            } else {
                ESP_LOGE(TAG, "peer list rejected: %d", peer_result);
                if ((workspace->frame.flags & OMA_FLAG_ACK_REQUIRED) != 0U &&
                    oma_core_make_error_response(
                        &oma_core,
                        &workspace->frame,
                        workspace->response_id,
                        OMA_ERROR_INTERNAL,
                        &workspace->effects) == OMA_CORE_OK) {
                    (void)publish_effects(
                        &workspace->effects,
                        workspace->slot.connection_generation,
                        workspace->wire);
                }
            }
            continue;
        }
        result = oma_command_apply(
            &oma_core,
            &workspace->frame,
            (uint32_t)(esp_timer_get_time() / 1000U),
            workspace->response_id,
            persist_command_state,
            NULL,
            &workspace->command,
            &workspace->effects);
        if (result == OMA_COMMAND_OK || result == OMA_COMMAND_ERROR_RESPONSE ||
            result == OMA_COMMAND_PERSIST_FAILED) {
            if (result == OMA_COMMAND_OK && workspace->effects.summary.valid) {
                set_result_view(
                    workspace->effects.summary.result,
                    workspace->effects.summary.peer_id);
            }
            if (workspace->effects.frame_count > 0U) {
                publish_effects(
                    &workspace->effects,
                    workspace->slot.connection_generation,
                    workspace->wire);
            }
            if (result == OMA_COMMAND_PERSIST_FAILED) {
                ESP_LOGE(TAG, "cannot persist Oma state");
            }
            update_ble_status();
        } else if (result == OMA_COMMAND_CORE_REJECTED) {
            ESP_LOGW(TAG, "command rejected without response");
        } else {
            ESP_LOGE(TAG, "command processing failed: %d", result);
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

    if (!reset_response_message_ids() ||
        load_or_create_oma_state(&persisted_state) != ESP_OK ||
        oma_state_apply_to_core(&persisted_state, &oma_core) != OMA_CORE_OK ||
        oma_core_write_status(&oma_core, 0U, 1U, 0U,
            OMA_STATE_SCHEMA_VERSION, status) != OMA_CORE_OK ||
        oma_ble_service_start(status) != ESP_OK) {
        ESP_LOGE(TAG, "OMA_SERVICE_FAILED");
        abort();
    }
    if (start_oma_ui() == ESP_OK) {
        ui_available = true;
    } else {
        ESP_LOGW(TAG, "OMA_UI_UNAVAILABLE mode=headless");
    }
    ESP_LOGI(TAG, "OMA_SERVICE_READY");

    while (true) {
        static uint64_t next_heartbeat_ms;
        const uint64_t uptime_ms = (uint64_t)esp_timer_get_time() / 1000U;

        process_ble_connection_state();
        process_ble_commands();
        if (ui_available) {
            process_ui_intents((uint32_t)uptime_ms);
        }
        (void)oma_core_tick(&oma_core, (uint32_t)uptime_ms);
        update_ble_status();
        if (ui_available) {
            update_oma_ui((uint32_t)uptime_ms);
        }
        if (uptime_ms >= next_heartbeat_ms) {
            ESP_LOGI(
                TAG,
                "OMA_HEARTBEAT uptime_ms=%" PRIu64 " internal_free=%zu psram_free=%zu",
                uptime_ms,
                heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                heap_caps_get_free_size(MALLOC_CAP_SPIRAM)
            );
            ESP_LOGI(
                TAG,
                "OMA_STACK main_high_water_words=%u",
                (unsigned int)uxTaskGetStackHighWaterMark(NULL));
            next_heartbeat_ms = uptime_ms + OMA_HEARTBEAT_INTERVAL_MS;
        }
        vTaskDelay(pdMS_TO_TICKS(OMA_LOOP_INTERVAL_MS));
    }
}
