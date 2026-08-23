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

static int test_retries_final_fragment_after_inbound_queue_has_space(void)
{
    uint8_t frame[OMA_FRAME_MAX_BYTES];
    uint8_t final_fragment[OMA_BLE_GATT_VALUE_BYTES];
    size_t final_fragment_length = 0U;
    size_t frame_length;
    uint8_t count = 0U;
    uint8_t index;
    oma_gatt_controller_t controller;
    oma_gatt_frame_slot_t queued;

    frame_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin", frame, sizeof(frame));
    oma_gatt_controller_init(&controller);
    CHECK(oma_gatt_on_connect(&controller, 14U) == OMA_GATT_OK, "retry connect");
    for (index = 0U; index < OMA_GATT_QUEUE_CAPACITY; ++index) {
        CHECK(write_frame(&controller, 14U, (uint16_t)(index + 1U), frame, frame_length) ==
              OMA_GATT_COMMAND_QUEUED, "retry fill inbound queue");
    }
    CHECK(oma_ble_fragment_count(frame, frame_length, &count) == OMA_BLE_OK,
          "retry fragment count");
    for (index = 0U; index < count; ++index) {
        oma_gatt_write_outcome_t outcome;

        CHECK(oma_ble_make_fragment(frame, frame_length, 9U, index, final_fragment,
              sizeof(final_fragment), &final_fragment_length) == OMA_BLE_OK,
              "retry make fragment");
        outcome = oma_gatt_command_write(
            &controller, 14U, (uint32_t)index, final_fragment, final_fragment_length);
        CHECK(outcome.result == (index + 1U < count ? OMA_GATT_MORE : OMA_GATT_QUEUE_FULL),
              "retry initial write");
    }

    CHECK(oma_gatt_pop_command(&controller, &queued) == OMA_GATT_OK, "retry make queue space");
    CHECK(oma_gatt_command_write(&controller, 14U, count, final_fragment,
          final_fragment_length).result == OMA_GATT_COMMAND_QUEUED,
          "retry final fragment queues command");
    return 0;
}

static int test_rejects_events_while_disconnected(void)
{
    uint8_t frame[OMA_FRAME_MAX_BYTES];
    uint8_t notification[OMA_BLE_GATT_VALUE_BYTES];
    size_t notification_length = 0U;
    oma_gatt_controller_t controller;
    const size_t frame_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin", frame, sizeof(frame));

    oma_gatt_controller_init(&controller);
    CHECK(oma_gatt_queue_event(&controller, frame, frame_length) == OMA_GATT_NOT_CONNECTED,
          "disconnected event rejected");
    CHECK(oma_gatt_on_connect(&controller, 15U) == OMA_GATT_OK, "disconnected event connect");
    CHECK(oma_gatt_set_event_subscription(&controller, 15U, true) == OMA_GATT_OK,
          "disconnected event subscribe");
    CHECK(oma_gatt_next_notification(&controller, notification, sizeof(notification),
          &notification_length) == OMA_GATT_QUEUE_EMPTY,
          "disconnected event does not survive connect");
    return 0;
}

static int test_notification_failure_reports_more_when_event_is_pending(void)
{
    uint8_t frame[OMA_FRAME_MAX_BYTES];
    uint8_t notification[OMA_BLE_GATT_VALUE_BYTES];
    size_t notification_length = 0U;
    oma_gatt_controller_t controller;
    const size_t frame_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin", frame, sizeof(frame));

    oma_gatt_controller_init(&controller);
    CHECK(oma_gatt_on_connect(&controller, 16U) == OMA_GATT_OK, "notify failure connect");
    CHECK(oma_gatt_set_event_subscription(&controller, 16U, true) == OMA_GATT_OK,
          "notify failure subscribe");
    CHECK(oma_gatt_queue_event(&controller, frame, frame_length) == OMA_GATT_OK,
          "notify failure queue first");
    CHECK(oma_gatt_queue_event(&controller, frame, frame_length) == OMA_GATT_OK,
          "notify failure queue second");
    CHECK(oma_gatt_next_notification(&controller, notification, sizeof(notification),
          &notification_length) == OMA_GATT_OK, "notify failure start first");
    CHECK(oma_gatt_notification_tx_result(&controller, 16U, false) == OMA_GATT_MORE,
          "notify failure reports pending event");
    CHECK(oma_gatt_next_notification(&controller, notification, sizeof(notification),
          &notification_length) == OMA_GATT_OK && notification[2] == 0U &&
          notification[3] == 2U && notification[4] == 0U,
          "notify failure advances to next event");
    return 0;
}

static int test_rejects_response_from_prior_connection_generation(void)
{
    uint8_t frame[OMA_FRAME_MAX_BYTES];
    oma_gatt_controller_t controller;
    oma_gatt_frame_slot_t command;
    const size_t frame_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin", frame, sizeof(frame));

    oma_gatt_controller_init(&controller);
    CHECK(oma_gatt_on_connect(&controller, 17U) == OMA_GATT_OK, "generation first connect");
    CHECK(write_frame(&controller, 17U, 1U, frame, frame_length) == OMA_GATT_COMMAND_QUEUED,
          "generation queue command");
    CHECK(oma_gatt_pop_command(&controller, &command) == OMA_GATT_OK,
          "generation pop command");
    CHECK(command.connection_generation != 0U, "generation command stamp");
    (void)oma_gatt_on_disconnect(&controller, 17U);
    CHECK(oma_gatt_on_connect(&controller, 18U) == OMA_GATT_OK, "generation reconnect");
    CHECK(oma_gatt_queue_event_for_generation(
              &controller, command.connection_generation, frame, frame_length) ==
              OMA_GATT_WRONG_CONNECTION,
          "generation stale response rejected");
    CHECK(controller.outbound_count == 0U, "generation stale response not queued");
    return 0;
}

int main(void)
{
    if (test_queues_are_bounded_and_disconnect_clears_connection_state() != 0 ||
        test_poll_expires_partial_command_at_3000_ms() != 0 ||
        test_retries_final_fragment_after_inbound_queue_has_space() != 0 ||
        test_rejects_events_while_disconnected() != 0 ||
        test_notification_failure_reports_more_when_event_is_pending() != 0 ||
        test_rejects_response_from_prior_connection_generation() != 0) {
        return 1;
    }

    puts("PASS oma GATT controller edge tests");
    return 0;
}
