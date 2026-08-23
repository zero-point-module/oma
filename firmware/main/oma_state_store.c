#include "oma_state_store.h"

#include <stdbool.h>
#include <string.h>

#define OMA_STATE_HEADER_BYTES 12U
#define OMA_STATE_CHECKSUM_BYTES 4U
#define OMA_STATE_CHECKSUM_OFFSET (OMA_STATE_HEADER_BYTES + OMA_STATE_RECORD_PAYLOAD_BYTES)

static const uint8_t OMA_STATE_MAGIC[4] = {'O', 'M', 'A', 'S'};

static uint16_t read_u16_be(const uint8_t *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8U) | bytes[1]);
}

static uint32_t read_u32_be(const uint8_t *bytes)
{
    return ((uint32_t)bytes[0] << 24U) |
        ((uint32_t)bytes[1] << 16U) |
        ((uint32_t)bytes[2] << 8U) |
        bytes[3];
}

static uint64_t read_u64_be(const uint8_t *bytes)
{
    uint64_t value = 0U;
    size_t index;

    for (index = 0U; index < 8U; ++index) {
        value = (value << 8U) | bytes[index];
    }
    return value;
}

static void write_u16_be(uint8_t *bytes, uint16_t value)
{
    bytes[0] = (uint8_t)(value >> 8U);
    bytes[1] = (uint8_t)value;
}

static void write_u32_be(uint8_t *bytes, uint32_t value)
{
    bytes[0] = (uint8_t)(value >> 24U);
    bytes[1] = (uint8_t)(value >> 16U);
    bytes[2] = (uint8_t)(value >> 8U);
    bytes[3] = (uint8_t)value;
}

static void write_u64_be(uint8_t *bytes, uint64_t value)
{
    size_t index;

    for (index = 0U; index < 8U; ++index) {
        bytes[7U - index] = (uint8_t)value;
        value >>= 8U;
    }
}

static uint32_t crc32_iso_hdlc(const uint8_t *bytes, size_t length)
{
    uint32_t crc = 0xffffffffU;
    size_t index;

    for (index = 0U; index < length; ++index) {
        uint8_t bit;
        crc ^= bytes[index];
        for (bit = 0U; bit < 8U; ++bit) {
            const uint32_t mask = 0U - (crc & 1U);
            crc = (crc >> 1U) ^ (0xedb88320U & mask);
        }
    }
    return crc ^ 0xffffffffU;
}

static bool bytes_nonzero(const uint8_t *bytes, size_t length)
{
    size_t index;

    for (index = 0U; index < length; ++index) {
        if (bytes[index] != 0U) {
            return true;
        }
    }
    return false;
}

static bool valid_state(const oma_persisted_state_t *state)
{
    return state != NULL &&
        bytes_nonzero(state->oma_id, OMA_ID_BYTES) &&
        state->mood <= 100U &&
        state->energy <= 100U &&
        state->interaction_ledger_count <= OMA_CORE_LEDGER_CAPACITY;
}

static void encode_payload(const oma_persisted_state_t *state, uint8_t *payload)
{
    uint8_t index;

    memcpy(payload, state->oma_id, OMA_ID_BYTES);
    payload[16] = state->mood;
    payload[17] = state->energy;
    write_u16_be(&payload[18], state->friend_count);
    write_u64_be(&payload[20], state->last_world_sequence);
    payload[28] = state->interaction_ledger_count;
    for (index = 0U; index < OMA_CORE_LEDGER_CAPACITY; ++index) {
        const size_t offset = 29U + ((size_t)index * (OMA_ID_BYTES + OMA_MESSAGE_ID_BYTES));
        memcpy(&payload[offset], state->interaction_ledger_sources[index], OMA_ID_BYTES);
        memcpy(&payload[offset + OMA_ID_BYTES],
            state->interaction_ledger_messages[index], OMA_MESSAGE_ID_BYTES);
    }
}

