#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "oma_ble_fragment.h"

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

static int test_splits_and_reassembles_interaction_request(void)
{
    uint8_t frame[OMA_FRAME_MAX_BYTES];
    uint8_t output[OMA_FRAME_MAX_BYTES];
    size_t output_length = 0U;
    uint8_t fragment_count = 0U;
    oma_ble_reassembler_t reassembler;
    oma_protocol_status_t protocol_status = OMA_PROTOCOL_OK;
    const size_t frame_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin",
        frame,
        sizeof(frame)
    );
    uint8_t index;

    if (oma_ble_fragment_count(frame, frame_length, &fragment_count) != OMA_BLE_OK ||
        fragment_count != 5U) {
        fprintf(stderr, "FAIL fragment count\n");
        return 1;
    }

    oma_ble_reassembler_init(&reassembler);
    for (index = 0U; index < fragment_count; ++index) {
        uint8_t fragment[OMA_BLE_GATT_VALUE_BYTES];
        size_t fragment_length = 0U;
        const size_t expected_chunk = index + 1U < fragment_count ? 12U : 4U;
        const oma_ble_status_t expected_status = index + 1U < fragment_count ?
            OMA_BLE_NEED_MORE : OMA_BLE_COMPLETE;

        if (oma_ble_make_fragment(
                frame,
                frame_length,
                0x1234U,
                index,
                fragment,
                sizeof(fragment),
                &fragment_length
            ) != OMA_BLE_OK ||
            fragment_length != OMA_BLE_FRAGMENT_HEADER_BYTES + expected_chunk ||
            fragment[0] != 0xa7U || fragment[1] != OMA_PROTOCOL_VERSION ||
            fragment[2] != 0x12U || fragment[3] != 0x34U ||
            fragment[4] != index || fragment[5] != fragment_count ||
            fragment[6] != expected_chunk || fragment[7] != 0U ||
            memcmp(&fragment[8], &frame[(size_t)index * 12U], expected_chunk) != 0) {
            fprintf(stderr, "FAIL fragment %u\n", index);
            return 1;
        }

        if (oma_ble_reassembler_push(
                &reassembler,
                fragment,
                fragment_length,
                (uint32_t)index,
                output,
                sizeof(output),
                &output_length,
                &protocol_status
            ) != expected_status) {
            fprintf(stderr, "FAIL reassembly status %u\n", index);
            return 1;
        }
    }

    if (output_length != frame_length || memcmp(output, frame, frame_length) != 0) {
        fprintf(stderr, "FAIL reassembled bytes\n");
        return 1;
    }

    return 0;
}

static int test_transfer_id_increments_and_wraps(void)
{
    if (oma_ble_next_transfer_id(1U) != 2U ||
        oma_ble_next_transfer_id(0xffffU) != 1U) {
        fprintf(stderr, "FAIL transfer id sequence\n");
        return 1;
    }

    return 0;
}

int main(void)
{
    if (test_splits_and_reassembles_interaction_request() != 0) {
        return 1;
    }

    if (test_transfer_id_increments_and_wraps() != 0) {
        return 1;
    }

    puts("PASS oma BLE fragment happy path");
    return 0;
}
