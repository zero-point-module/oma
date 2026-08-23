#ifndef OMA_GATT_CONTROLLER_H
#define OMA_GATT_CONTROLLER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "oma_ble_fragment.h"

#define OMA_GATT_STATUS_BYTES 26U
#define OMA_GATT_QUEUE_CAPACITY 8U
#define OMA_GATT_CONN_NONE UINT16_MAX
#define OMA_GATT_NOTIFY_RETRIES 2U
#define OMA_GATT_ACK_TIMEOUT_MS 3000U
#define OMA_GATT_FRAME_RETRIES 2U

typedef enum {
    OMA_GATT_OK = 0,
    OMA_GATT_MORE,
    OMA_GATT_DUPLICATE,
    OMA_GATT_COMMAND_QUEUED,
    OMA_GATT_FRAME_SENT,
    OMA_GATT_AWAITING_ACK,
    OMA_GATT_ACK_CONSUMED,
    OMA_GATT_ERROR_QUEUED,
    OMA_GATT_ACK_TIMEOUT,
    OMA_GATT_QUEUE_EMPTY,
    OMA_GATT_QUEUE_FULL,
    OMA_GATT_NOT_CONNECTED,
    OMA_GATT_WRONG_CONNECTION,
    OMA_GATT_NOT_SUBSCRIBED,
    OMA_GATT_NOTIFY_IN_FLIGHT,
    OMA_GATT_NOTIFY_FAILED,
    OMA_GATT_REJECTED,
    OMA_GATT_EXPIRED,
    OMA_GATT_INVALID_STATUS,
    OMA_GATT_INVALID_OFFSET,
    OMA_GATT_OUTPUT_TOO_SMALL,
} oma_gatt_result_t;

typedef struct {
    uint32_t connection_generation;
    uint16_t length;
    uint8_t bytes[OMA_FRAME_MAX_BYTES];
} oma_gatt_frame_slot_t;

typedef struct {
    oma_gatt_result_t result;
    oma_ble_status_t fragment_status;
    oma_protocol_status_t protocol_status;
} oma_gatt_write_outcome_t;

typedef struct {
    uint8_t inbound_dropped;
    uint8_t outbound_dropped;
    bool partial_receive_dropped;
    bool active_notification_dropped;
} oma_gatt_disconnect_report_t;

typedef struct {
    uint16_t conn_handle;
    uint32_t connection_generation;
    bool event_subscribed;
    uint8_t status[OMA_GATT_STATUS_BYTES];
    oma_ble_reassembler_t inbound_reassembler;
    uint8_t command_frame[OMA_FRAME_MAX_BYTES];
    oma_gatt_frame_slot_t inbound[OMA_GATT_QUEUE_CAPACITY];
    uint8_t inbound_head;
    uint8_t inbound_count;
    oma_gatt_frame_slot_t outbound[OMA_GATT_QUEUE_CAPACITY];
    uint8_t outbound_head;
    uint8_t outbound_count;
    bool tx_active;
    bool notify_in_flight;
    uint16_t tx_transfer_id;
    uint8_t tx_fragment_index;
    uint8_t tx_fragment_count;
    uint8_t tx_fragment_retry_count;
    bool tx_awaiting_ack;
    uint8_t tx_frame_retry_count;
    uint32_t tx_ack_deadline_ms;
} oma_gatt_controller_t;

void oma_gatt_controller_init(oma_gatt_controller_t *controller);
oma_gatt_result_t oma_gatt_on_connect(oma_gatt_controller_t *controller, uint16_t conn_handle);
oma_gatt_disconnect_report_t oma_gatt_on_disconnect(
    oma_gatt_controller_t *controller,
    uint16_t conn_handle
);
oma_gatt_result_t oma_gatt_set_status(
    oma_gatt_controller_t *controller,
    const uint8_t status[OMA_GATT_STATUS_BYTES]
);
oma_gatt_result_t oma_gatt_read_status(
    const oma_gatt_controller_t *controller,
    uint16_t offset,
    const uint8_t **bytes,
    uint16_t *length
);
oma_gatt_write_outcome_t oma_gatt_command_write(
    oma_gatt_controller_t *controller,
    uint16_t conn_handle,
    uint32_t now_ms,
    const uint8_t *value,
    size_t value_length
);
oma_gatt_result_t oma_gatt_poll(oma_gatt_controller_t *controller, uint32_t now_ms);
oma_gatt_result_t oma_gatt_pop_command(
    oma_gatt_controller_t *controller,
    oma_gatt_frame_slot_t *frame
);
oma_gatt_result_t oma_gatt_queue_event(
    oma_gatt_controller_t *controller,
    const uint8_t *frame,
    size_t frame_length
);
oma_gatt_result_t oma_gatt_queue_event_for_generation(
    oma_gatt_controller_t *controller,
    uint32_t connection_generation,
    const uint8_t *frame,
    size_t frame_length
);
oma_gatt_result_t oma_gatt_set_event_subscription(
    oma_gatt_controller_t *controller,
    uint16_t conn_handle,
    bool enabled
);
oma_gatt_result_t oma_gatt_next_notification(
    oma_gatt_controller_t *controller,
    uint8_t *value,
    size_t value_capacity,
    size_t *value_length
);
oma_gatt_result_t oma_gatt_notification_tx_result(
    oma_gatt_controller_t *controller,
    uint16_t conn_handle,
    bool success
);
oma_gatt_result_t oma_gatt_notification_tx_result_at(
    oma_gatt_controller_t *controller,
    uint16_t conn_handle,
    bool success,
    uint32_t now_ms
);

#endif