static void decode_payload(const uint8_t *payload, oma_persisted_state_t *state)
{
    uint8_t index;

    memset(state, 0, sizeof(*state));
    memcpy(state->oma_id, payload, OMA_ID_BYTES);
    state->mood = payload[16];
    state->energy = payload[17];
    state->friend_count = read_u16_be(&payload[18]);
    state->last_world_sequence = read_u64_be(&payload[20]);
    state->interaction_ledger_count = payload[28];
    for (index = 0U; index < OMA_CORE_LEDGER_CAPACITY; ++index) {
        const size_t offset = 29U + ((size_t)index * (OMA_ID_BYTES + OMA_MESSAGE_ID_BYTES));
        memcpy(state->interaction_ledger_sources[index], &payload[offset], OMA_ID_BYTES);
        memcpy(state->interaction_ledger_messages[index],
            &payload[offset + OMA_ID_BYTES], OMA_MESSAGE_ID_BYTES);
    }
}

oma_state_store_status_t oma_state_record_encode(
    const oma_persisted_state_t *state,
    uint32_t generation,
    uint8_t *record,
    size_t record_capacity
)
{
    if (state == NULL || record == NULL) {
        return OMA_STATE_STORE_INVALID_ARGUMENT;
    }
    if (!valid_state(state)) {
        return OMA_STATE_STORE_INVALID_STATE;
    }
    if (record_capacity < OMA_STATE_RECORD_BYTES) {
        return OMA_STATE_STORE_OUTPUT_TOO_SMALL;
    }

    memset(record, 0, OMA_STATE_RECORD_BYTES);
    memcpy(record, OMA_STATE_MAGIC, sizeof(OMA_STATE_MAGIC));
    record[4] = OMA_STATE_SCHEMA_VERSION;
    write_u16_be(&record[6], OMA_STATE_RECORD_PAYLOAD_BYTES);
    write_u32_be(&record[8], generation);
    encode_payload(state, &record[OMA_STATE_HEADER_BYTES]);
    write_u32_be(&record[OMA_STATE_CHECKSUM_OFFSET],
        crc32_iso_hdlc(record, OMA_STATE_CHECKSUM_OFFSET));
    return OMA_STATE_STORE_OK;
}

oma_state_store_status_t oma_state_record_decode(
    const uint8_t *record,
    size_t record_length,
    oma_persisted_state_t *state,
    uint32_t *generation
)
{
    oma_persisted_state_t decoded;
    uint32_t expected_checksum;

    if (state == NULL || generation == NULL) {
        return OMA_STATE_STORE_INVALID_ARGUMENT;
    }
    if (record == NULL || record_length == 0U) {
        return OMA_STATE_STORE_NOT_FOUND;
    }
    if (record_length != OMA_STATE_RECORD_BYTES ||
        memcmp(record, OMA_STATE_MAGIC, sizeof(OMA_STATE_MAGIC)) != 0 ||
        record[5] != 0U ||
        read_u16_be(&record[6]) != OMA_STATE_RECORD_PAYLOAD_BYTES) {
        return OMA_STATE_STORE_CORRUPT;
    }
    if (record[4] != OMA_STATE_SCHEMA_VERSION) {
        return OMA_STATE_STORE_UNSUPPORTED;
    }

    expected_checksum = read_u32_be(&record[OMA_STATE_CHECKSUM_OFFSET]);
    if (crc32_iso_hdlc(record, OMA_STATE_CHECKSUM_OFFSET) != expected_checksum) {
        return OMA_STATE_STORE_CORRUPT;
    }
    decode_payload(&record[OMA_STATE_HEADER_BYTES], &decoded);
    if (!valid_state(&decoded)) {
        return OMA_STATE_STORE_CORRUPT;
    }

    *state = decoded;
    *generation = read_u32_be(&record[8]);
    return OMA_STATE_STORE_OK;
}

