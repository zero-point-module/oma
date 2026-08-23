#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "oma_peer_directory.h"

#define CHECK(condition, name) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "FAIL %s line=%d\n", name, __LINE__); \
            return 1; \
        } \
    } while (0)

static size_t read_fixture(const char *path, uint8_t *bytes, size_t capacity)
{
    FILE *file = fopen(path, "rb");
    size_t length;
    if (file == NULL) return 0U;
    length = fread(bytes, 1U, capacity, file);
    fclose(file);
    return length;
}

static int test_applies_shared_peer_list_vector(void)
{
    uint8_t wire[OMA_FRAME_MAX_BYTES];
    size_t length = read_fixture("protocol/vectors/valid/peer-list.bin", wire, sizeof(wire));
    oma_frame_t frame;
    oma_peer_directory_t directory;

    CHECK(oma_protocol_decode(wire, length, &frame) == OMA_PROTOCOL_OK,
          "decode shared peer list");
    oma_peer_directory_init(&directory);
    CHECK(oma_peer_directory_apply(&directory, frame.destination_id, &frame) ==
              OMA_PEER_DIRECTORY_APPLIED,
          "apply shared peer list");
    CHECK(directory.count == frame.payload[0] && directory.count > 0U,
          "peer count copied");
    CHECK(memcmp(directory.peers[0].oma_id, &frame.payload[1], OMA_ID_BYTES) == 0 &&
          directory.peers[0].presence == frame.payload[17],
          "peer entry copied");
    return 0;
}

static int test_preserves_selected_peer_across_reorder(void)
{
    static const uint8_t local_id[OMA_ID_BYTES] = {
        0x10U, 0x11U, 0x12U, 0x13U, 0x14U, 0x15U, 0x16U, 0x17U,
        0x18U, 0x19U, 0x1aU, 0x1bU, 0x1cU, 0x1dU, 0x1eU, 0x1fU,
    };
    oma_peer_directory_t directory;
    oma_frame_t frame = {0};
    uint8_t first_id[OMA_ID_BYTES] = {1U};
    uint8_t second_id[OMA_ID_BYTES] = {2U};

    frame.type = OMA_MESSAGE_PEER_LIST;
    memcpy(frame.destination_id, local_id, OMA_ID_BYTES);
    frame.payload_length = 35U;
    frame.payload[0] = 2U;
    memcpy(&frame.payload[1], first_id, OMA_ID_BYTES);
    frame.payload[17] = OMA_PRESENCE_ONLINE;
    memcpy(&frame.payload[18], second_id, OMA_ID_BYTES);
    frame.payload[34] = OMA_PRESENCE_BUSY;

    oma_peer_directory_init(&directory);
    CHECK(oma_peer_directory_apply(&directory, local_id, &frame) ==
              OMA_PEER_DIRECTORY_APPLIED,
          "apply initial ordering");
    CHECK(oma_peer_directory_select_next(&directory) && directory.selected == 1U,
          "select second peer");

    memcpy(&frame.payload[1], second_id, OMA_ID_BYTES);
    frame.payload[17] = OMA_PRESENCE_BUSY;
    memcpy(&frame.payload[18], first_id, OMA_ID_BYTES);
    frame.payload[34] = OMA_PRESENCE_ONLINE;
    CHECK(oma_peer_directory_apply(&directory, local_id, &frame) ==
              OMA_PEER_DIRECTORY_APPLIED,
          "apply reordered list");
    CHECK(directory.selected == 0U &&
          memcmp(directory.peers[directory.selected].oma_id, second_id, OMA_ID_BYTES) == 0,
          "selected identity preserved");
    return 0;
}

static int test_rejects_wrong_destination_without_mutation(void)
{
    uint8_t wire[OMA_FRAME_MAX_BYTES];
    size_t length = read_fixture("protocol/vectors/valid/peer-list.bin", wire, sizeof(wire));
    oma_frame_t frame;
    oma_peer_directory_t directory;
    oma_peer_directory_t before;
    uint8_t wrong_id[OMA_ID_BYTES] = {0x55U};

    CHECK(oma_protocol_decode(wire, length, &frame) == OMA_PROTOCOL_OK,
          "decode peer list for wrong destination");
    oma_peer_directory_init(&directory);
    before = directory;
    CHECK(oma_peer_directory_apply(&directory, wrong_id, &frame) ==
              OMA_PEER_DIRECTORY_REJECTED,
          "reject wrong destination");
    CHECK(memcmp(&directory, &before, sizeof(directory)) == 0,
          "rejection does not mutate directory");
    return 0;
}

static int test_empty_list_clears_selection(void)
{
    static const uint8_t local_id[OMA_ID_BYTES] = {0x31U};
    oma_peer_directory_t directory;
    oma_frame_t frame = {0};

    oma_peer_directory_init(&directory);
    directory.count = 1U;
    directory.selected = 0U;
    directory.peers[0].oma_id[0] = 1U;
    frame.type = OMA_MESSAGE_PEER_LIST;
    memcpy(frame.destination_id, local_id, OMA_ID_BYTES);
    frame.payload_length = 1U;
    frame.payload[0] = 0U;
    CHECK(oma_peer_directory_apply(&directory, local_id, &frame) ==
              OMA_PEER_DIRECTORY_APPLIED,
          "apply empty list");
    CHECK(directory.count == 0U && directory.selected == 0U,
          "empty list clears directory");
    return 0;
}

int main(void)
{
    if (test_applies_shared_peer_list_vector() != 0 ||
        test_preserves_selected_peer_across_reorder() != 0 ||
        test_rejects_wrong_destination_without_mutation() != 0 ||
        test_empty_list_clears_selection() != 0) {
        return 1;
    }
    puts("PASS oma peer directory");
    return 0;
}
