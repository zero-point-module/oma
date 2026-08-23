#include "oma_ble_service.h"

#include <string.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "host/ble_hs.h"
#include "host/ble_hs_mbuf.h"
#include "host/util/util.h"
#include "host/ble_uuid.h"
#include "oma_gatt_poll_dispatch.h"
#include "nimble/nimble_npl.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "os/os_mbuf.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

static const char *const TAG = "oma_ble";
static const char *const OMA_DEVICE_NAME = "Oma";

static const ble_uuid128_t oma_service_uuid = BLE_UUID128_INIT(
    0xfe, 0x64, 0x1a, 0xf0, 0xe3, 0x43, 0x6f, 0x84,
    0x29, 0x5d, 0x72, 0xd1, 0xcb, 0xb9, 0x08, 0x03);
static const ble_uuid128_t oma_command_uuid = BLE_UUID128_INIT(
    0xba, 0xbe, 0xd2, 0xc3, 0xd6, 0xf6, 0x6e, 0xbf,
    0x7a, 0x55, 0x04, 0x9f, 0x75, 0x83, 0x30, 0x47);
static const ble_uuid128_t oma_event_uuid = BLE_UUID128_INIT(
    0x88, 0xce, 0x47, 0x65, 0x53, 0xc3, 0xc3, 0x87,
    0x24, 0x53, 0xfd, 0xb4, 0xc2, 0xf1, 0x7a, 0xd5);
static const ble_uuid128_t oma_status_uuid = BLE_UUID128_INIT(
    0xbb, 0x9e, 0x18, 0xfa, 0x04, 0x7d, 0xb0, 0x89,
    0x94, 0x5a, 0xf4, 0xea, 0xd1, 0x10, 0xa5, 0x33);

static oma_gatt_controller_t controller;
static StaticSemaphore_t controller_mutex_storage;
static SemaphoreHandle_t controller_mutex;
static struct ble_npl_callout receive_timeout;
static struct ble_npl_callout ack_timeout;
static struct ble_npl_event send_event;
static uint8_t own_addr_type;
static uint16_t event_value_handle;
static bool started;

static int oma_gap_event(struct ble_gap_event *event, void *argument);
static void oma_advertise(void);
static void oma_send_next_notification(void);
static void oma_schedule_notification(void);

static void oma_controller_lock(void)
{
    BaseType_t result;

    configASSERT(controller_mutex != NULL);
    result = xSemaphoreTake(controller_mutex, portMAX_DELAY);
    configASSERT(result == pdTRUE);
    (void)result;
}

static void oma_controller_unlock(void)
{
    const BaseType_t result = xSemaphoreGive(controller_mutex);

    configASSERT(result == pdTRUE);
    (void)result;
}

static uint32_t oma_now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static int oma_gatt_to_att(oma_gatt_write_outcome_t outcome)
{
    switch (outcome.result) {
    case OMA_GATT_MORE:
    case OMA_GATT_DUPLICATE:
    case OMA_GATT_COMMAND_QUEUED:
    case OMA_GATT_ACK_CONSUMED:
    case OMA_GATT_ERROR_QUEUED:
        return 0;
    case OMA_GATT_QUEUE_FULL:
        return BLE_ATT_ERR_INSUFFICIENT_RES;
    case OMA_GATT_WRONG_CONNECTION:
    case OMA_GATT_NOT_CONNECTED:
        return BLE_ATT_ERR_UNLIKELY;
    case OMA_GATT_REJECTED:
    case OMA_GATT_EXPIRED:
        return outcome.fragment_status == OMA_BLE_INVALID_FRAGMENT_LENGTH ?
            BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN : BLE_ATT_ERR_VALUE_NOT_ALLOWED;
    default:
        return BLE_ATT_ERR_UNLIKELY;
    }
}

