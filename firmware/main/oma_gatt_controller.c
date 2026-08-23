#include "oma_gatt_controller.h"

#include <string.h>

static oma_gatt_write_outcome_t write_outcome(
    oma_gatt_result_t result,
    oma_ble_status_t fragment_status,
    oma_protocol_status_t protocol_status
)
{
    const oma_gatt_write_outcome_t outcome = {
        .result = result,
        .fragment_status = fragment_status,
        .protocol_status = protocol_status,
    };
    return outcome;
}

static uint32_t next_connection_generation(uint32_t current)
{
    const uint32_t next = current + 1U;
    return next == 0U ? 1U : next;
}

void oma_gatt_controller_init(oma_gatt_controller_t *controller)
{
    if (controller != NULL) {
        memset(controller, 0, sizeof(*controller));
        controller->conn_handle = OMA_GATT_CONN_NONE;
        controller->tx_transfer_id = 1U;
        oma_ble_reassembler_init(&controller->inbound_reassembler);
    }
}

oma_gatt_result_t oma_gatt_on_connect(oma_gatt_controller_t *controller, uint16_t conn_handle)
{
    if (controller == NULL || conn_handle == OMA_GATT_CONN_NONE) {
        return OMA_GATT_REJECTED;
    }
    if (controller->conn_handle != OMA_GATT_CONN_NONE) {
        return controller->conn_handle == conn_handle ? OMA_GATT_OK : OMA_GATT_WRONG_CONNECTION;
    }
    controller->conn_handle = conn_handle;
    controller->connection_generation =
        next_connection_generation(controller->connection_generation);
    controller->tx_transfer_id = 1U;
    return OMA_GATT_OK;
}

oma_gatt_disconnect_report_t oma_gatt_on_disconnect(
    oma_gatt_controller_t *controller,
    uint16_t conn_handle
)
{
    oma_gatt_disconnect_report_t report = {0};
    uint8_t saved_status[OMA_GATT_STATUS_BYTES];
    uint32_t saved_connection_generation;

    if (controller == NULL || controller->conn_handle != conn_handle) {
        return report;
    }

    report.inbound_dropped = controller->inbound_count;
    report.outbound_dropped = controller->outbound_count;
    report.partial_receive_dropped = controller->inbound_reassembler.active;
    report.active_notification_dropped = controller->notify_in_flight;
    memcpy(saved_status, controller->status, sizeof(saved_status));
    saved_connection_generation = controller->connection_generation;
    oma_gatt_controller_init(controller);
    memcpy(controller->status, saved_status, sizeof(saved_status));
    controller->connection_generation = saved_connection_generation;
    return report;
}

oma_gatt_result_t oma_gatt_set_status(
    oma_gatt_controller_t *controller,
    const uint8_t status[OMA_GATT_STATUS_BYTES]
)
{
    size_t index;
    bool nonzero_id = false;

    if (controller == NULL || status == NULL) {
        return OMA_GATT_INVALID_STATUS;
    }
    for (index = 1U; index < 17U; ++index) {
        if (status[index] != 0U) {
            nonzero_id = true;
            break;
        }
    }
    if (status[0] != OMA_PROTOCOL_VERSION || !nonzero_id ||
        (status[21] & 0xfcU) != 0U || status[22] > 100U || status[23] > 100U) {
        return OMA_GATT_INVALID_STATUS;
    }

    memcpy(controller->status, status, OMA_GATT_STATUS_BYTES);
    return OMA_GATT_OK;
}

oma_gatt_result_t oma_gatt_read_status(
    const oma_gatt_controller_t *controller,
    uint16_t offset,
    const uint8_t **bytes,
    uint16_t *length
)
{
    if (controller == NULL || bytes == NULL || length == NULL) {
        return OMA_GATT_REJECTED;
    }
    if (offset > OMA_GATT_STATUS_BYTES) {
        return OMA_GATT_INVALID_OFFSET;
    }

    *bytes = &controller->status[offset];
    *length = (uint16_t)(OMA_GATT_STATUS_BYTES - offset);
    return OMA_GATT_OK;
}

