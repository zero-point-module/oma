#include "oma_ble_fragment.h"

#include <string.h>

typedef struct {
    uint16_t transfer_id;
    uint8_t index;
    uint8_t count;
    uint8_t chunk_length;
    const uint8_t *chunk;
} parsed_fragment_t;

static void clear_active(oma_ble_reassembler_t *reassembler)
{
    reassembler->active = false;
    reassembler->transfer_id = 0U;
    reassembler->fragment_count = 0U;
    reassembler->next_index = 0U;
    reassembler->length = 0U;
    reassembler->last_activity_ms = 0U;
    reassembler->last_fragment_length = 0U;
}

static oma_ble_status_t parse_fragment(
    const uint8_t *fragment,
    size_t fragment_length,
    parsed_fragment_t *parsed
)
{
    if (fragment == NULL || parsed == NULL ||
        fragment_length < OMA_BLE_FRAGMENT_HEADER_BYTES ||
        fragment_length > OMA_BLE_GATT_VALUE_BYTES) {
        return OMA_BLE_INVALID_FRAGMENT_LENGTH;
    }
    if (fragment[0] != 0xa7U) {
        return OMA_BLE_INVALID_FRAGMENT_MAGIC;
    }
    if (fragment[1] != OMA_PROTOCOL_VERSION) {
        return OMA_BLE_UNSUPPORTED_FRAGMENT_VERSION;
    }

    parsed->transfer_id = (uint16_t)(((uint16_t)fragment[2] << 8U) | fragment[3]);
    parsed->index = fragment[4];
    parsed->count = fragment[5];
    parsed->chunk_length = fragment[6];
    parsed->chunk = &fragment[OMA_BLE_FRAGMENT_HEADER_BYTES];

    if (parsed->transfer_id == 0U) {
        return OMA_BLE_INVALID_TRANSFER_ID;
    }
    if (parsed->count == 0U || parsed->count > OMA_BLE_MAX_FRAGMENTS) {
        return OMA_BLE_INVALID_FRAGMENT_COUNT;
    }
    if (parsed->index >= parsed->count) {
        return OMA_BLE_INVALID_FRAGMENT_INDEX;
    }
    if (parsed->chunk_length > OMA_BLE_FRAGMENT_PAYLOAD_BYTES) {
        return OMA_BLE_INVALID_CHUNK_LENGTH;
    }
    if (fragment_length != OMA_BLE_FRAGMENT_HEADER_BYTES + parsed->chunk_length) {
        return OMA_BLE_INVALID_FRAGMENT_LENGTH;
    }
    if (fragment[7] != 0U) {
        return OMA_BLE_INVALID_RESERVED;
    }
    if ((uint16_t)parsed->index + 1U < parsed->count &&
        parsed->chunk_length != OMA_BLE_FRAGMENT_PAYLOAD_BYTES) {
        return OMA_BLE_INVALID_CHUNK_LENGTH;
    }

    return OMA_BLE_OK;
}

oma_ble_status_t oma_ble_fragment_count(
    const uint8_t *frame,
    size_t frame_length,
    uint8_t *fragment_count
)
{
    oma_frame_t decoded;
    size_t count;

    if (fragment_count == NULL ||
        oma_protocol_decode(frame, frame_length, &decoded) != OMA_PROTOCOL_OK) {
        return OMA_BLE_INVALID_CANONICAL_FRAME;
    }

    count = (frame_length + OMA_BLE_FRAGMENT_PAYLOAD_BYTES - 1U) /
        OMA_BLE_FRAGMENT_PAYLOAD_BYTES;
    if (count == 0U || count > OMA_BLE_MAX_FRAGMENTS) {
        return OMA_BLE_INVALID_FRAGMENT_COUNT;
    }
    *fragment_count = (uint8_t)count;
    return OMA_BLE_OK;
}