static int oma_command_access(
    uint16_t conn_handle,
    uint16_t attr_handle,
    struct ble_gatt_access_ctxt *context,
    void *argument
)
{
    uint8_t value[OMA_BLE_GATT_VALUE_BYTES];
    uint16_t value_length;
    oma_gatt_write_outcome_t outcome;
    int result;

    (void)attr_handle;
    (void)argument;
    if (context->op != BLE_GATT_ACCESS_OP_WRITE_CHR) {
        return BLE_ATT_ERR_UNLIKELY;
    }
    if (context->offset != 0U) {
        return BLE_ATT_ERR_INVALID_OFFSET;
    }
    value_length = OS_MBUF_PKTLEN(context->om);
    if (value_length < OMA_BLE_FRAGMENT_HEADER_BYTES ||
        value_length > OMA_BLE_GATT_VALUE_BYTES) {
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    }
    result = ble_hs_mbuf_to_flat(context->om, value, sizeof(value), &value_length);
    if (result != 0) {
        return BLE_ATT_ERR_UNLIKELY;
    }

    oma_controller_lock();
    outcome = oma_gatt_command_write(
        &controller, conn_handle, oma_now_ms(), value, value_length);
    oma_controller_unlock();
    if (outcome.result == OMA_GATT_MORE) {
        result = ble_npl_callout_reset(
            &receive_timeout,
            ble_npl_time_ms_to_ticks32(OMA_BLE_REASSEMBLY_TIMEOUT_MS));
        if (result != 0) {
            oma_controller_lock();
            oma_ble_reassembler_reset(&controller.inbound_reassembler);
            oma_controller_unlock();
            return BLE_ATT_ERR_UNLIKELY;
        }
    } else if (outcome.result != OMA_GATT_DUPLICATE) {
        ble_npl_callout_stop(&receive_timeout);
    }
    if (outcome.result == OMA_GATT_ACK_CONSUMED ||
        outcome.result == OMA_GATT_ERROR_QUEUED) {
        ble_npl_callout_stop(&ack_timeout);
        oma_schedule_notification();
    }
    return oma_gatt_to_att(outcome);
}

static int oma_status_access(
    uint16_t conn_handle,
    uint16_t attr_handle,
    struct ble_gatt_access_ctxt *context,
    void *argument
)
{
    uint8_t status[OMA_GATT_STATUS_BYTES];
    const uint8_t *status_view;
    uint16_t length;
    oma_gatt_result_t result;

    (void)conn_handle;
    (void)attr_handle;
    (void)argument;
    if (context->op != BLE_GATT_ACCESS_OP_READ_CHR) {
        return BLE_ATT_ERR_UNLIKELY;
    }
    oma_controller_lock();
    /* NimBLE applies context->offset after this callback returns. */
    result = oma_gatt_read_status(&controller, 0U, &status_view, &length);
    if (result == OMA_GATT_OK) {
        memcpy(status, status_view, length);
    }
    oma_controller_unlock();
    if (result == OMA_GATT_INVALID_OFFSET) {
        return BLE_ATT_ERR_INVALID_OFFSET;
    }
    if (result != OMA_GATT_OK) {
        return BLE_ATT_ERR_UNLIKELY;
    }
    return os_mbuf_append(context->om, status, length) == 0 ?
        0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

static int oma_event_access(
    uint16_t conn_handle,
    uint16_t attr_handle,
    struct ble_gatt_access_ctxt *context,
    void *argument
)
{
    (void)conn_handle;
    (void)attr_handle;
    (void)context;
    (void)argument;
    return BLE_ATT_ERR_UNLIKELY;
}

static const struct ble_gatt_svc_def oma_services[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &oma_service_uuid.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = &oma_command_uuid.u,
                .access_cb = oma_command_access,
                .flags = BLE_GATT_CHR_F_WRITE,
            },
            {
                .uuid = &oma_event_uuid.u,
                .access_cb = oma_event_access,
                .flags = BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &event_value_handle,
            },
            {
                .uuid = &oma_status_uuid.u,
                .access_cb = oma_status_access,
                .flags = BLE_GATT_CHR_F_READ,
            },
            {0},
        },
    },
    {0},
};

static void oma_dispatch_poll_result(oma_gatt_result_t result)
{
    const oma_gatt_poll_action_t action = oma_gatt_poll_action(result);

    if (action.receive_expired) {
        ESP_LOGW(TAG, "command fragment transfer expired");
    }
    if (action.ack_timeout) {
        ESP_LOGW(TAG, "logical frame ACK timed out");
    }
    if (action.schedule_notification) {
        oma_schedule_notification();
    }
}

static void oma_receive_timeout(struct ble_npl_event *event)
{
    oma_gatt_result_t result;

    (void)event;
    oma_controller_lock();
    result = oma_gatt_poll(&controller, oma_now_ms());
    oma_controller_unlock();
    oma_dispatch_poll_result(result);
}

static void oma_ack_timeout(struct ble_npl_event *event)
{
    oma_gatt_result_t result;

    (void)event;
    oma_controller_lock();
    result = oma_gatt_poll(&controller, oma_now_ms());
    oma_controller_unlock();
    oma_dispatch_poll_result(result);
}

