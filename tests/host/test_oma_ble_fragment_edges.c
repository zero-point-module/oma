#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "oma_ble_fragment.h"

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

static size_t fragment_unchecked(
    const uint8_t *frame,
    size_t frame_length,
    uint16_t transfer_id,
    uint8_t index,
    uint8_t count,
    uint8_t *fragment
)
{
    const size_t offset = (size_t)index * OMA_BLE_FRAGMENT_PAYLOAD_BYTES;
    size_t chunk_length = frame_length - offset;

    if (chunk_length > OMA_BLE_FRAGMENT_PAYLOAD_BYTES) {
        chunk_length = OMA_BLE_FRAGMENT_PAYLOAD_BYTES;
    }
    fragment[0] = 0xa7U;
    fragment[1] = OMA_PROTOCOL_VERSION;
    fragment[2] = (uint8_t)(transfer_id >> 8U);
    fragment[3] = (uint8_t)transfer_id;
    fragment[4] = index;
    fragment[5] = count;
    fragment[6] = (uint8_t)chunk_length;
    fragment[7] = 0U;
    memcpy(&fragment[8], &frame[offset], chunk_length);
    return OMA_BLE_FRAGMENT_HEADER_BYTES + chunk_length;
}

static int test_rejects_malformed_headers_without_starting_transfer(void)
{
    uint8_t frame[OMA_FRAME_MAX_BYTES];
    uint8_t valid[OMA_BLE_GATT_VALUE_BYTES];
    uint8_t malformed[OMA_BLE_GATT_VALUE_BYTES];
    uint8_t output[OMA_FRAME_MAX_BYTES];
    size_t output_length = 0U;
    size_t valid_length = 0U;
    oma_protocol_status_t protocol_status = OMA_PROTOCOL_OK;
    oma_ble_reassembler_t reassembler;
    const size_t frame_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin", frame, sizeof(frame));

    CHECK(oma_ble_make_fragment(frame, frame_length, 1U, 0U, valid, sizeof(valid), &valid_length) == OMA_BLE_OK,
          "make valid fragment");

#define REJECT_WITH(change, expected, name) \
    do { \
        memcpy(malformed, valid, valid_length); \
        change; \
        oma_ble_reassembler_init(&reassembler); \
        CHECK(oma_ble_reassembler_push(&reassembler, malformed, valid_length, 0U, output, sizeof(output), \
              &output_length, &protocol_status) == (expected), name); \
        CHECK(!reassembler.active, name " state"); \
    } while (0)

    oma_ble_reassembler_init(&reassembler);
    CHECK(oma_ble_reassembler_push(&reassembler, valid, 7U, 0U, output, sizeof(output),
          &output_length, &protocol_status) == OMA_BLE_INVALID_FRAGMENT_LENGTH, "short fragment");
    REJECT_WITH(malformed[0] = 0U, OMA_BLE_INVALID_FRAGMENT_MAGIC, "bad magic");
    REJECT_WITH(malformed[1] = 2U, OMA_BLE_UNSUPPORTED_FRAGMENT_VERSION, "bad version");
    REJECT_WITH(malformed[2] = 0U; malformed[3] = 0U, OMA_BLE_INVALID_TRANSFER_ID, "zero transfer");
    REJECT_WITH(malformed[5] = 0U, OMA_BLE_INVALID_FRAGMENT_COUNT, "zero count");
    REJECT_WITH(malformed[4] = malformed[5], OMA_BLE_INVALID_FRAGMENT_INDEX, "bad index");
    REJECT_WITH(malformed[6] = 13U, OMA_BLE_INVALID_CHUNK_LENGTH, "long chunk");
    REJECT_WITH(malformed[7] = 1U, OMA_BLE_INVALID_RESERVED, "reserved byte");
#undef REJECT_WITH

    return 0;
}