oma_ble_status_t oma_ble_make_fragment(
    const uint8_t *frame,
    size_t frame_length,
    uint16_t transfer_id,
    uint8_t fragment_index,
    uint8_t *fragment,
    size_t fragment_capacity,
    size_t *fragment_length
)
{
    uint8_t count;
    size_t offset;
    size_t chunk_length;
    oma_ble_status_t status;

    if (transfer_id == 0U || fragment == NULL || fragment_length == NULL) {
        return transfer_id == 0U ? OMA_BLE_INVALID_TRANSFER_ID : OMA_BLE_INVALID_ARGUMENT;
    }
    status = oma_ble_fragment_count(frame, frame_length, &count);
    if (status != OMA_BLE_OK) {
        return status;
    }
    if (fragment_index >= count) {
        return OMA_BLE_INVALID_FRAGMENT_INDEX;
    }

    offset = (size_t)fragment_index * OMA_BLE_FRAGMENT_PAYLOAD_BYTES;
    chunk_length = frame_length - offset;
    if (chunk_length > OMA_BLE_FRAGMENT_PAYLOAD_BYTES) {
        chunk_length = OMA_BLE_FRAGMENT_PAYLOAD_BYTES;
    }
    if (fragment_capacity < OMA_BLE_FRAGMENT_HEADER_BYTES + chunk_length) {
        return OMA_BLE_CAPACITY_EXCEEDED;
    }

    fragment[0] = 0xa7U;
    fragment[1] = OMA_PROTOCOL_VERSION;
    fragment[2] = (uint8_t)(transfer_id >> 8U);
    fragment[3] = (uint8_t)transfer_id;
    fragment[4] = fragment_index;
    fragment[5] = count;
    fragment[6] = (uint8_t)chunk_length;
    fragment[7] = 0U;
    memcpy(&fragment[OMA_BLE_FRAGMENT_HEADER_BYTES], &frame[offset], chunk_length);
    *fragment_length = OMA_BLE_FRAGMENT_HEADER_BYTES + chunk_length;
    return OMA_BLE_OK;
}

uint16_t oma_ble_next_transfer_id(uint16_t transfer_id)
{
    return transfer_id == UINT16_MAX ? 1U : (uint16_t)(transfer_id + 1U);
}

void oma_ble_reassembler_init(oma_ble_reassembler_t *reassembler)
{
    if (reassembler != NULL) {
        memset(reassembler, 0, sizeof(*reassembler));
    }
}

void oma_ble_reassembler_reset(oma_ble_reassembler_t *reassembler)
{
    oma_ble_reassembler_init(reassembler);
}

oma_ble_status_t oma_ble_reassembler_expire(
    oma_ble_reassembler_t *reassembler,
    uint32_t now_ms
)
{
    if (reassembler == NULL) {
        return OMA_BLE_INVALID_ARGUMENT;
    }
    if (reassembler->active &&
        reassembler->next_index < reassembler->fragment_count &&
        (uint32_t)(now_ms - reassembler->last_activity_ms) >= OMA_BLE_REASSEMBLY_TIMEOUT_MS) {
        clear_active(reassembler);
        return OMA_BLE_FRAGMENT_TIMEOUT;
    }
    return OMA_BLE_OK;
}

oma_ble_status_t oma_ble_reassembler_accept_frame(oma_ble_reassembler_t *reassembler)
{
    if (reassembler == NULL || !reassembler->active ||
        reassembler->next_index != reassembler->fragment_count) {
        return OMA_BLE_INVALID_ARGUMENT;
    }

    memcpy(
        reassembler->last_completed_fragment,
        reassembler->last_fragment,
        reassembler->last_fragment_length
    );
    reassembler->last_completed_fragment_length = reassembler->last_fragment_length;
    reassembler->last_completed_valid = true;
    clear_active(reassembler);
    return OMA_BLE_OK;
}