static void oma_advertise(void)
{
    struct ble_hs_adv_fields fields = {0};
    struct ble_hs_adv_fields response = {0};
    struct ble_gap_adv_params parameters = {0};
    int result;

    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.uuids128 = (ble_uuid128_t *)&oma_service_uuid;
    fields.num_uuids128 = 1U;
    fields.uuids128_is_complete = 1U;
    result = ble_gap_adv_set_fields(&fields);
    if (result != 0) {
        ESP_LOGE(TAG, "cannot set advertisement fields: %d", result);
        return;
    }

    response.name = (uint8_t *)OMA_DEVICE_NAME;
    response.name_len = (uint8_t)strlen(OMA_DEVICE_NAME);
    response.name_is_complete = 1U;
    result = ble_gap_adv_rsp_set_fields(&response);
    if (result != 0) {
        ESP_LOGE(TAG, "cannot set scan response: %d", result);
        return;
    }

    parameters.conn_mode = BLE_GAP_CONN_MODE_UND;
    parameters.disc_mode = BLE_GAP_DISC_MODE_GEN;
    result = ble_gap_adv_start(
        own_addr_type, NULL, BLE_HS_FOREVER, &parameters, oma_gap_event, NULL);
    if (result != 0) {
        ESP_LOGE(TAG, "cannot start advertising: %d", result);
    }
}

static void oma_send_next_notification(void)
{
    uint8_t value[OMA_BLE_GATT_VALUE_BYTES];
    size_t value_length = 0U;
    struct os_mbuf *buffer;
    oma_gatt_result_t result;
    uint16_t conn_handle;
    int notify_result;

    oma_controller_lock();
    result = oma_gatt_next_notification(
        &controller, value, sizeof(value), &value_length);
    conn_handle = controller.conn_handle;
    oma_controller_unlock();
    if (result != OMA_GATT_OK) {
        return;
    }
    buffer = ble_hs_mbuf_from_flat(value, (uint16_t)value_length);
    if (buffer == NULL) {
        oma_controller_lock();
        result = oma_gatt_notification_tx_result_at(
            &controller, conn_handle, false, oma_now_ms());
        oma_controller_unlock();
        ESP_LOGE(TAG, "cannot allocate notification buffer");
        if (result == OMA_GATT_MORE) {
            oma_schedule_notification();
        }
        return;
    }

    notify_result = ble_gatts_notify_custom(
        conn_handle, event_value_handle, buffer);
    if (notify_result != 0) {
        oma_controller_lock();
        result = controller.notify_in_flight ?
            oma_gatt_notification_tx_result_at(
                &controller, conn_handle, false, oma_now_ms()) :
            OMA_GATT_OK;
        oma_controller_unlock();
        ESP_LOGW(TAG, "notification attempt returned: %d", notify_result);
        if (result == OMA_GATT_MORE) {
            oma_schedule_notification();
        }
    }
}

static void oma_send_event(struct ble_npl_event *event)
{
    (void)event;
    oma_send_next_notification();
}

static void oma_schedule_notification(void)
{
    if (!ble_npl_event_is_queued(&send_event)) {
        ble_npl_eventq_put(nimble_port_get_dflt_eventq(), &send_event);
    }
}

static int oma_gap_event(struct ble_gap_event *event, void *argument)
{
    oma_gatt_result_t result;

    (void)argument;
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0) {
            oma_controller_lock();
            result = oma_gatt_on_connect(&controller, event->connect.conn_handle);
            oma_controller_unlock();
            if (result != OMA_GATT_OK) {
                return BLE_HS_EALREADY;
            }
        } else {
            oma_advertise();
        }
        return 0;
    case BLE_GAP_EVENT_DISCONNECT:
        ble_npl_callout_stop(&receive_timeout);
        ble_npl_callout_stop(&ack_timeout);
        oma_controller_lock();
        (void)oma_gatt_on_disconnect(
            &controller, event->disconnect.conn.conn_handle);
        oma_controller_unlock();
        oma_advertise();
        return 0;
    case BLE_GAP_EVENT_ADV_COMPLETE:
        oma_advertise();
        return 0;
    case BLE_GAP_EVENT_SUBSCRIBE:
        if (event->subscribe.attr_handle == event_value_handle) {
            oma_controller_lock();
            (void)oma_gatt_set_event_subscription(
                &controller,
                event->subscribe.conn_handle,
                event->subscribe.cur_notify != 0U);
            oma_controller_unlock();
            oma_schedule_notification();
        }
        return 0;
    case BLE_GAP_EVENT_NOTIFY_TX:
        if (event->notify_tx.attr_handle == event_value_handle &&
            event->notify_tx.indication == 0U) {
            oma_controller_lock();
            result = oma_gatt_notification_tx_result_at(
                &controller,
                event->notify_tx.conn_handle,
                event->notify_tx.status == 0,
                oma_now_ms());
            oma_controller_unlock();
            if (result == OMA_GATT_MORE || result == OMA_GATT_FRAME_SENT) {
                oma_schedule_notification();
            } else if (result == OMA_GATT_AWAITING_ACK) {
                const int timeout_result = ble_npl_callout_reset(
                    &ack_timeout,
                    ble_npl_time_ms_to_ticks32(OMA_GATT_ACK_TIMEOUT_MS));
                if (timeout_result != 0) {
                    ESP_LOGE(TAG, "cannot schedule logical ACK timeout: %d", timeout_result);
                    oma_controller_lock();
                    result = oma_gatt_poll(
                        &controller, oma_now_ms() + OMA_GATT_ACK_TIMEOUT_MS);
                    oma_controller_unlock();
                    oma_dispatch_poll_result(result);
                }
            }
        }
        return 0;
    default:
        return 0;
    }
}

