#include "oma_ui_platform.h"

#include <stdint.h>
#include <stdlib.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "oma_buttons.h"
#include "oma_display.h"
#include "oma_ui_key_map.h"
#include "oma_ui_startup_gate.h"

#define OMA_UI_TASK_STACK_BYTES (8U * 1024U)
#define OMA_UI_TASK_PRIORITY 2U
#define OMA_UI_HANDLER_MAX_DELAY_MS 20U
#define OMA_UI_HANDLER_MIN_DELAY_MS 1U
#define OMA_UI_KEY_QUEUE_LENGTH 16U
#define OMA_UI_INTENT_QUEUE_LENGTH 8U
#define OMA_UI_STARTUP_TIMEOUT_MS 5000U
#define OMA_UI_CANCEL_GRACE_MS 1000U

typedef struct {
    oma_ui_key_t key;
    bool pressed;
} oma_ui_key_event_t;

static const char *const TAG = "oma_ui_platform";
static oma_ui_model_t startup_model;
static StaticSemaphore_t startup_semaphore_storage;
static SemaphoreHandle_t startup_semaphore;
static TaskHandle_t ui_task_handle;
static esp_err_t startup_result = ESP_ERR_INVALID_STATE;
static oma_ui_startup_gate_t startup_gate;
static StaticQueue_t key_queue_storage;
static uint8_t key_queue_bytes[
    OMA_UI_KEY_QUEUE_LENGTH * sizeof(oma_ui_key_event_t)];
static QueueHandle_t key_queue;
static StaticQueue_t model_queue_storage;
static uint8_t model_queue_bytes[sizeof(oma_ui_model_t)];
static QueueHandle_t model_queue;
static StaticQueue_t intent_queue_storage;
static uint8_t intent_queue_bytes[
    OMA_UI_INTENT_QUEUE_LENGTH * sizeof(oma_ui_intent_t)];
static QueueHandle_t intent_queue;

static uint32_t tick_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000U);
}

static void handle_intent(oma_ui_intent_t intent, void *context)
{
    (void)context;
    ESP_LOGI(TAG, "OMA_UI_INTENT value=%u", (unsigned int)intent);
    if (xQueueSend(intent_queue, &intent, 0U) != pdTRUE) {
        ESP_LOGW(TAG, "UI intent queue full");
    }
}

static void handle_button_edge(
    oma_button_t button,
    bool pressed,
    void *context
)
{
    oma_ui_key_event_t event;

    (void)context;
    if (!oma_ui_key_from_button(button, &event.key)) {
        ESP_LOGE(TAG, "invalid physical button: %u", (unsigned int)button);
        return;
    }
    event.pressed = pressed;
    if (xQueueSend(key_queue, &event, 0U) != pdTRUE) {
        ESP_LOGW(TAG, "UI key queue full");
    }
}

static void ui_task(void *argument)
{
    lv_display_t *display = NULL;
    bool ui_initialized = false;
    uint32_t next_stack_report_ms = 0U;

    (void)argument;
    lv_init();
    lv_tick_set_cb(tick_ms);
    startup_result = oma_display_init(&display);
    if (startup_result == ESP_OK &&
        oma_ui_startup_gate_state(&startup_gate) == OMA_UI_CANCELLED) {
        goto cancelled;
    }
    if (startup_result == ESP_OK) {
        ui_initialized = oma_ui_init(handle_intent, NULL);
        if (!ui_initialized) {
            startup_result = ESP_FAIL;
        }
    }
    if (startup_result == ESP_OK) {
        oma_ui_render(&startup_model);
        if (!oma_ui_startup_gate_complete(&startup_gate, true)) {
            goto cancelled;
        }
    } else {
        (void)oma_ui_startup_gate_complete(&startup_gate, false);
    }
    if (startup_result != ESP_OK) {
        if (ui_initialized) {
            oma_ui_deinit();
        }
        oma_display_deinit();
        ESP_LOGE(TAG, "OMA_UI_FAILED error=%s", esp_err_to_name(startup_result));
    }
    xSemaphoreGive(startup_semaphore);
    if (startup_result != ESP_OK) {
        vTaskSuspend(NULL);
        return;
    }
    ESP_LOGI(TAG, "OMA_UI_READY scene=%u", (unsigned int)startup_model.scene);

    while (true) {
        oma_ui_key_event_t event;
        oma_ui_model_t model;
        uint32_t delay_ms = lv_timer_handler();
        const uint32_t now_ms = tick_ms();

        if (xQueueReceive(model_queue, &model, 0U) == pdTRUE) {
            oma_ui_render(&model);
        }
        while (xQueueReceive(key_queue, &event, 0U) == pdTRUE) {
            oma_ui_handle_key(event.key, event.pressed);
        }
        if (delay_ms < OMA_UI_HANDLER_MIN_DELAY_MS) {
            delay_ms = OMA_UI_HANDLER_MIN_DELAY_MS;
        }
        if (delay_ms > OMA_UI_HANDLER_MAX_DELAY_MS) {
            delay_ms = OMA_UI_HANDLER_MAX_DELAY_MS;
        }
        if ((int32_t)(now_ms - next_stack_report_ms) >= 0) {
            ESP_LOGI(
                TAG,
                "OMA_UI_STACK high_water_words=%u",
                (unsigned int)uxTaskGetStackHighWaterMark(NULL));
            next_stack_report_ms = now_ms + 5000U;
        }
        vTaskDelay(pdMS_TO_TICKS(delay_ms));
    }

cancelled:
    if (ui_initialized) {
        oma_ui_deinit();
    }
    oma_display_deinit();
    startup_result = ESP_ERR_TIMEOUT;
    xSemaphoreGive(startup_semaphore);
    vTaskSuspend(NULL);
}