oma_state_store_status_t oma_state_store_select(
    const uint8_t *slot_a,
    size_t slot_a_length,
    const uint8_t *slot_b,
    size_t slot_b_length,
    oma_persisted_state_t *state,
    uint32_t *generation,
    uint8_t *selected_slot
)
{
    oma_persisted_state_t state_a;
    oma_persisted_state_t state_b;
    uint32_t generation_a = 0U;
    uint32_t generation_b = 0U;
    const oma_state_store_status_t result_a =
        oma_state_record_decode(slot_a, slot_a_length, &state_a, &generation_a);
    const oma_state_store_status_t result_b =
        oma_state_record_decode(slot_b, slot_b_length, &state_b, &generation_b);

    if (state == NULL || generation == NULL || selected_slot == NULL) {
        return OMA_STATE_STORE_INVALID_ARGUMENT;
    }
    if (result_a != OMA_STATE_STORE_OK && result_b != OMA_STATE_STORE_OK) {
        if (result_a == OMA_STATE_STORE_NOT_FOUND &&
            result_b == OMA_STATE_STORE_NOT_FOUND) {
            return OMA_STATE_STORE_NOT_FOUND;
        }
        if (result_a == OMA_STATE_STORE_UNSUPPORTED ||
            result_b == OMA_STATE_STORE_UNSUPPORTED) {
            return OMA_STATE_STORE_UNSUPPORTED;
        }
        return OMA_STATE_STORE_CORRUPT;
    }
    if (result_b == OMA_STATE_STORE_OK &&
        (result_a != OMA_STATE_STORE_OK || (int32_t)(generation_b - generation_a) > 0)) {
        *state = state_b;
        *generation = generation_b;
        *selected_slot = 1U;
    } else {
        *state = state_a;
        *generation = generation_a;
        *selected_slot = 0U;
    }
    return OMA_STATE_STORE_OK;
}

void oma_state_from_core(const oma_core_t *core, oma_persisted_state_t *state)
{
    uint8_t offset;

    if (core == NULL || state == NULL) {
        return;
    }
    memset(state, 0, sizeof(*state));
    memcpy(state->oma_id, core->oma_id, OMA_ID_BYTES);
    state->mood = core->mood;
    state->energy = core->energy;
    state->friend_count = core->friend_count;
    state->last_world_sequence = core->last_world_sequence;
    state->interaction_ledger_count = core->interaction_ledger_count;
    for (offset = 0U; offset < core->interaction_ledger_count; ++offset) {
        const uint8_t index = (uint8_t)(
            (core->interaction_ledger_head + offset) % OMA_CORE_LEDGER_CAPACITY);
        memcpy(state->interaction_ledger_sources[offset],
            core->interaction_ledger_sources[index], OMA_ID_BYTES);
        memcpy(state->interaction_ledger_messages[offset],
            core->interaction_ledger_messages[index], OMA_MESSAGE_ID_BYTES);
    }
}

oma_core_status_t oma_state_apply_to_core(
    const oma_persisted_state_t *state,
    oma_core_t *core
)
{
    uint8_t index;
    oma_core_status_t result;

    if (!valid_state(state) || core == NULL) {
        return OMA_CORE_INVALID_ARGUMENT;
    }
    result = oma_core_init(core, state->oma_id);
    if (result != OMA_CORE_OK) {
        return result;
    }
    core->mood = state->mood;
    core->energy = state->energy;
    core->friend_count = state->friend_count;
    core->last_world_sequence = state->last_world_sequence;
    core->highest_world_sequence_seen = state->last_world_sequence;
    core->interaction_ledger_count = state->interaction_ledger_count;
    for (index = 0U; index < state->interaction_ledger_count; ++index) {
        memcpy(core->interaction_ledger_sources[index],
            state->interaction_ledger_sources[index], OMA_ID_BYTES);
        memcpy(core->interaction_ledger_messages[index],
            state->interaction_ledger_messages[index], OMA_MESSAGE_ID_BYTES);
    }
    return OMA_CORE_OK;
}