oma_ble_status_t oma_ble_reassembler_push(
    oma_ble_reassembler_t *reassembler,
    const uint8_t *fragment,
    size_t fragment_length,
    uint32_t now_ms,
    uint8_t *frame,
    size_t frame_capacity,
    size_t *frame_length,
    oma_protocol_status_t *protocol_status
)
{
    parsed_fragment_t parsed;
    oma_ble_status_t status;
    oma_frame_t decoded;

    if (reassembler == NULL || frame == NULL || frame_length == NULL || protocol_status == NULL) {
        return OMA_BLE_INVALID_ARGUMENT;
    }
    *frame_length = 0U;
    *protocol_status = OMA_PROTOCOL_OK;

    status = oma_ble_reassembler_expire(reassembler, now_ms);
    if (status != OMA_BLE_OK) {
        return status;
    }
    status = parse_fragment(fragment, fragment_length, &parsed);
    if (status != OMA_BLE_OK) {
        return status;
    }

    if (reassembler->active && reassembler->next_index == reassembler->fragment_count) {
        if (fragment_length != reassembler->last_fragment_length ||
            memcmp(fragment, reassembler->last_fragment, fragment_length) != 0) {
            clear_active(reassembler);
            if (parsed.index != 0U) {
                return OMA_BLE_FRAGMENT_ORDER;
            }
        } else {
            if (frame_capacity < reassembler->length) {
                return OMA_BLE_CAPACITY_EXCEEDED;
            }
            memcpy(frame, reassembler->bytes, reassembler->length);
            *frame_length = reassembler->length;
            return OMA_BLE_COMPLETE;
        }
    }

    if (!reassembler->active) {
        if (reassembler->last_completed_valid &&
            fragment_length == reassembler->last_completed_fragment_length &&
            memcmp(fragment, reassembler->last_completed_fragment, fragment_length) == 0) {
            return OMA_BLE_DUPLICATE;
        }
        if (parsed.index != 0U) {
            clear_active(reassembler);
            return OMA_BLE_FRAGMENT_ORDER;
        }
        reassembler->active = true;
        reassembler->transfer_id = parsed.transfer_id;
        reassembler->fragment_count = parsed.count;
        reassembler->next_index = 0U;
    } else {
        if (fragment_length == reassembler->last_fragment_length &&
            memcmp(fragment, reassembler->last_fragment, fragment_length) == 0) {
            return OMA_BLE_DUPLICATE;
        }
        if (parsed.transfer_id != reassembler->transfer_id ||
            parsed.count != reassembler->fragment_count ||
            parsed.index != reassembler->next_index) {
            clear_active(reassembler);
            return OMA_BLE_FRAGMENT_ORDER;
        }
    }

    if (reassembler->length + parsed.chunk_length > sizeof(reassembler->bytes)) {
        clear_active(reassembler);
        return OMA_BLE_CAPACITY_EXCEEDED;
    }
    memcpy(&reassembler->bytes[reassembler->length], parsed.chunk, parsed.chunk_length);
    reassembler->length += parsed.chunk_length;
    memcpy(reassembler->last_fragment, fragment, fragment_length);
    reassembler->last_fragment_length = fragment_length;
    reassembler->next_index = (uint8_t)(parsed.index + 1U);
    reassembler->last_activity_ms = now_ms;

    if (reassembler->next_index < reassembler->fragment_count) {
        return OMA_BLE_NEED_MORE;
    }

    *protocol_status = oma_protocol_decode(reassembler->bytes, reassembler->length, &decoded);
    if (*protocol_status != OMA_PROTOCOL_OK) {
        clear_active(reassembler);
        return OMA_BLE_INVALID_CANONICAL_FRAME;
    }
    if (frame_capacity < reassembler->length) {
        clear_active(reassembler);
        return OMA_BLE_CAPACITY_EXCEEDED;
    }

    memcpy(frame, reassembler->bytes, reassembler->length);
    *frame_length = reassembler->length;
    return OMA_BLE_COMPLETE;
}