oma_gatt_write_outcome_t oma_gatt_command_write(
    oma_gatt_controller_t *controller,
    uint16_t conn_handle,
    uint32_t now_ms,
    const uint8_t *value,
    size_t value_length
)
{
    size_t frame_length = 0U;
    oma_protocol_status_t protocol_status = OMA_PROTOCOL_OK;
    oma_ble_status_t fragment_status;
    uint8_t tail;

    if (controller == NULL || controller->conn_handle == OMA_GATT_CONN_NONE) {
        return write_outcome(OMA_GATT_NOT_CONNECTED, OMA_BLE_INVALID_ARGUMENT, protocol_status);
    }
    if (conn_handle != controller->conn_handle) {
        return write_outcome(OMA_GATT_WRONG_CONNECTION, OMA_BLE_INVALID_ARGUMENT, protocol_status);
    }

    fragment_status = oma_ble_reassembler_push(
        &controller->inbound_reassembler,
        value,
        value_length,
        now_ms,
        controller->command_frame,
        sizeof(controller->command_frame),
        &frame_length,
        &protocol_status
    );
    if (fragment_status == OMA_BLE_NEED_MORE) {
        return write_outcome(OMA_GATT_MORE, fragment_status, protocol_status);
    }
    if (fragment_status == OMA_BLE_DUPLICATE) {
        return write_outcome(OMA_GATT_DUPLICATE, fragment_status, protocol_status);
    }
    if (fragment_status == OMA_BLE_FRAGMENT_TIMEOUT) {
        return write_outcome(OMA_GATT_EXPIRED, fragment_status, protocol_status);
    }
    if (fragment_status != OMA_BLE_COMPLETE) {
        return write_outcome(OMA_GATT_REJECTED, fragment_status, protocol_status);
    }
    if (controller->inbound_count >= OMA_GATT_QUEUE_CAPACITY) {
        return write_outcome(OMA_GATT_QUEUE_FULL, fragment_status, protocol_status);
    }

    tail = (uint8_t)((controller->inbound_head + controller->inbound_count) % OMA_GATT_QUEUE_CAPACITY);
    controller->inbound[tail].connection_generation = controller->connection_generation;
    controller->inbound[tail].length = (uint16_t)frame_length;
    memcpy(controller->inbound[tail].bytes, controller->command_frame, frame_length);
    ++controller->inbound_count;
    (void)oma_ble_reassembler_accept_frame(&controller->inbound_reassembler);
    return write_outcome(OMA_GATT_COMMAND_QUEUED, fragment_status, protocol_status);
}

oma_gatt_result_t oma_gatt_poll(oma_gatt_controller_t *controller, uint32_t now_ms)
{
    const oma_ble_status_t status = controller == NULL ?
        OMA_BLE_INVALID_ARGUMENT :
        oma_ble_reassembler_expire(&controller->inbound_reassembler, now_ms);

    if (status == OMA_BLE_OK) {
        return OMA_GATT_OK;
    }
    if (status == OMA_BLE_FRAGMENT_TIMEOUT) {
        return OMA_GATT_EXPIRED;
    }
    return OMA_GATT_REJECTED;
}

oma_gatt_result_t oma_gatt_pop_command(
    oma_gatt_controller_t *controller,
    oma_gatt_frame_slot_t *frame
)
{
    if (controller == NULL || frame == NULL) {
        return OMA_GATT_REJECTED;
    }
    if (controller->inbound_count == 0U) {
        return OMA_GATT_QUEUE_EMPTY;
    }

    *frame = controller->inbound[controller->inbound_head];
    controller->inbound_head = (uint8_t)((controller->inbound_head + 1U) % OMA_GATT_QUEUE_CAPACITY);
    --controller->inbound_count;
    return OMA_GATT_OK;
}

oma_gatt_result_t oma_gatt_queue_event(
    oma_gatt_controller_t *controller,
    const uint8_t *frame,
    size_t frame_length
)
{
    return controller == NULL ? OMA_GATT_REJECTED :
        oma_gatt_queue_event_for_generation(
            controller, controller->connection_generation, frame, frame_length);
}

oma_gatt_result_t oma_gatt_queue_event_for_generation(
    oma_gatt_controller_t *controller,
    uint32_t connection_generation,
    const uint8_t *frame,
    size_t frame_length
)
{
    oma_frame_t decoded;
    uint8_t tail;

    if (controller == NULL) {
        return OMA_GATT_REJECTED;
    }
    if (controller->conn_handle == OMA_GATT_CONN_NONE) {
        return OMA_GATT_NOT_CONNECTED;
    }
    if (connection_generation == 0U ||
        connection_generation != controller->connection_generation) {
        return OMA_GATT_WRONG_CONNECTION;
    }
    if (oma_protocol_decode(frame, frame_length, &decoded) != OMA_PROTOCOL_OK) {
        return OMA_GATT_REJECTED;
    }
    if (controller->outbound_count >= OMA_GATT_QUEUE_CAPACITY) {
        return OMA_GATT_QUEUE_FULL;
    }

    tail = (uint8_t)((controller->outbound_head + controller->outbound_count) % OMA_GATT_QUEUE_CAPACITY);
    controller->outbound[tail].connection_generation = connection_generation;
    controller->outbound[tail].length = (uint16_t)frame_length;
    memcpy(controller->outbound[tail].bytes, frame, frame_length);
    ++controller->outbound_count;
    return OMA_GATT_OK;
}