static int test_duplicate_order_timeout_and_reset_rules(void)
{
    uint8_t frame[OMA_FRAME_MAX_BYTES];
    uint8_t first[OMA_BLE_GATT_VALUE_BYTES];
    uint8_t second[OMA_BLE_GATT_VALUE_BYTES];
    uint8_t conflicting[OMA_BLE_GATT_VALUE_BYTES];
    uint8_t output[OMA_FRAME_MAX_BYTES];
    size_t first_length = 0U;
    size_t second_length = 0U;
    size_t output_length = 0U;
    oma_protocol_status_t protocol_status = OMA_PROTOCOL_OK;
    oma_ble_reassembler_t reassembler;
    const size_t frame_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin", frame, sizeof(frame));

    CHECK(oma_ble_make_fragment(frame, frame_length, 1U, 0U, first, sizeof(first), &first_length) == OMA_BLE_OK,
          "make first");
    CHECK(oma_ble_make_fragment(frame, frame_length, 1U, 1U, second, sizeof(second), &second_length) == OMA_BLE_OK,
          "make second");
    oma_ble_reassembler_init(&reassembler);
    CHECK(oma_ble_reassembler_push(&reassembler, first, first_length, 0U, output, sizeof(output),
          &output_length, &protocol_status) == OMA_BLE_NEED_MORE, "first fragment");
    CHECK(oma_ble_reassembler_push(&reassembler, first, first_length, 1U, output, sizeof(output),
          &output_length, &protocol_status) == OMA_BLE_DUPLICATE, "exact duplicate");

    memcpy(conflicting, first, first_length);
    conflicting[8] ^= 0xffU;
    CHECK(oma_ble_reassembler_push(&reassembler, conflicting, first_length, 2U, output, sizeof(output),
          &output_length, &protocol_status) == OMA_BLE_FRAGMENT_ORDER, "conflicting duplicate");
    CHECK(!reassembler.active, "conflicting duplicate clears state");

    CHECK(oma_ble_reassembler_push(&reassembler, first, first_length, 10U, output, sizeof(output),
          &output_length, &protocol_status) == OMA_BLE_NEED_MORE, "restart transfer");
    CHECK(oma_ble_reassembler_expire(&reassembler, 3009U) == OMA_BLE_OK, "before timeout");
    CHECK(oma_ble_reassembler_expire(&reassembler, 3010U) == OMA_BLE_FRAGMENT_TIMEOUT, "at timeout");
    CHECK(!reassembler.active, "timeout clears state");

    CHECK(oma_ble_reassembler_push(&reassembler, first, first_length, 20U, output, sizeof(output),
          &output_length, &protocol_status) == OMA_BLE_NEED_MORE, "start before reset");
    oma_ble_reassembler_reset(&reassembler);
    CHECK(oma_ble_reassembler_push(&reassembler, second, second_length, 21U, output, sizeof(output),
          &output_length, &protocol_status) == OMA_BLE_FRAGMENT_ORDER, "reset rejects continuation");
    return 0;
}

