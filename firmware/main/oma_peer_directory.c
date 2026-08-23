#include "oma_peer_directory.h"

#include <string.h>

static bool bytes_zero(const uint8_t *bytes, size_t length)
{
    uint8_t combined = 0U;
    size_t index;

    for (index = 0U; index < length; ++index) {
        combined |= bytes[index];
    }
    return combined == 0U;
}

void oma_peer_directory_init(oma_peer_directory_t *directory)
{
    if (directory != NULL) {
        memset(directory, 0, sizeof(*directory));
    }
}

oma_peer_directory_status_t oma_peer_directory_apply(
    oma_peer_directory_t *directory,
    const uint8_t local_oma_id[OMA_ID_BYTES],
    const oma_frame_t *frame
)
{
    oma_peer_directory_t next = {0};
    uint8_t selected_id[OMA_ID_BYTES] = {0};
    bool preserve_selection = false;
    uint8_t count;
    uint8_t index;

    if (directory == NULL || local_oma_id == NULL || frame == NULL ||
        bytes_zero(local_oma_id, OMA_ID_BYTES)) {
        return OMA_PEER_DIRECTORY_INVALID_ARGUMENT;
    }
    if (frame->type != OMA_MESSAGE_PEER_LIST) {
        return OMA_PEER_DIRECTORY_NOT_HANDLED;
    }
    if (!bytes_zero(frame->source_id, OMA_ID_BYTES) ||
        memcmp(frame->destination_id, local_oma_id, OMA_ID_BYTES) != 0 ||
        frame->payload_length < 1U) {
        return OMA_PEER_DIRECTORY_REJECTED;
    }

    count = frame->payload[0];
    if (count > OMA_MAX_PEERS ||
        frame->payload_length != (uint16_t)(1U + (uint16_t)count * 17U)) {
        return OMA_PEER_DIRECTORY_REJECTED;
    }
    if (directory->count > 0U && directory->selected < directory->count) {
        memcpy(
            selected_id,
            directory->peers[directory->selected].oma_id,
            OMA_ID_BYTES);
        preserve_selection = true;
    }

    next.count = count;
    for (index = 0U; index < count; ++index) {
        const uint16_t offset = (uint16_t)(1U + (uint16_t)index * 17U);
        const uint8_t presence = frame->payload[offset + OMA_ID_BYTES];

        if (bytes_zero(&frame->payload[offset], OMA_ID_BYTES) ||
            presence > OMA_PRESENCE_BUSY) {
            return OMA_PEER_DIRECTORY_REJECTED;
        }
        memcpy(next.peers[index].oma_id, &frame->payload[offset], OMA_ID_BYTES);
        next.peers[index].presence = presence;
        if (preserve_selection &&
            memcmp(next.peers[index].oma_id, selected_id, OMA_ID_BYTES) == 0) {
            next.selected = index;
            preserve_selection = false;
        }
    }

    *directory = next;
    return OMA_PEER_DIRECTORY_APPLIED;
}

bool oma_peer_directory_select_next(oma_peer_directory_t *directory)
{
    if (directory == NULL || directory->count == 0U) {
        return false;
    }
    directory->selected = (uint8_t)((directory->selected + 1U) % directory->count);
    return true;
}

bool oma_peer_directory_select_previous(oma_peer_directory_t *directory)
{
    if (directory == NULL || directory->count == 0U) {
        return false;
    }
    directory->selected = directory->selected == 0U ?
        (uint8_t)(directory->count - 1U) : (uint8_t)(directory->selected - 1U);
    return true;
}
