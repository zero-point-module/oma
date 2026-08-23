#include "oma_core.h"

#include <string.h>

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

static void clear_effects(oma_core_effects_t *effects)
{
    memset(effects, 0, sizeof(*effects));
}

static void make_ack(
    const oma_core_t *core,
    const oma_frame_t *received,
    const uint8_t message_id[OMA_MESSAGE_ID_BYTES],
    uint8_t status,
    oma_frame_t *ack
)
{
    memset(ack, 0, sizeof(*ack));
    ack->version = OMA_PROTOCOL_VERSION;
    ack->type = OMA_MESSAGE_ACK;
    ack->flags = OMA_FLAG_RESPONSE;
    memcpy(ack->message_id, message_id, OMA_MESSAGE_ID_BYTES);
    memcpy(ack->source_id, core->oma_id, OMA_ID_BYTES);
    memcpy(ack->destination_id, received->source_id, OMA_ID_BYTES);
    ack->payload_length = 25U;
    memcpy(ack->payload, received->source_id, OMA_ID_BYTES);
    memcpy(&ack->payload[16], received->message_id, OMA_MESSAGE_ID_BYTES);
    ack->payload[24] = status;
}

static void make_error(
    const oma_core_t *core,
    const oma_frame_t *received,
    const uint8_t message_id[OMA_MESSAGE_ID_BYTES],
    uint16_t code,
    oma_frame_t *error
)
{
    memset(error, 0, sizeof(*error));
    error->version = OMA_PROTOCOL_VERSION;
    error->type = OMA_MESSAGE_ERROR;
    error->flags = OMA_FLAG_RESPONSE;
    memcpy(error->message_id, message_id, OMA_MESSAGE_ID_BYTES);
    memcpy(error->source_id, core->oma_id, OMA_ID_BYTES);
    memcpy(error->destination_id, received->source_id, OMA_ID_BYTES);
    error->payload_length = 27U;
    memcpy(error->payload, received->source_id, OMA_ID_BYTES);
    memcpy(&error->payload[16], received->message_id, OMA_MESSAGE_ID_BYTES);
    error->payload[24] = (uint8_t)(code >> 8U);
    error->payload[25] = (uint8_t)code;
    error->payload[26] = 0U;
}

static bool ledger_contains(
    const oma_core_t *core,
    const uint8_t source[OMA_ID_BYTES],
    const uint8_t message[OMA_MESSAGE_ID_BYTES]
)
{
    uint8_t offset;

    for (offset = 0U; offset < core->interaction_ledger_count; ++offset) {
        const uint8_t index = (uint8_t)(
            (core->interaction_ledger_head + offset) % OMA_CORE_LEDGER_CAPACITY);
        if (memcmp(core->interaction_ledger_sources[index], source, OMA_ID_BYTES) == 0 &&
            memcmp(core->interaction_ledger_messages[index], message,
                OMA_MESSAGE_ID_BYTES) == 0) {
            return true;
        }
    }
    return false;
}

static void ledger_add(
    oma_core_t *core,
    const uint8_t source[OMA_ID_BYTES],
    const uint8_t message[OMA_MESSAGE_ID_BYTES]
)
{
    uint8_t index;

    if (core->interaction_ledger_count < OMA_CORE_LEDGER_CAPACITY) {
        index = (uint8_t)((core->interaction_ledger_head +
            core->interaction_ledger_count) % OMA_CORE_LEDGER_CAPACITY);
        ++core->interaction_ledger_count;
    } else {
        index = core->interaction_ledger_head;
        core->interaction_ledger_head = (uint8_t)(
            (core->interaction_ledger_head + 1U) % OMA_CORE_LEDGER_CAPACITY);
    }
    memcpy(core->interaction_ledger_sources[index], source, OMA_ID_BYTES);
    memcpy(core->interaction_ledger_messages[index], message, OMA_MESSAGE_ID_BYTES);
}