static int test_all_shared_frames_cross_ble_boundary(void)
{
    static const char *const valid_paths[] = {
        "valid/ack.bin", "valid/error.bin", "valid/hello.bin",
        "valid/interaction-decision.bin", "valid/interaction-request.bin",
        "valid/interaction-result.bin", "valid/peer-list.bin",
        "valid/presence-update.bin", "valid/world-event.bin",
    };
    static const struct {
        const char *path;
        oma_protocol_status_t status;
    } invalid_cases[] = {
        {"invalid/bad-crc.bin", OMA_PROTOCOL_INVALID_CRC},
        {"invalid/bad-destination.bin", OMA_PROTOCOL_INVALID_DESTINATION},
        {"invalid/bad-flags.bin", OMA_PROTOCOL_INVALID_FLAGS},
        {"invalid/bad-length.bin", OMA_PROTOCOL_INVALID_LENGTH},
        {"invalid/bad-magic.bin", OMA_PROTOCOL_INVALID_MAGIC},
        {"invalid/bad-source.bin", OMA_PROTOCOL_INVALID_SOURCE},
        {"invalid/bad-version.bin", OMA_PROTOCOL_UNSUPPORTED_VERSION},
        {"invalid/malformed-payload.bin", OMA_PROTOCOL_MALFORMED_PAYLOAD},
        {"invalid/unknown-type.bin", OMA_PROTOCOL_UNKNOWN_MESSAGE_TYPE},
    };
    size_t case_index;

    for (case_index = 0U; case_index < sizeof(valid_paths) / sizeof(valid_paths[0]); ++case_index) {
        char path[128];
        uint8_t source[OMA_FRAME_MAX_BYTES];
        uint8_t output[OMA_FRAME_MAX_BYTES];
        size_t output_length = 0U;
        uint8_t count = 0U;
        uint8_t index;
        oma_protocol_status_t protocol_status = OMA_PROTOCOL_OK;
        oma_ble_reassembler_t reassembler;
        size_t source_length;

        snprintf(path, sizeof(path), "protocol/vectors/%s", valid_paths[case_index]);
        source_length = read_fixture(path, source, sizeof(source));
        CHECK(oma_ble_fragment_count(source, source_length, &count) == OMA_BLE_OK, "valid count");
        oma_ble_reassembler_init(&reassembler);
        for (index = 0U; index < count; ++index) {
            uint8_t fragment[OMA_BLE_GATT_VALUE_BYTES];
            size_t fragment_length = 0U;
            oma_ble_status_t status;
            CHECK(oma_ble_make_fragment(source, source_length, (uint16_t)(case_index + 1U), index,
                  fragment, sizeof(fragment), &fragment_length) == OMA_BLE_OK, "valid make");
            status = oma_ble_reassembler_push(&reassembler, fragment, fragment_length, index, output,
                sizeof(output), &output_length, &protocol_status);
            CHECK(status == (index + 1U == count ? OMA_BLE_COMPLETE : OMA_BLE_NEED_MORE), "valid push");
        }
        CHECK(output_length == source_length && memcmp(output, source, source_length) == 0, "valid bytes");
    }

    for (case_index = 0U; case_index < sizeof(invalid_cases) / sizeof(invalid_cases[0]); ++case_index) {
        char path[128];
        uint8_t source[OMA_FRAME_MAX_BYTES];
        uint8_t output[OMA_FRAME_MAX_BYTES];
        size_t output_length = 0U;
        size_t source_length;
        uint8_t count;
        uint8_t index;
        oma_protocol_status_t protocol_status = OMA_PROTOCOL_OK;
        oma_ble_reassembler_t reassembler;

        snprintf(path, sizeof(path), "protocol/vectors/%s", invalid_cases[case_index].path);
        source_length = read_fixture(path, source, sizeof(source));
        count = (uint8_t)((source_length + OMA_BLE_FRAGMENT_PAYLOAD_BYTES - 1U) /
            OMA_BLE_FRAGMENT_PAYLOAD_BYTES);
        oma_ble_reassembler_init(&reassembler);
        for (index = 0U; index < count; ++index) {
            uint8_t fragment[OMA_BLE_GATT_VALUE_BYTES];
            const size_t fragment_length = fragment_unchecked(
                source, source_length, (uint16_t)(case_index + 1U), index, count, fragment);
            const oma_ble_status_t status = oma_ble_reassembler_push(
                &reassembler, fragment, fragment_length, index, output, sizeof(output),
                &output_length, &protocol_status);
            if (index + 1U < count) {
                CHECK(status == OMA_BLE_NEED_MORE, "invalid need more");
            } else {
                CHECK(status == OMA_BLE_INVALID_CANONICAL_FRAME, "invalid canonical");
                CHECK(protocol_status == invalid_cases[case_index].status, "invalid exact reason");
            }
        }
    }

    return 0;
}

static int test_reassembly_capacity_is_bounded(void)
{
    uint8_t fragment[OMA_BLE_GATT_VALUE_BYTES] = {0};
    uint8_t output[OMA_FRAME_MAX_BYTES];
    size_t output_length = 0U;
    oma_protocol_status_t protocol_status = OMA_PROTOCOL_OK;
    oma_ble_reassembler_t reassembler;
    uint8_t index;

    fragment[0] = 0xa7U;
    fragment[1] = OMA_PROTOCOL_VERSION;
    fragment[3] = 1U;
    fragment[5] = OMA_BLE_MAX_FRAGMENTS;
    fragment[6] = OMA_BLE_FRAGMENT_PAYLOAD_BYTES;
    oma_ble_reassembler_init(&reassembler);

    for (index = 0U; index < 46U; ++index) {
        fragment[4] = index;
        CHECK(oma_ble_reassembler_push(&reassembler, fragment, sizeof(fragment), index, output,
              sizeof(output), &output_length, &protocol_status) == OMA_BLE_NEED_MORE, "capacity prefix");
    }
    fragment[4] = 46U;
    CHECK(oma_ble_reassembler_push(&reassembler, fragment, sizeof(fragment), 46U, output,
          sizeof(output), &output_length, &protocol_status) == OMA_BLE_CAPACITY_EXCEEDED, "capacity limit");
    CHECK(!reassembler.active, "capacity clears state");
    return 0;
}

int main(void)
{
    if (test_rejects_malformed_headers_without_starting_transfer() != 0 ||
        test_duplicate_order_timeout_and_reset_rules() != 0 ||
        test_all_shared_frames_cross_ble_boundary() != 0 ||
        test_reassembly_capacity_is_bounded() != 0) {
        return 1;
    }

    puts("PASS oma BLE fragment edge tests");
    return 0;
}