esp_err_t oma_ui_platform_start(const oma_ui_model_t *initial_model)
{
    BaseType_t task_result;
    TaskHandle_t created_task;

    if (initial_model == NULL || ui_task_handle != NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    startup_model = *initial_model;
    startup_result = ESP_ERR_INVALID_STATE;
    oma_ui_startup_gate_init(&startup_gate);
    key_queue = xQueueCreateStatic(
        OMA_UI_KEY_QUEUE_LENGTH,
        sizeof(oma_ui_key_event_t),
        key_queue_bytes,
        &key_queue_storage);
    if (key_queue == NULL) {
        return ESP_ERR_NO_MEM;
    }
    model_queue = xQueueCreateStatic(
        1U,
        sizeof(oma_ui_model_t),
        model_queue_bytes,
        &model_queue_storage);
    intent_queue = xQueueCreateStatic(
        OMA_UI_INTENT_QUEUE_LENGTH,
        sizeof(oma_ui_intent_t),
        intent_queue_bytes,
        &intent_queue_storage);
    if (model_queue == NULL || intent_queue == NULL) {
        return ESP_ERR_NO_MEM;
    }
    startup_semaphore = xSemaphoreCreateBinaryStatic(&startup_semaphore_storage);
    if (startup_semaphore == NULL) {
        return ESP_ERR_NO_MEM;
    }
    task_result = xTaskCreate(
        ui_task,
        "oma_ui",
        OMA_UI_TASK_STACK_BYTES,
        NULL,
        OMA_UI_TASK_PRIORITY,
        &ui_task_handle);
    if (task_result != pdPASS) {
        ui_task_handle = NULL;
        return ESP_ERR_NO_MEM;
    }
    created_task = ui_task_handle;
    if (xSemaphoreTake(
            startup_semaphore,
            pdMS_TO_TICKS(OMA_UI_STARTUP_TIMEOUT_MS)) != pdTRUE) {
        const bool cancelled = oma_ui_startup_gate_cancel(&startup_gate);
        if (!cancelled) {
            (void)xSemaphoreTake(startup_semaphore, portMAX_DELAY);
            goto startup_complete;
        }
        if (xSemaphoreTake(
                startup_semaphore,
                pdMS_TO_TICKS(OMA_UI_CANCEL_GRACE_MS)) != pdTRUE) {
            ESP_LOGE(TAG, "UI startup cancellation did not complete; restarting");
            abort();
        }
        vTaskDelete(created_task);
        ui_task_handle = NULL;
        return ESP_ERR_TIMEOUT;
    }

startup_complete:
    if (startup_result != ESP_OK) {
        vTaskDelete(created_task);
        ui_task_handle = NULL;
        return startup_result;
    }
    {
        const esp_err_t button_result = oma_buttons_start(handle_button_edge, NULL);
        if (button_result != ESP_OK) {
            ESP_LOGW(
                TAG,
                "OMA_BUTTONS_UNAVAILABLE error=%s",
                esp_err_to_name(button_result));
        }
    }
    return startup_result;
}

bool oma_ui_platform_render(const oma_ui_model_t *model)
{
    return model != NULL && model_queue != NULL &&
        xQueueOverwrite(model_queue, model) == pdTRUE;
}

bool oma_ui_platform_pop_intent(oma_ui_intent_t *intent)
{
    return intent != NULL && intent_queue != NULL &&
        xQueueReceive(intent_queue, intent, 0U) == pdTRUE;
}
