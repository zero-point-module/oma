#include <stdint.h>
#include <stdio.h>
#include <string.h>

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

static int test_notification_failure_retries_same_fragment(void)
{
    uint8_t frame[OMA_FRAME_MAX_BYTES];
    uint8_t first_attempt[OMA_BLE_GATT_VALUE_BYTES];
    uint8_t retry_attempt[OMA_BLE_GATT_VALUE_BYTES];
    size_t first_length = 0U;
    size_t retry_length = 0U;
    oma_gatt_controller_t controller;
    const size_t frame_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin", frame, sizeof(frame));

    oma_gatt_controller_init(&controller);
    CHECK(oma_gatt_on_connect(&controller, 16U) == OMA_GATT_OK, "notify retry connect");
    CHECK(oma_gatt_set_event_subscription(&controller, 16U, true) == OMA_GATT_OK,
          "notify retry subscribe");
    CHECK(oma_gatt_queue_event(&controller, frame, frame_length) == OMA_GATT_OK,
          "notify retry queue");
    CHECK(oma_gatt_next_notification(&controller, first_attempt, sizeof(first_attempt),
          &first_length) == OMA_GATT_OK, "notify retry first attempt");
    CHECK(oma_gatt_notification_tx_result(&controller, 16U, false) == OMA_GATT_MORE,
          "notify retry first failure");
    CHECK(controller.outbound_count == 1U && controller.tx_active &&
          !controller.notify_in_flight && controller.tx_fragment_index == 0U,
          "notify retry retains frame");
    CHECK(oma_gatt_next_notification(&controller, retry_attempt, sizeof(retry_attempt),
          &retry_length) == OMA_GATT_OK && retry_length == first_length &&
          memcmp(retry_attempt, first_attempt, first_length) == 0,
          "notify retry repeats exact fragment");
    CHECK(oma_gatt_notification_tx_result(&controller, 16U, true) == OMA_GATT_MORE,
          "notify retry success advances");
    CHECK(controller.tx_fragment_index == 1U && controller.outbound_count == 1U,
          "notify retry advances one fragment");
    return 0;
}