static bool duplicate_contains(
    const oma_core_t *core,
    const uint8_t source[OMA_ID_BYTES],
    const uint8_t message[OMA_MESSAGE_ID_BYTES]
)
{
    uint8_t offset;

    for (offset = 0U; offset < core->duplicate_count; ++offset) {
        const uint8_t index = (uint8_t)(
            (core->duplicate_head + offset) % OMA_CORE_DUPLICATE_CAPACITY);
        if (memcmp(core->duplicate_sources[index], source, OMA_ID_BYTES) == 0 &&
            memcmp(core->duplicate_messages[index], message, OMA_MESSAGE_ID_BYTES) == 0) {
            return true;
        }
    }
    return false;
}

static void duplicate_add(
    oma_core_t *core,
    const uint8_t source[OMA_ID_BYTES],
    const uint8_t message[OMA_MESSAGE_ID_BYTES]
)
{
    uint8_t index;

    if (core->duplicate_count < OMA_CORE_DUPLICATE_CAPACITY) {
        index = (uint8_t)((core->duplicate_head + core->duplicate_count) %
            OMA_CORE_DUPLICATE_CAPACITY);
        ++core->duplicate_count;
    } else {
        index = core->duplicate_head;
        core->duplicate_head = (uint8_t)(
            (core->duplicate_head + 1U) % OMA_CORE_DUPLICATE_CAPACITY);
    }
    memcpy(core->duplicate_sources[index], source, OMA_ID_BYTES);
    memcpy(core->duplicate_messages[index], message, OMA_MESSAGE_ID_BYTES);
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

static uint8_t apply_bounded_delta(uint8_t value, int16_t delta)
{
    const int32_t changed = (int32_t)value + delta;

    if (changed < 0) {
        return 0U;
    }
    if (changed > 100) {
        return 100U;
    }
    return (uint8_t)changed;
}

oma_core_status_t oma_core_init(oma_core_t *core, const uint8_t oma_id[OMA_ID_BYTES])
{
    if (core == NULL || oma_id == NULL || !bytes_nonzero(oma_id, OMA_ID_BYTES)) {
        return OMA_CORE_INVALID_ARGUMENT;
    }

    memset(core, 0, sizeof(*core));
    core->state = OMA_CORE_IDLE;
    core->phase = OMA_ACTIVE_NONE;
    memcpy(core->oma_id, oma_id, OMA_ID_BYTES);
    core->mood = 50U;
    core->energy = 50U;
    return OMA_CORE_OK;
}

oma_core_status_t oma_core_make_ack_response(
    const oma_core_t *core,
    const oma_frame_t *received,
    const uint8_t message_id[OMA_MESSAGE_ID_BYTES],
    uint8_t ack_status,
    oma_core_effects_t *effects
)
{
    if (core == NULL || received == NULL || message_id == NULL || effects == NULL ||
        ack_status > 0x02U) {
        return OMA_CORE_INVALID_ARGUMENT;
    }

    clear_effects(effects);
    make_ack(core, received, message_id, ack_status, &effects->frames[0]);
    effects->frame_count = 1U;
    return OMA_CORE_OK;
}

oma_core_status_t oma_core_make_error_response(
    const oma_core_t *core,
    const oma_frame_t *received,
    const uint8_t message_id[OMA_MESSAGE_ID_BYTES],
    uint16_t error_code,
    oma_core_effects_t *effects
)
{
    if (core == NULL || received == NULL || message_id == NULL || effects == NULL ||
        error_code < 0x0001U || error_code > 0x0010U) {
        return OMA_CORE_INVALID_ARGUMENT;
    }

    clear_effects(effects);
    make_error(core, received, message_id, error_code, &effects->frames[0]);
    effects->frame_count = 1U;
    return OMA_CORE_OK;
}

oma_core_status_t oma_core_start_greet(
    oma_core_t *core,
    const uint8_t peer_id[OMA_ID_BYTES],
    const uint8_t message_id[OMA_MESSAGE_ID_BYTES],
    oma_core_effects_t *effects
)
{
    oma_frame_t *frame;

    if (core == NULL || peer_id == NULL || message_id == NULL || effects == NULL ||
        !bytes_nonzero(peer_id, OMA_ID_BYTES)) {
        return OMA_CORE_INVALID_ARGUMENT;
    }
    if (core->state != OMA_CORE_IDLE) {
        return OMA_CORE_INVALID_STATE;
    }

    clear_effects(effects);
    frame = &effects->frames[0];
    frame->version = OMA_PROTOCOL_VERSION;
    frame->type = OMA_MESSAGE_INTERACTION_REQUEST;
    frame->flags = OMA_FLAG_ACK_REQUIRED;
    memcpy(frame->message_id, message_id, OMA_MESSAGE_ID_BYTES);
    memcpy(frame->source_id, core->oma_id, OMA_ID_BYTES);
    memcpy(frame->destination_id, peer_id, OMA_ID_BYTES);
    frame->payload_length = 1U;
    frame->payload[0] = 0x01U;
    effects->frame_count = 1U;

    core->state = OMA_CORE_ACTIVE;
    core->phase = OMA_ACTIVE_OUTGOING_WAIT_RESULT;
    memcpy(core->active_interaction_source, core->oma_id, OMA_ID_BYTES);
    memcpy(core->active_interaction_message, message_id, OMA_MESSAGE_ID_BYTES);
    memcpy(core->active_peer_id, peer_id, OMA_ID_BYTES);
    return OMA_CORE_OK;
}

oma_core_status_t oma_core_receive_frame(
    oma_core_t *core,
    const oma_frame_t *frame,
    uint32_t now_ms,
    const uint8_t response_message_id[OMA_MESSAGE_ID_BYTES],
    oma_core_effects_t *effects
)
{
    if (core == NULL || frame == NULL || response_message_id == NULL || effects == NULL) {
        return OMA_CORE_INVALID_ARGUMENT;
    }
    clear_effects(effects);

    if (frame->type == OMA_MESSAGE_WORLD_EVENT) {
        const uint64_t sequence = read_u64_be(frame->payload);

        if (sequence > core->highest_world_sequence_seen) {
            core->highest_world_sequence_seen = sequence;
        }
        if (sequence <= core->last_world_sequence) {
            make_ack(core, frame, response_message_id, 0x02U, &effects->frames[0]);
            effects->frame_count = 1U;
            return OMA_CORE_OK;
        }
        if (sequence != core->last_world_sequence + 1U) {
            core->world_sequence_gap = true;
            make_error(core, frame, response_message_id, 0x000cU, &effects->frames[0]);
            effects->frame_count = 1U;
            return OMA_CORE_OK;
        }
        if (frame->payload[8] == 0x01U) {
            core->mood = apply_bounded_delta(core->mood, 10);
        }
        core->last_world_sequence = sequence;
        core->world_sequence_gap =
            core->last_world_sequence < core->highest_world_sequence_seen;
        make_ack(core, frame, response_message_id, 0x01U, &effects->frames[0]);
        effects->frame_count = 1U;
        return OMA_CORE_OK;
    }

    if (frame->type == OMA_MESSAGE_INTERACTION_RESULT) {
        const uint8_t *expected_source =
            memcmp(core->active_interaction_source, core->oma_id, OMA_ID_BYTES) == 0 ?
            core->active_peer_id : core->oma_id;
        uint8_t result;

        if (memcmp(frame->destination_id, core->oma_id, OMA_ID_BYTES) != 0) {
            return OMA_CORE_UNRELATED_FRAME;
        }
        if (ledger_contains(core, frame->payload, &frame->payload[16])) {
            make_ack(core, frame, response_message_id, 0x02U, &effects->frames[0]);
            effects->frame_count = 1U;
            return OMA_CORE_OK;
        }
        if (memcmp(frame->source_id, expected_source, OMA_ID_BYTES) != 0) {
            return OMA_CORE_UNRELATED_FRAME;
        }
        if (core->state != OMA_CORE_ACTIVE ||
            (core->phase != OMA_ACTIVE_INCOMING_WAIT_RESULT &&
                core->phase != OMA_ACTIVE_OUTGOING_WAIT_RESULT) ||
            memcmp(frame->payload, core->active_interaction_source, OMA_ID_BYTES) != 0 ||
            memcmp(&frame->payload[16], core->active_interaction_message,
                OMA_MESSAGE_ID_BYTES) != 0) {
            return OMA_CORE_INVALID_STATE;
        }

        result = frame->payload[24];
        effects->summary.valid = true;
        memcpy(effects->summary.interaction_source,
            core->active_interaction_source, OMA_ID_BYTES);
        memcpy(effects->summary.interaction_message,
            core->active_interaction_message, OMA_MESSAGE_ID_BYTES);
        memcpy(effects->summary.peer_id, core->active_peer_id, OMA_ID_BYTES);
        effects->summary.result = result;
        effects->summary.mood_before = core->mood;
        effects->summary.energy_before = core->energy;
        effects->summary.friend_count_before = core->friend_count;
        effects->summary.applied = true;
        if (result == 0x01U) {
            core->mood = core->mood > 95U ? 100U : (uint8_t)(core->mood + 5U);
            if (core->friend_count < UINT16_MAX) {
                ++core->friend_count;
            }
            effects->summary.state_changed = true;
        }
        effects->summary.mood_after = core->mood;
        effects->summary.energy_after = core->energy;
        effects->summary.friend_count_after = core->friend_count;
        ledger_add(core, core->active_interaction_source, core->active_interaction_message);
        make_ack(core, frame, response_message_id, 0x01U, &effects->frames[0]);
        effects->frame_count = 1U;
        core->state = OMA_CORE_IDLE;
        core->phase = OMA_ACTIVE_NONE;
        core->decision_timed_out = false;
        return OMA_CORE_OK;
    }

    if (frame->type != OMA_MESSAGE_INTERACTION_REQUEST ||
        memcmp(frame->destination_id, core->oma_id, OMA_ID_BYTES) != 0) {
        return OMA_CORE_UNRELATED_FRAME;
    }
    if (duplicate_contains(core, frame->source_id, frame->message_id)) {
        make_ack(core, frame, response_message_id, 0x02U, &effects->frames[0]);
        effects->frame_count = 1U;
        return OMA_CORE_OK;
    }
    if (core->state != OMA_CORE_IDLE) {
        make_error(core, frame, response_message_id, 0x000dU, &effects->frames[0]);
        effects->frame_count = 1U;
        return OMA_CORE_OK;
    }

    core->state = OMA_CORE_ACTIVE;
    core->phase = OMA_ACTIVE_INCOMING_WAIT_DECISION;
    core->decision_deadline_ms = now_ms + OMA_CORE_DECISION_TIMEOUT_MS;
    core->decision_timed_out = false;
    memcpy(core->active_interaction_source, frame->source_id, OMA_ID_BYTES);
    memcpy(core->active_interaction_message, frame->message_id, OMA_MESSAGE_ID_BYTES);
    memcpy(core->active_peer_id, frame->source_id, OMA_ID_BYTES);
    duplicate_add(core, frame->source_id, frame->message_id);
    make_ack(core, frame, response_message_id, 0x00U, &effects->frames[0]);
    effects->frame_count = 1U;
    return OMA_CORE_OK;
}

oma_core_status_t oma_core_decide(
    oma_core_t *core,
    bool accept,
    uint32_t now_ms,
    const uint8_t message_id[OMA_MESSAGE_ID_BYTES],
    oma_core_effects_t *effects
)
{
    oma_frame_t *decision;

    if (core == NULL || message_id == NULL || effects == NULL) {
        return OMA_CORE_INVALID_ARGUMENT;
    }
    clear_effects(effects);
    if (core->state != OMA_CORE_ACTIVE ||
        core->phase != OMA_ACTIVE_INCOMING_WAIT_DECISION) {
        return OMA_CORE_INVALID_STATE;
    }
    if ((int32_t)(now_ms - core->decision_deadline_ms) >= 0) {
        core->phase = OMA_ACTIVE_INCOMING_WAIT_RESULT;
        core->decision_timed_out = true;
        return OMA_CORE_LATE_DECISION;
    }

    decision = &effects->frames[0];
    decision->version = OMA_PROTOCOL_VERSION;
    decision->type = OMA_MESSAGE_INTERACTION_DECISION;
    decision->flags = OMA_FLAG_RESPONSE | OMA_FLAG_ACK_REQUIRED;
    memcpy(decision->message_id, message_id, OMA_MESSAGE_ID_BYTES);
    memcpy(decision->source_id, core->oma_id, OMA_ID_BYTES);
    decision->payload_length = 25U;
    memcpy(decision->payload, core->active_interaction_source, OMA_ID_BYTES);
    memcpy(&decision->payload[16], core->active_interaction_message, OMA_MESSAGE_ID_BYTES);
    decision->payload[24] = accept ? 0x01U : 0x00U;
    effects->frame_count = 1U;
    core->phase = OMA_ACTIVE_INCOMING_WAIT_RESULT;
    return OMA_CORE_OK;
}

bool oma_core_cancel_active_interaction(oma_core_t *core)
{
    if (core == NULL || core->state != OMA_CORE_ACTIVE) {
        return false;
    }

    core->state = OMA_CORE_IDLE;
    core->phase = OMA_ACTIVE_NONE;
    memset(core->active_interaction_source, 0, OMA_ID_BYTES);
    memset(core->active_interaction_message, 0, OMA_MESSAGE_ID_BYTES);
    memset(core->active_peer_id, 0, OMA_ID_BYTES);
    core->decision_deadline_ms = 0U;
    core->decision_timed_out = false;
    return true;
}

oma_core_status_t oma_core_tick(oma_core_t *core, uint32_t now_ms)
{
    if (core == NULL) {
        return OMA_CORE_INVALID_ARGUMENT;
    }
    if (core->state == OMA_CORE_ACTIVE &&
        core->phase == OMA_ACTIVE_INCOMING_WAIT_DECISION &&
        (int32_t)(now_ms - core->decision_deadline_ms) >= 0) {
        core->phase = OMA_ACTIVE_INCOMING_WAIT_RESULT;
        core->decision_timed_out = true;
    }
    return OMA_CORE_OK;
}

oma_core_status_t oma_core_write_status(
    const oma_core_t *core,
    uint8_t firmware_major,
    uint8_t firmware_minor,
    uint8_t firmware_patch,
    uint8_t state_schema,
    uint8_t status[OMA_CORE_STATUS_BYTES]
)
{
    if (core == NULL || status == NULL) {
        return OMA_CORE_INVALID_ARGUMENT;
    }

    memset(status, 0, OMA_CORE_STATUS_BYTES);
    status[0] = OMA_PROTOCOL_VERSION;
    memcpy(&status[1], core->oma_id, OMA_ID_BYTES);
    status[17] = firmware_major;
    status[18] = firmware_minor;
    status[19] = firmware_patch;
    status[20] = state_schema;
    status[21] = (core->state == OMA_CORE_ACTIVE ? 0x01U : 0U) |
        (core->world_sequence_gap ? 0x02U : 0U);
    status[22] = core->mood;
    status[23] = core->energy;
    status[24] = (uint8_t)(core->friend_count >> 8U);
    status[25] = (uint8_t)core->friend_count;
    return OMA_CORE_OK;
}