oma_gatt_result_t oma_gatt_set_event_subscription(
    oma_gatt_controller_t *controller,
    uint16_t conn_handle,
    bool enabled
)
{
    if (controller == NULL || controller->conn_handle == OMA_GATT_CONN_NONE) {
        return OMA_GATT_NOT_CONNECTED;
    }
    if (controller->conn_handle != conn_handle) {
        return OMA_GATT_WRONG_CONNECTION;
    }
    controller->event_subscribed = enabled;
    return OMA_GATT_OK;
}

oma_gatt_result_t oma_gatt_next_notification(
    oma_gatt_controller_t *controller,
    uint8_t *value,
    size_t value_capacity,
    size_t *value_length
)
{
    oma_gatt_frame_slot_t *slot;
    oma_ble_status_t status;

    if (controller == NULL || value == NULL || value_length == NULL) {
        return OMA_GATT_REJECTED;
    }
    if (controller->conn_handle == OMA_GATT_CONN_NONE) {
        return OMA_GATT_NOT_CONNECTED;
    }
    if (!controller->event_subscribed) {
        return OMA_GATT_NOT_SUBSCRIBED;
    }
    if (controller->notify_in_flight) {
        return OMA_GATT_NOTIFY_IN_FLIGHT;
    }
    if (controller->outbound_count == 0U) {
        return OMA_GATT_QUEUE_EMPTY;
    }

    slot = &controller->outbound[controller->outbound_head];
    if (!controller->tx_active) {
        status = oma_ble_fragment_count(slot->bytes, slot->length, &controller->tx_fragment_count);
        if (status != OMA_BLE_OK) {
            return OMA_GATT_REJECTED;
        }
        controller->tx_fragment_index = 0U;
        controller->tx_active = true;
    }

    status = oma_ble_make_fragment(
        slot->bytes,
        slot->length,
        controller->tx_transfer_id,
        controller->tx_fragment_index,
        value,
        value_capacity,
        value_length
    );
    if (status == OMA_BLE_CAPACITY_EXCEEDED) {
        return OMA_GATT_OUTPUT_TOO_SMALL;
    }
    if (status != OMA_BLE_OK) {
        return OMA_GATT_REJECTED;
    }

    controller->notify_in_flight = true;
    return OMA_GATT_OK;
}

oma_gatt_result_t oma_gatt_notification_tx_result(
    oma_gatt_controller_t *controller,
    uint16_t conn_handle,
    bool success
)
{
    if (controller == NULL || controller->conn_handle == OMA_GATT_CONN_NONE) {
        return OMA_GATT_NOT_CONNECTED;
    }
    if (controller->conn_handle != conn_handle) {
        return OMA_GATT_WRONG_CONNECTION;
    }
    if (!controller->notify_in_flight || !controller->tx_active) {
        return OMA_GATT_REJECTED;
    }

    controller->notify_in_flight = false;
    if (!success) {
        controller->outbound_head =
            (uint8_t)((controller->outbound_head + 1U) % OMA_GATT_QUEUE_CAPACITY);
        --controller->outbound_count;
        controller->tx_active = false;
        controller->tx_transfer_id = oma_ble_next_transfer_id(controller->tx_transfer_id);
        return controller->outbound_count > 0U ? OMA_GATT_MORE : OMA_GATT_NOTIFY_FAILED;
    }

    ++controller->tx_fragment_index;
    if (controller->tx_fragment_index < controller->tx_fragment_count) {
        return OMA_GATT_MORE;
    }

    controller->outbound_head =
        (uint8_t)((controller->outbound_head + 1U) % OMA_GATT_QUEUE_CAPACITY);
    --controller->outbound_count;
    controller->tx_active = false;
    controller->tx_transfer_id = oma_ble_next_transfer_id(controller->tx_transfer_id);
    return OMA_GATT_FRAME_SENT;
}