static int test_notification_failure_drops_after_two_retries(void)
{
    uint8_t frame[OMA_FRAME_MAX_BYTES];
    uint8_t notification[OMA_BLE_GATT_VALUE_BYTES];
    size_t notification_length = 0U;
    oma_gatt_controller_t controller;
    const size_t frame_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin", frame, sizeof(frame));
    uint8_t attempt;

    oma_gatt_controller_init(&controller);
    CHECK(oma_gatt_on_connect(&controller, 19U) == OMA_GATT_OK, "notify exhaust connect");
    CHECK(oma_gatt_set_event_subscription(&controller, 19U, true) == OMA_GATT_OK,
          "notify exhaust subscribe");
    CHECK(oma_gatt_queue_event(&controller, frame, frame_length) == OMA_GATT_OK,
          "notify exhaust queue");
    for (attempt = 0U; attempt < 3U; ++attempt) {
        CHECK(oma_gatt_next_notification(&controller, notification, sizeof(notification),
              &notification_length) == OMA_GATT_OK, "notify exhaust attempt");
        CHECK(oma_gatt_notification_tx_result(&controller, 19U, false) ==
              (attempt < 2U ? OMA_GATT_MORE : OMA_GATT_NOTIFY_FAILED),
              "notify exhaust result");
    }
    CHECK(controller.outbound_count == 0U && !controller.tx_active &&
          !controller.notify_in_flight && controller.tx_transfer_id == 2U,
          "notify exhaust drops after retry budget");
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

static oma_gatt_result_t send_all_notification_fragments(
    oma_gatt_controller_t *controller,
    uint16_t conn_handle,
    uint32_t now_ms
)
{
    uint8_t value[OMA_BLE_GATT_VALUE_BYTES];
    size_t value_length;
    oma_gatt_result_t result;

    do {
        if (oma_gatt_next_notification(
                controller, value, sizeof(value), &value_length) != OMA_GATT_OK) {
            return OMA_GATT_REJECTED;
        }
        result = oma_gatt_notification_tx_result_at(
            controller, conn_handle, true, now_ms);
    } while (result == OMA_GATT_MORE);
    return result;
}

static size_t make_matching_ack(
    const uint8_t *request_bytes,
    size_t request_length,
    uint8_t *ack_bytes,
    size_t ack_capacity
)
{
    static const uint8_t ack_message_id[OMA_MESSAGE_ID_BYTES] = {0xa1U};
    oma_frame_t request;
    oma_frame_t ack = {0};
    size_t ack_length = 0U;

    if (oma_protocol_decode(request_bytes, request_length, &request) != OMA_PROTOCOL_OK) {
        return 0U;
    }
    ack.version = OMA_PROTOCOL_VERSION;
    ack.type = OMA_MESSAGE_ACK;
    ack.flags = OMA_FLAG_RESPONSE;
    memcpy(ack.message_id, ack_message_id, OMA_MESSAGE_ID_BYTES);
    memcpy(ack.destination_id, request.source_id, OMA_ID_BYTES);
    ack.payload_length = 25U;
    memcpy(ack.payload, request.source_id, OMA_ID_BYTES);
    memcpy(&ack.payload[16], request.message_id, OMA_MESSAGE_ID_BYTES);
    ack.payload[24] = 0x00U;
    return oma_protocol_encode(&ack, ack_bytes, ack_capacity, &ack_length) ==
        OMA_PROTOCOL_OK ? ack_length : 0U;
}

static int test_ack_required_frame_waits_for_matching_ack(void)
{
    uint8_t request[OMA_FRAME_MAX_BYTES];
    uint8_t ack[OMA_FRAME_MAX_BYTES];
    oma_gatt_controller_t controller;
    const size_t request_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin", request, sizeof(request));
    const size_t ack_length = make_matching_ack(
        request, request_length, ack, sizeof(ack));

    oma_gatt_controller_init(&controller);
    CHECK(request_length > 0U && ack_length > 0U, "logical ACK fixtures");
    CHECK(oma_gatt_on_connect(&controller, 20U) == OMA_GATT_OK, "logical ACK connect");
    CHECK(oma_gatt_set_event_subscription(&controller, 20U, true) == OMA_GATT_OK,
          "logical ACK subscribe");
    CHECK(oma_gatt_queue_event(&controller, request, request_length) == OMA_GATT_OK,
          "logical ACK queue request");
    CHECK(send_all_notification_fragments(&controller, 20U, 100U) ==
              OMA_GATT_AWAITING_ACK,
          "logical frame awaits ACK");
    CHECK(controller.outbound_count == 1U && controller.tx_awaiting_ack &&
          controller.tx_ack_deadline_ms == 3100U,
          "logical ACK pending state");
    CHECK(write_frame(&controller, 20U, 9U, ack, ack_length) == OMA_GATT_ACK_CONSUMED,
          "matching ACK consumed");
    CHECK(controller.outbound_count == 0U && !controller.tx_awaiting_ack &&
          controller.inbound_count == 0U,
          "matching ACK completes frame");
    return 0;
}

static int test_ack_timeout_retries_whole_frame_twice(void)
{
    uint8_t request[OMA_FRAME_MAX_BYTES];
    oma_gatt_controller_t controller;
    const size_t request_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin", request, sizeof(request));

    oma_gatt_controller_init(&controller);
    CHECK(oma_gatt_on_connect(&controller, 21U) == OMA_GATT_OK, "ACK timeout connect");
    CHECK(oma_gatt_set_event_subscription(&controller, 21U, true) == OMA_GATT_OK,
          "ACK timeout subscribe");
    CHECK(oma_gatt_queue_event(&controller, request, request_length) == OMA_GATT_OK,
          "ACK timeout queue");
    CHECK(send_all_notification_fragments(&controller, 21U, 0U) == OMA_GATT_AWAITING_ACK,
          "ACK timeout first send");
    CHECK(oma_gatt_poll(&controller, 2999U) == OMA_GATT_OK,
          "ACK timeout before first deadline");
    CHECK(oma_gatt_poll(&controller, 3000U) == OMA_GATT_MORE &&
          controller.tx_frame_retry_count == 1U && !controller.tx_awaiting_ack,
          "ACK timeout starts first retry");
    CHECK(send_all_notification_fragments(&controller, 21U, 3001U) == OMA_GATT_AWAITING_ACK,
          "ACK timeout second send");
    CHECK(oma_gatt_poll(&controller, 6001U) == OMA_GATT_MORE &&
          controller.tx_frame_retry_count == 2U,
          "ACK timeout starts second retry");
    CHECK(send_all_notification_fragments(&controller, 21U, 6002U) == OMA_GATT_AWAITING_ACK,
          "ACK timeout third send");
    CHECK(oma_gatt_poll(&controller, 9002U) == OMA_GATT_ACK_TIMEOUT,
          "ACK timeout exhausts at third deadline");
    CHECK(controller.outbound_count == 0U && !controller.tx_awaiting_ack,
          "ACK timeout drops exhausted logical frame");
    return 0;
}

static size_t make_matching_error(
    const uint8_t *request_bytes,
    size_t request_length,
    uint8_t *error_bytes,
    size_t error_capacity
)
{
    static const uint8_t error_message_id[OMA_MESSAGE_ID_BYTES] = {0xe1U};
    oma_frame_t request;
    oma_frame_t error = {0};
    size_t error_length = 0U;

    if (oma_protocol_decode(request_bytes, request_length, &request) != OMA_PROTOCOL_OK) {
        return 0U;
    }
    error.version = OMA_PROTOCOL_VERSION;
    error.type = OMA_MESSAGE_ERROR;
    error.flags = OMA_FLAG_RESPONSE;
    memcpy(error.message_id, error_message_id, OMA_MESSAGE_ID_BYTES);
    memcpy(error.destination_id, request.source_id, OMA_ID_BYTES);
    error.payload_length = 27U;
    memcpy(error.payload, request.source_id, OMA_ID_BYTES);
    memcpy(&error.payload[16], request.message_id, OMA_MESSAGE_ID_BYTES);
    error.payload[24] = 0x00U;
    error.payload[25] = OMA_ERROR_INTERNAL;
    error.payload[26] = 0U;
    return oma_protocol_encode(&error, error_bytes, error_capacity, &error_length) ==
        OMA_PROTOCOL_OK ? error_length : 0U;
}

static int test_matching_error_waits_for_inbound_capacity(void)
{
    uint8_t request[OMA_FRAME_MAX_BYTES];
    uint8_t error[OMA_FRAME_MAX_BYTES];
    oma_gatt_controller_t controller;
    uint8_t index;
    const size_t request_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin", request, sizeof(request));
    const size_t error_length = make_matching_error(
        request, request_length, error, sizeof(error));

    oma_gatt_controller_init(&controller);
    CHECK(error_length > 0U, "matching ERROR fixture");
    CHECK(oma_gatt_on_connect(&controller, 22U) == OMA_GATT_OK,
          "matching ERROR connect");
    CHECK(oma_gatt_set_event_subscription(&controller, 22U, true) == OMA_GATT_OK,
          "matching ERROR subscribe");
    CHECK(oma_gatt_queue_event(&controller, request, request_length) == OMA_GATT_OK,
          "matching ERROR queue outbound");
    CHECK(send_all_notification_fragments(&controller, 22U, 100U) ==
              OMA_GATT_AWAITING_ACK,
          "matching ERROR waits");
    for (index = 0U; index < OMA_GATT_QUEUE_CAPACITY; ++index) {
        CHECK(write_frame(
                  &controller,
                  22U,
                  (uint16_t)(30U + index),
                  request,
                  request_length) == OMA_GATT_COMMAND_QUEUED,
              "matching ERROR fills inbound");
    }
    CHECK(write_frame(&controller, 22U, 50U, error, error_length) ==
              OMA_GATT_QUEUE_FULL,
          "matching ERROR respects inbound backpressure");
    CHECK(controller.outbound_count == 1U && controller.tx_awaiting_ack,
          "matching ERROR keeps outbound pending when not queued");
    return 0;
}

static int test_ack_retry_survives_simultaneous_receive_expiry(void)
{
    uint8_t request[OMA_FRAME_MAX_BYTES];
    uint8_t first_fragment[OMA_BLE_GATT_VALUE_BYTES];
    size_t first_length = 0U;
    oma_gatt_controller_t controller;
    const size_t request_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin", request, sizeof(request));

    oma_gatt_controller_init(&controller);
    CHECK(oma_gatt_on_connect(&controller, 23U) == OMA_GATT_OK,
          "combined timeout connect");
    CHECK(oma_gatt_set_event_subscription(&controller, 23U, true) == OMA_GATT_OK,
          "combined timeout subscribe");
    CHECK(oma_gatt_queue_event(&controller, request, request_length) == OMA_GATT_OK,
          "combined timeout queue outbound");
    CHECK(send_all_notification_fragments(&controller, 23U, 0U) ==
              OMA_GATT_AWAITING_ACK,
          "combined timeout awaits ACK");
    CHECK(oma_ble_make_fragment(
              request, request_length, 61U, 0U, first_fragment,
              sizeof(first_fragment), &first_length) == OMA_BLE_OK,
          "combined timeout inbound partial");
    CHECK(oma_gatt_command_write(
              &controller, 23U, 0U, first_fragment, first_length).result == OMA_GATT_MORE,
          "combined timeout starts inbound partial");
    CHECK(oma_gatt_poll(&controller, 3000U) == OMA_GATT_MORE,
          "combined timeout preserves ACK retry");
    CHECK(!controller.inbound_reassembler.active &&
          !controller.tx_awaiting_ack && controller.tx_frame_retry_count == 1U,
          "combined timeout clears receive and advances ACK retry");
    return 0;
}

int main(void)
{
    if (test_queues_are_bounded_and_disconnect_clears_connection_state() != 0 ||
        test_poll_expires_partial_command_at_3000_ms() != 0 ||
        test_retries_final_fragment_after_inbound_queue_has_space() != 0 ||
        test_rejects_events_while_disconnected() != 0 ||
        test_notification_failure_retries_same_fragment() != 0 ||
        test_notification_failure_drops_after_two_retries() != 0 ||
        test_rejects_response_from_prior_connection_generation() != 0 ||
        test_ack_required_frame_waits_for_matching_ack() != 0 ||
        test_ack_timeout_retries_whole_frame_twice() != 0 ||
        test_matching_error_waits_for_inbound_capacity() != 0 ||
        test_ack_retry_survives_simultaneous_receive_expiry() != 0) {
        return 1;
    }

    puts("PASS oma GATT controller edge tests");
    return 0;
}
