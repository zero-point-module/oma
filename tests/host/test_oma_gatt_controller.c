#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "oma_gatt_controller.h"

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

static int test_queues_command_only_after_final_fragment(void)
{
    uint8_t frame[OMA_FRAME_MAX_BYTES];
    oma_gatt_frame_slot_t queued;
    oma_gatt_controller_t controller;
    uint8_t count = 0U;
    uint8_t index;
    const size_t frame_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin",
        frame,
        sizeof(frame)
    );

    oma_gatt_controller_init(&controller);
    if (oma_gatt_on_connect(&controller, 7U) != OMA_GATT_OK ||
        oma_ble_fragment_count(frame, frame_length, &count) != OMA_BLE_OK) {
        fprintf(stderr, "FAIL controller setup\n");
        return 1;
    }

    for (index = 0U; index < count; ++index) {
        uint8_t fragment[OMA_BLE_GATT_VALUE_BYTES];
        size_t fragment_length = 0U;
        const oma_gatt_result_t expected = index + 1U < count ?
            OMA_GATT_MORE : OMA_GATT_COMMAND_QUEUED;
        oma_gatt_write_outcome_t outcome;

        if (oma_ble_make_fragment(frame, frame_length, 1U, index, fragment, sizeof(fragment),
                &fragment_length) != OMA_BLE_OK) {
            fprintf(stderr, "FAIL make command fragment\n");
            return 1;
        }
        outcome = oma_gatt_command_write(
            &controller,
            7U,
            index,
            fragment,
            fragment_length
        );
        if (outcome.result != expected) {
            fprintf(stderr, "FAIL command fragment %u result=%d\n", index, outcome.result);
            return 1;
        }
        if (index + 1U < count && oma_gatt_pop_command(&controller, &queued) != OMA_GATT_QUEUE_EMPTY) {
            fprintf(stderr, "FAIL partial command escaped\n");
            return 1;
        }
    }

    if (oma_gatt_pop_command(&controller, &queued) != OMA_GATT_OK ||
        queued.length != frame_length || memcmp(queued.bytes, frame, frame_length) != 0) {
        fprintf(stderr, "FAIL queued command bytes\n");
        return 1;
    }

    return 0;
}

static int test_reads_valid_status_with_att_offsets(void)
{
    uint8_t status[OMA_GATT_STATUS_BYTES] = {0};
    const uint8_t *view = NULL;
    uint16_t length = 0U;
    oma_gatt_controller_t controller;

    status[0] = OMA_PROTOCOL_VERSION;
    status[1] = 1U;
    status[17] = 0U;
    status[18] = 1U;
    status[19] = 0U;
    status[20] = 1U;
    status[21] = 0x03U;
    status[22] = 50U;
    status[23] = 50U;
    status[24] = 0x12U;
    status[25] = 0x34U;
    oma_gatt_controller_init(&controller);

    if (oma_gatt_set_status(&controller, status) != OMA_GATT_OK ||
        oma_gatt_read_status(&controller, 0U, &view, &length) != OMA_GATT_OK ||
        length != OMA_GATT_STATUS_BYTES || memcmp(view, status, length) != 0 ||
        oma_gatt_read_status(&controller, 22U, &view, &length) != OMA_GATT_OK ||
        length != 4U || memcmp(view, &status[22], length) != 0 ||
        oma_gatt_read_status(&controller, 27U, &view, &length) != OMA_GATT_INVALID_OFFSET) {
        fprintf(stderr, "FAIL status read\n");
        return 1;
    }

    status[1] = 0U;
    if (oma_gatt_set_status(&controller, status) != OMA_GATT_INVALID_STATUS) {
        fprintf(stderr, "FAIL zero status id\n");
        return 1;
    }
    return 0;
}

static int test_sends_notifications_only_after_subscription_and_tx_completion(void)
{
    uint8_t frame[OMA_FRAME_MAX_BYTES];
    uint8_t value[OMA_BLE_GATT_VALUE_BYTES];
    size_t value_length = 0U;
    oma_gatt_controller_t controller;
    uint8_t expected_count = 0U;
    uint8_t index;
    const size_t frame_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin",
        frame,
        sizeof(frame)
    );

    oma_gatt_controller_init(&controller);
    if (oma_gatt_on_connect(&controller, 9U) != OMA_GATT_OK ||
        oma_gatt_queue_event(&controller, frame, frame_length) != OMA_GATT_OK ||
        oma_gatt_next_notification(&controller, value, sizeof(value), &value_length) !=
            OMA_GATT_NOT_SUBSCRIBED ||
        oma_gatt_set_event_subscription(&controller, 9U, true) != OMA_GATT_OK ||
        oma_ble_fragment_count(frame, frame_length, &expected_count) != OMA_BLE_OK) {
        fprintf(stderr, "FAIL notification setup\n");
        return 1;
    }

    for (index = 0U; index < expected_count; ++index) {
        const oma_gatt_result_t expected_tx = index + 1U < expected_count ?
            OMA_GATT_MORE : OMA_GATT_AWAITING_ACK;

        if (oma_gatt_next_notification(&controller, value, sizeof(value), &value_length) != OMA_GATT_OK ||
            value[2] != 0U || value[3] != 1U || value[4] != index || value[5] != expected_count ||
            oma_gatt_next_notification(&controller, value, sizeof(value), &value_length) !=
                OMA_GATT_NOTIFY_IN_FLIGHT ||
            oma_gatt_notification_tx_result(&controller, 9U, true) != expected_tx) {
            fprintf(stderr, "FAIL notification fragment %u\n", index);
            return 1;
        }
    }

    if (oma_gatt_next_notification(&controller, value, sizeof(value), &value_length) !=
            OMA_GATT_AWAITING_ACK || controller.outbound_count != 1U) {
        fprintf(stderr, "FAIL notification logical ACK wait\n");
        return 1;
    }
    return 0;
}

int main(void)
{
    if (test_queues_command_only_after_final_fragment() != 0) {
        return 1;
    }

    if (test_reads_valid_status_with_att_offsets() != 0) {
        return 1;
    }

    if (test_sends_notifications_only_after_subscription_and_tx_completion() != 0) {
        return 1;
    }

    puts("PASS oma GATT controller basics");
    return 0;
}
