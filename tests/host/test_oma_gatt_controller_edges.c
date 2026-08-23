#include <stdint.h>
#include <stdio.h>

#include "oma_gatt_controller.h"

#define CHECK(condition, name) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "FAIL %s line=%d\n", name, __LINE__); \
            return 1; \
        } \
    } while (0)

static size_t read_fixture(const char *path, uint8_t *buffer, size_t capacity)
{
    FILE *file = fopen(path, "rb");
    size_t length;

    if (file == NULL) {
        return 0U;
    }
    length = fread(buffer, 1, capacity, file);
    fclose(file);
    return length;
}

static oma_gatt_result_t write_frame(
    oma_gatt_controller_t *controller,
    uint16_t conn_handle,
    uint16_t transfer_id,
    const uint8_t *frame,
    size_t frame_length
)
{
    uint8_t count = 0U;
    uint8_t index;
    oma_gatt_result_t result = OMA_GATT_REJECTED;

    if (oma_ble_fragment_count(frame, frame_length, &count) != OMA_BLE_OK) {
        return OMA_GATT_REJECTED;
    }
    for (index = 0U; index < count; ++index) {
        uint8_t fragment[OMA_BLE_GATT_VALUE_BYTES];
        size_t fragment_length = 0U;
        oma_gatt_write_outcome_t outcome;
        if (oma_ble_make_fragment(frame, frame_length, transfer_id, index, fragment,
                sizeof(fragment), &fragment_length) != OMA_BLE_OK) {
            return OMA_GATT_REJECTED;
        }
        outcome = oma_gatt_command_write(
            controller, conn_handle, (uint32_t)index, fragment, fragment_length);
        result = outcome.result;
    }
    return result;
}

static int test_queues_are_bounded_and_disconnect_clears_connection_state(void)
{
    uint8_t frame[OMA_FRAME_MAX_BYTES];
    uint8_t first[OMA_BLE_GATT_VALUE_BYTES];
    uint8_t notification[OMA_BLE_GATT_VALUE_BYTES];
    size_t first_length = 0U;
    size_t notification_length = 0U;
    size_t frame_length;
    uint8_t index;
    oma_gatt_controller_t controller;
    oma_gatt_disconnect_report_t report;

    frame_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin", frame, sizeof(frame));
    oma_gatt_controller_init(&controller);
    CHECK(oma_gatt_on_connect(&controller, 11U) == OMA_GATT_OK, "connect");

    for (index = 0U; index < OMA_GATT_QUEUE_CAPACITY; ++index) {
        CHECK(write_frame(&controller, 11U, (uint16_t)(index + 1U), frame, frame_length) ==
              OMA_GATT_COMMAND_QUEUED, "fill inbound queue");
    }
    CHECK(write_frame(&controller, 11U, 9U, frame, frame_length) == OMA_GATT_QUEUE_FULL,
          "reject ninth command");

    CHECK(oma_ble_make_fragment(frame, frame_length, 10U, 0U, first, sizeof(first), &first_length) ==
          OMA_BLE_OK, "make partial");
    CHECK(oma_gatt_command_write(&controller, 11U, 0U, first, first_length).result == OMA_GATT_MORE,
          "start partial");
    CHECK(oma_gatt_queue_event(&controller, frame, frame_length) == OMA_GATT_OK, "queue event");
    CHECK(oma_gatt_set_event_subscription(&controller, 11U, true) == OMA_GATT_OK, "subscribe");
    CHECK(oma_gatt_next_notification(&controller, notification, sizeof(notification),
          &notification_length) == OMA_GATT_OK, "start notify");

    report = oma_gatt_on_disconnect(&controller, 11U);
    CHECK(report.inbound_dropped == OMA_GATT_QUEUE_CAPACITY, "inbound disconnect report");
    CHECK(report.outbound_dropped == 1U, "outbound disconnect report");
    CHECK(report.partial_receive_dropped, "partial disconnect report");
    CHECK(report.active_notification_dropped, "notify disconnect report");
    CHECK(controller.conn_handle == OMA_GATT_CONN_NONE && !controller.event_subscribed &&
          controller.inbound_count == 0U && controller.outbound_count == 0U &&
          !controller.inbound_reassembler.active && !controller.notify_in_flight,
          "disconnect clears state");
    CHECK(oma_gatt_notification_tx_result(&controller, 11U, true) == OMA_GATT_NOT_CONNECTED,
          "stale tx ignored");
    CHECK(oma_gatt_on_connect(&controller, 12U) == OMA_GATT_OK && controller.tx_transfer_id == 1U,
          "reconnect resets transfer id");
    return 0;
}

static int test_poll_expires_partial_command_at_3000_ms(void)
{
    uint8_t frame[OMA_FRAME_MAX_BYTES];
    uint8_t fragment[OMA_BLE_GATT_VALUE_BYTES];
    size_t fragment_length = 0U;
    oma_gatt_controller_t controller;
    const size_t frame_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin", frame, sizeof(frame));

    oma_gatt_controller_init(&controller);
    CHECK(oma_gatt_on_connect(&controller, 13U) == OMA_GATT_OK, "timeout connect");
    CHECK(oma_ble_make_fragment(frame, frame_length, 1U, 0U, fragment, sizeof(fragment),
          &fragment_length) == OMA_BLE_OK, "timeout fragment");
    CHECK(oma_gatt_command_write(&controller, 13U, 0U, fragment, fragment_length).result ==
          OMA_GATT_MORE, "timeout start");
    CHECK(oma_gatt_poll(&controller, 2999U) == OMA_GATT_OK, "timeout before deadline");
    CHECK(oma_gatt_poll(&controller, 3000U) == OMA_GATT_EXPIRED, "timeout at deadline");
    CHECK(!controller.inbound_reassembler.active, "timeout clears partial");
    return 0;
}

int main(void)
{
    if (test_queues_are_bounded_and_disconnect_clears_connection_state() != 0 ||
        test_poll_expires_partial_command_at_3000_ms() != 0) {
        return 1;
    }

    puts("PASS oma GATT controller edge tests");
    return 0;
}