static void oma_on_reset(int reason)
{
    ESP_LOGE(TAG, "NimBLE reset: %d", reason);
}

static void oma_on_sync(void)
{
    int result = ble_hs_util_ensure_addr(0);
    if (result == 0) {
        result = ble_hs_id_infer_auto(0, &own_addr_type);
    }
    if (result != 0) {
        ESP_LOGE(TAG, "cannot select BLE identity address: %d", result);
        return;
    }
    oma_advertise();
}

static void oma_host_task(void *argument)
{
    (void)argument;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

esp_err_t oma_ble_service_start(const uint8_t status[OMA_GATT_STATUS_BYTES])
{
    esp_err_t esp_result;
    int result;

    if (started) {
        return ESP_ERR_INVALID_STATE;
    }
    controller_mutex = xSemaphoreCreateMutexStatic(&controller_mutex_storage);
    if (controller_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }
    oma_gatt_controller_init(&controller);
    if (oma_gatt_set_status(&controller, status) != OMA_GATT_OK) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_result = nimble_port_init();
    if (esp_result != ESP_OK) {
        return esp_result;
    }
    ble_hs_cfg.reset_cb = oma_on_reset;
    ble_hs_cfg.sync_cb = oma_on_sync;
    ble_svc_gap_init();
    ble_svc_gatt_init();
    result = ble_gatts_count_cfg(oma_services);
    if (result == 0) {
        result = ble_gatts_add_svcs(oma_services);
    }
    if (result == 0) {
        result = ble_svc_gap_device_name_set(OMA_DEVICE_NAME);
    }
    if (result == 0) {
        result = ble_npl_callout_init(
            &receive_timeout,
            nimble_port_get_dflt_eventq(),
            oma_receive_timeout,
            &controller);
    }
    if (result == 0) {
        result = ble_npl_callout_init(
            &ack_timeout,
            nimble_port_get_dflt_eventq(),
            oma_ack_timeout,
            &controller);
    }
    if (result == 0) {
        ble_npl_event_init(&send_event, oma_send_event, &controller);
    }
    if (result != 0) {
        (void)nimble_port_deinit();
        return ESP_FAIL;
    }

    started = true;
    nimble_port_freertos_init(oma_host_task);
    return ESP_OK;
}

oma_gatt_result_t oma_ble_service_update_status(
    const uint8_t status[OMA_GATT_STATUS_BYTES]
)
{
    oma_gatt_result_t result;

    oma_controller_lock();
    result = oma_gatt_set_status(&controller, status);
    oma_controller_unlock();
    return result;
}

oma_gatt_result_t oma_ble_service_pop_command(oma_gatt_frame_slot_t *frame)
{
    oma_gatt_result_t result;

    oma_controller_lock();
    result = oma_gatt_pop_command(&controller, frame);
    oma_controller_unlock();
    return result;
}

oma_gatt_result_t oma_ble_service_queue_event(
    uint32_t connection_generation,
    const uint8_t *frame,
    size_t frame_length
)
{
    oma_gatt_result_t result;

    oma_controller_lock();
    result = oma_gatt_queue_event_for_generation(
        &controller, connection_generation, frame, frame_length);
    oma_controller_unlock();
    if (result == OMA_GATT_OK) {
        oma_schedule_notification();
    }
    return result;
}

bool oma_ble_service_is_connected(void)
{
    oma_ble_session_t session;

    return oma_ble_service_session_snapshot(&session) && session.connected;
}

bool oma_ble_service_session_snapshot(oma_ble_session_t *session)
{
    if (session == NULL || controller_mutex == NULL) {
        return false;
    }

    oma_controller_lock();
    session->connected = controller.conn_handle != OMA_GATT_CONN_NONE;
    session->generation = controller.connection_generation;
    oma_controller_unlock();
    return true;
}

bool oma_ble_service_session_is_current(uint32_t generation)
{
    bool current;

    if (generation == 0U || controller_mutex == NULL) {
        return false;
    }
    oma_controller_lock();
    current = controller.conn_handle != OMA_GATT_CONN_NONE &&
        controller.connection_generation == generation;
    oma_controller_unlock();
    return current;
}
