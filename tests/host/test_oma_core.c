#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "oma_core.h"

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

static int test_start_greet_emits_one_frozen_request(void)
{
    static const uint8_t oma_id[OMA_ID_BYTES] = {
        0x00U, 0x01U, 0x02U, 0x03U, 0x04U, 0x05U, 0x06U, 0x07U,
        0x08U, 0x09U, 0x0aU, 0x0bU, 0x0cU, 0x0dU, 0x0eU, 0x0fU,
    };
    static const uint8_t peer_id[OMA_ID_BYTES] = {
        0x10U, 0x11U, 0x12U, 0x13U, 0x14U, 0x15U, 0x16U, 0x17U,
        0x18U, 0x19U, 0x1aU, 0x1bU, 0x1cU, 0x1dU, 0x1eU, 0x1fU,
    };
    static const uint8_t message_id[OMA_MESSAGE_ID_BYTES] = {
        0x00U, 0x00U, 0x00U, 0x01U, 0x00U, 0x00U, 0x00U, 0x01U,
    };
    uint8_t encoded[OMA_FRAME_MAX_BYTES];
    uint8_t expected[OMA_FRAME_MAX_BYTES];
    size_t encoded_length = 0U;
    const size_t expected_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin", expected, sizeof(expected));
    oma_core_t core;
    oma_core_effects_t effects;

    if (oma_core_init(&core, oma_id) != OMA_CORE_OK ||
        oma_core_start_greet(&core, peer_id, message_id, &effects) != OMA_CORE_OK ||
        core.state != OMA_CORE_ACTIVE || core.phase != OMA_ACTIVE_OUTGOING_WAIT_RESULT ||
        effects.frame_count != 1U ||
        oma_protocol_encode(&effects.frames[0], encoded, sizeof(encoded), &encoded_length) !=
            OMA_PROTOCOL_OK ||
        encoded_length != expected_length || memcmp(encoded, expected, encoded_length) != 0) {
        fprintf(stderr, "FAIL start greet frozen request\n");
        return 1;
    }
    return 0;
}

static int test_incoming_request_sets_exact_deadline_and_acknowledges_receipt(void)
{
    static const uint8_t destination_id[OMA_ID_BYTES] = {
        0x10U, 0x11U, 0x12U, 0x13U, 0x14U, 0x15U, 0x16U, 0x17U,
        0x18U, 0x19U, 0x1aU, 0x1bU, 0x1cU, 0x1dU, 0x1eU, 0x1fU,
    };
    static const uint8_t response_message_id[OMA_MESSAGE_ID_BYTES] = {
        0x00U, 0x00U, 0x00U, 0x01U, 0x00U, 0x00U, 0x00U, 0x02U,
    };
    uint8_t wire[OMA_FRAME_MAX_BYTES];
    size_t wire_length;
    oma_frame_t request;
    oma_frame_t *ack;
    oma_core_t core;
    oma_core_effects_t effects;

    wire_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin", wire, sizeof(wire));
    if (oma_protocol_decode(wire, wire_length, &request) != OMA_PROTOCOL_OK ||
        oma_core_init(&core, destination_id) != OMA_CORE_OK ||
        oma_core_receive_frame(&core, &request, 100U, response_message_id, &effects) != OMA_CORE_OK) {
        fprintf(stderr, "FAIL incoming request setup\n");
        return 1;
    }

    ack = &effects.frames[0];
    if (core.state != OMA_CORE_ACTIVE || core.phase != OMA_ACTIVE_INCOMING_WAIT_DECISION ||
        core.decision_deadline_ms != 15100U || effects.frame_count != 1U ||
        ack->type != OMA_MESSAGE_ACK || ack->flags != OMA_FLAG_RESPONSE ||
        memcmp(ack->source_id, destination_id, OMA_ID_BYTES) != 0 ||
        memcmp(ack->destination_id, request.source_id, OMA_ID_BYTES) != 0 ||
        ack->payload_length != 25U ||
        memcmp(ack->payload, request.source_id, OMA_ID_BYTES) != 0 ||
        memcmp(&ack->payload[16], request.message_id, OMA_MESSAGE_ID_BYTES) != 0 ||
        ack->payload[24] != 0x00U ||
        oma_protocol_encode(ack, wire, sizeof(wire), &wire_length) != OMA_PROTOCOL_OK) {
        fprintf(stderr, "FAIL incoming request state or ACK\n");
        return 1;
    }
    return 0;
}

static int test_duplicate_incoming_request_is_acknowledged_without_new_state(void)
{
    static const uint8_t oma_id[OMA_ID_BYTES] = {
        0x10U, 0x11U, 0x12U, 0x13U, 0x14U, 0x15U, 0x16U, 0x17U,
        0x18U, 0x19U, 0x1aU, 0x1bU, 0x1cU, 0x1dU, 0x1eU, 0x1fU,
    };
    static const uint8_t first_ack_id[OMA_MESSAGE_ID_BYTES] = {0, 0, 0, 1, 0, 0, 0, 2};
    static const uint8_t duplicate_ack_id[OMA_MESSAGE_ID_BYTES] = {0, 0, 0, 1, 0, 0, 0, 3};
    uint8_t wire[OMA_FRAME_MAX_BYTES];
    size_t wire_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin", wire, sizeof(wire));
    oma_frame_t request;
    oma_core_t core;
    oma_core_effects_t effects;

    if (oma_protocol_decode(wire, wire_length, &request) != OMA_PROTOCOL_OK ||
        oma_core_init(&core, oma_id) != OMA_CORE_OK ||
        oma_core_receive_frame(&core, &request, 100U, first_ack_id, &effects) != OMA_CORE_OK ||
        oma_core_receive_frame(&core, &request, 101U, duplicate_ack_id, &effects) != OMA_CORE_OK ||
        core.state != OMA_CORE_ACTIVE || core.phase != OMA_ACTIVE_INCOMING_WAIT_DECISION ||
        core.decision_deadline_ms != 15100U || effects.frame_count != 1U ||
        effects.frames[0].type != OMA_MESSAGE_ACK || effects.frames[0].payload[24] != 0x02U) {
        fprintf(stderr, "FAIL duplicate incoming request\n");
        return 1;
    }
    return 0;
}

static int test_new_request_while_active_returns_invalid_state_error(void)
{
    static const uint8_t oma_id[OMA_ID_BYTES] = {
        0x10U, 0x11U, 0x12U, 0x13U, 0x14U, 0x15U, 0x16U, 0x17U,
        0x18U, 0x19U, 0x1aU, 0x1bU, 0x1cU, 0x1dU, 0x1eU, 0x1fU,
    };
    static const uint8_t first_ack_id[OMA_MESSAGE_ID_BYTES] = {0, 0, 0, 1, 0, 0, 0, 2};
    static const uint8_t error_id[OMA_MESSAGE_ID_BYTES] = {0, 0, 0, 1, 0, 0, 0, 3};
    static const uint8_t retry_error_id[OMA_MESSAGE_ID_BYTES] = {0, 0, 0, 1, 0, 0, 0, 4};
    uint8_t wire[OMA_FRAME_MAX_BYTES];
    size_t wire_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin", wire, sizeof(wire));
    oma_frame_t request;
    oma_core_t core;
    oma_core_effects_t effects;

    if (oma_protocol_decode(wire, wire_length, &request) != OMA_PROTOCOL_OK ||
        oma_core_init(&core, oma_id) != OMA_CORE_OK ||
        oma_core_receive_frame(&core, &request, 100U, first_ack_id, &effects) != OMA_CORE_OK) {
        fprintf(stderr, "FAIL active request setup\n");
        return 1;
    }
    ++request.message_id[7];
    if (oma_core_receive_frame(&core, &request, 101U, error_id, &effects) != OMA_CORE_OK ||
        core.phase != OMA_ACTIVE_INCOMING_WAIT_DECISION || core.decision_deadline_ms != 15100U ||
        effects.frame_count != 1U || effects.frames[0].type != OMA_MESSAGE_ERROR ||
        effects.frames[0].payload[24] != 0x00U || effects.frames[0].payload[25] != 0x0dU) {
        fprintf(stderr, "FAIL active request invalid-state error\n");
        return 1;
    }
    if (oma_core_receive_frame(&core, &request, 102U, retry_error_id, &effects) != OMA_CORE_OK ||
        effects.frame_count != 1U || effects.frames[0].type != OMA_MESSAGE_ERROR ||
        effects.frames[0].payload[24] != 0x00U || effects.frames[0].payload[25] != 0x0dU) {
        fprintf(stderr, "FAIL repeated active request changed outcome\n");
        return 1;
    }
    return 0;
}

static int test_select_before_deadline_emits_one_accept_decision(void)
{
    static const uint8_t oma_id[OMA_ID_BYTES] = {
        0x10U, 0x11U, 0x12U, 0x13U, 0x14U, 0x15U, 0x16U, 0x17U,
        0x18U, 0x19U, 0x1aU, 0x1bU, 0x1cU, 0x1dU, 0x1eU, 0x1fU,
    };
    static const uint8_t ack_id[OMA_MESSAGE_ID_BYTES] = {0, 0, 0, 1, 0, 0, 0, 2};
    static const uint8_t decision_id[OMA_MESSAGE_ID_BYTES] = {0, 0, 0, 1, 0, 0, 0, 3};
    uint8_t wire[OMA_FRAME_MAX_BYTES];
    size_t wire_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin", wire, sizeof(wire));
    oma_frame_t request;
    oma_frame_t *decision;
    oma_core_t core;
    oma_core_effects_t effects;

    if (oma_protocol_decode(wire, wire_length, &request) != OMA_PROTOCOL_OK ||
        oma_core_init(&core, oma_id) != OMA_CORE_OK ||
        oma_core_receive_frame(&core, &request, 100U, ack_id, &effects) != OMA_CORE_OK ||
        oma_core_decide(&core, true, 15099U, decision_id, &effects) != OMA_CORE_OK) {
        fprintf(stderr, "FAIL accept decision setup\n");
        return 1;
    }

    decision = &effects.frames[0];
    if (core.phase != OMA_ACTIVE_INCOMING_WAIT_RESULT || effects.frame_count != 1U ||
        decision->type != OMA_MESSAGE_INTERACTION_DECISION ||
        decision->flags != (OMA_FLAG_RESPONSE | OMA_FLAG_ACK_REQUIRED) ||
        memcmp(decision->source_id, oma_id, OMA_ID_BYTES) != 0 ||
        memcmp(decision->destination_id, (uint8_t[OMA_ID_BYTES]){0}, OMA_ID_BYTES) != 0 ||
        decision->payload_length != 25U ||
        memcmp(decision->payload, request.source_id, OMA_ID_BYTES) != 0 ||
        memcmp(&decision->payload[16], request.message_id, OMA_MESSAGE_ID_BYTES) != 0 ||
        decision->payload[24] != 0x01U ||
        oma_protocol_encode(decision, wire, sizeof(wire), &wire_length) != OMA_PROTOCOL_OK) {
        fprintf(stderr, "FAIL accept decision frame\n");
        return 1;
    }
    return 0;
}

static int test_tick_expires_decision_at_exact_deadline(void)
{
    static const uint8_t oma_id[OMA_ID_BYTES] = {
        0x10U, 0x11U, 0x12U, 0x13U, 0x14U, 0x15U, 0x16U, 0x17U,
        0x18U, 0x19U, 0x1aU, 0x1bU, 0x1cU, 0x1dU, 0x1eU, 0x1fU,
    };
    static const uint8_t ack_id[OMA_MESSAGE_ID_BYTES] = {0, 0, 0, 1, 0, 0, 0, 2};
    uint8_t wire[OMA_FRAME_MAX_BYTES];
    size_t wire_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin", wire, sizeof(wire));
    oma_frame_t request;
    oma_core_t core;
    oma_core_effects_t effects;

    if (oma_protocol_decode(wire, wire_length, &request) != OMA_PROTOCOL_OK ||
        oma_core_init(&core, oma_id) != OMA_CORE_OK ||
        oma_core_receive_frame(&core, &request, 100U, ack_id, &effects) != OMA_CORE_OK ||
        oma_core_tick(&core, 15099U) != OMA_CORE_OK ||
        core.phase != OMA_ACTIVE_INCOMING_WAIT_DECISION || core.decision_timed_out ||
        oma_core_tick(&core, 15100U) != OMA_CORE_OK ||
        core.phase != OMA_ACTIVE_INCOMING_WAIT_RESULT || !core.decision_timed_out) {
        fprintf(stderr, "FAIL exact decision deadline\n");
        return 1;
    }
    return 0;
}

static int test_accepted_result_applies_state_and_returns_summary(void)
{
    static const uint8_t oma_id[OMA_ID_BYTES] = {
        0x00U, 0x01U, 0x02U, 0x03U, 0x04U, 0x05U, 0x06U, 0x07U,
        0x08U, 0x09U, 0x0aU, 0x0bU, 0x0cU, 0x0dU, 0x0eU, 0x0fU,
    };
    static const uint8_t peer_id[OMA_ID_BYTES] = {
        0x10U, 0x11U, 0x12U, 0x13U, 0x14U, 0x15U, 0x16U, 0x17U,
        0x18U, 0x19U, 0x1aU, 0x1bU, 0x1cU, 0x1dU, 0x1eU, 0x1fU,
    };
    static const uint8_t request_id[OMA_MESSAGE_ID_BYTES] = {0, 0, 0, 1, 0, 0, 0, 1};
    static const uint8_t ack_id[OMA_MESSAGE_ID_BYTES] = {0, 0, 0, 1, 0, 0, 0, 4};
    uint8_t wire[OMA_FRAME_MAX_BYTES];
    size_t wire_length = read_fixture(
        "protocol/vectors/valid/interaction-result.bin", wire, sizeof(wire));
    oma_frame_t result;
    oma_core_t core;
    oma_core_effects_t effects;

    if (oma_protocol_decode(wire, wire_length, &result) != OMA_PROTOCOL_OK ||
        oma_core_init(&core, oma_id) != OMA_CORE_OK ||
        oma_core_start_greet(&core, peer_id, request_id, &effects) != OMA_CORE_OK ||
        oma_core_receive_frame(&core, &result, 200U, ack_id, &effects) != OMA_CORE_OK) {
        fprintf(stderr, "FAIL accepted result setup\n");
        return 1;
    }

    if (core.state != OMA_CORE_IDLE || core.phase != OMA_ACTIVE_NONE ||
        core.mood != 55U || core.energy != 50U || core.friend_count != 1U ||
        effects.frame_count != 1U || effects.frames[0].type != OMA_MESSAGE_ACK ||
        effects.frames[0].payload[24] != 0x01U || !effects.summary.valid ||
        effects.summary.result != 0x01U || !effects.summary.applied ||
        !effects.summary.state_changed || effects.summary.mood_before != 50U ||
        effects.summary.mood_after != 55U || effects.summary.friend_count_before != 0U ||
        effects.summary.friend_count_after != 1U) {
        fprintf(stderr, "FAIL accepted result state or summary\n");
        return 1;
    }
    return 0;
}

static int test_duplicate_interaction_result_is_ignored(void)
{
    static const uint8_t oma_id[OMA_ID_BYTES] = {
        0x00U, 0x01U, 0x02U, 0x03U, 0x04U, 0x05U, 0x06U, 0x07U,
        0x08U, 0x09U, 0x0aU, 0x0bU, 0x0cU, 0x0dU, 0x0eU, 0x0fU,
    };
    static const uint8_t peer_id[OMA_ID_BYTES] = {
        0x10U, 0x11U, 0x12U, 0x13U, 0x14U, 0x15U, 0x16U, 0x17U,
        0x18U, 0x19U, 0x1aU, 0x1bU, 0x1cU, 0x1dU, 0x1eU, 0x1fU,
    };
    static const uint8_t request_id[OMA_MESSAGE_ID_BYTES] = {0, 0, 0, 1, 0, 0, 0, 1};
    static const uint8_t first_ack_id[OMA_MESSAGE_ID_BYTES] = {0, 0, 0, 1, 0, 0, 0, 4};
    static const uint8_t duplicate_ack_id[OMA_MESSAGE_ID_BYTES] = {0, 0, 0, 1, 0, 0, 0, 5};
    uint8_t wire[OMA_FRAME_MAX_BYTES];
    size_t wire_length = read_fixture(
        "protocol/vectors/valid/interaction-result.bin", wire, sizeof(wire));
    oma_frame_t result;
    oma_core_t core;
    oma_core_effects_t effects;

    if (oma_protocol_decode(wire, wire_length, &result) != OMA_PROTOCOL_OK ||
        oma_core_init(&core, oma_id) != OMA_CORE_OK ||
        oma_core_start_greet(&core, peer_id, request_id, &effects) != OMA_CORE_OK ||
        oma_core_receive_frame(&core, &result, 200U, first_ack_id, &effects) != OMA_CORE_OK ||
        oma_core_receive_frame(&core, &result, 201U, duplicate_ack_id, &effects) != OMA_CORE_OK ||
        core.mood != 55U || core.friend_count != 1U || effects.frame_count != 1U ||
        effects.frames[0].payload[24] != 0x02U || effects.summary.valid) {
        fprintf(stderr, "FAIL duplicate interaction result\n");
        return 1;
    }
    return 0;
}

static int test_world_mood_boost_applies_next_sequence_once(void)
{
    static const uint8_t oma_id[OMA_ID_BYTES] = {
        0x00U, 0x01U, 0x02U, 0x03U, 0x04U, 0x05U, 0x06U, 0x07U,
        0x08U, 0x09U, 0x0aU, 0x0bU, 0x0cU, 0x0dU, 0x0eU, 0x0fU,
    };
    static const uint8_t first_ack_id[OMA_MESSAGE_ID_BYTES] = {0, 0, 0, 1, 0, 0, 0, 6};
    static const uint8_t duplicate_ack_id[OMA_MESSAGE_ID_BYTES] = {0, 0, 0, 1, 0, 0, 0, 7};
    uint8_t wire[OMA_FRAME_MAX_BYTES];
    size_t wire_length = read_fixture(
        "protocol/vectors/valid/world-event.bin", wire, sizeof(wire));
    oma_frame_t event;
    oma_core_t core;
    oma_core_effects_t effects;

    if (oma_protocol_decode(wire, wire_length, &event) != OMA_PROTOCOL_OK ||
        oma_core_init(&core, oma_id) != OMA_CORE_OK ||
        oma_core_receive_frame(&core, &event, 0U, first_ack_id, &effects) != OMA_CORE_OK ||
        core.mood != 60U || core.last_world_sequence != 1U || core.world_sequence_gap ||
        effects.frame_count != 1U || effects.frames[0].payload[24] != 0x01U ||
        oma_core_receive_frame(&core, &event, 1U, duplicate_ack_id, &effects) != OMA_CORE_OK ||
        core.mood != 60U || core.last_world_sequence != 1U ||
        effects.frame_count != 1U || effects.frames[0].payload[24] != 0x02U) {
        fprintf(stderr, "FAIL world sequence apply once\n");
        return 1;
    }
    return 0;
}

static int test_world_sequence_gap_emits_error_without_state_change(void)
{
    static const uint8_t oma_id[OMA_ID_BYTES] = {
        0x00U, 0x01U, 0x02U, 0x03U, 0x04U, 0x05U, 0x06U, 0x07U,
        0x08U, 0x09U, 0x0aU, 0x0bU, 0x0cU, 0x0dU, 0x0eU, 0x0fU,
    };
    static const uint8_t error_id[OMA_MESSAGE_ID_BYTES] = {0, 0, 0, 1, 0, 0, 0, 8};
    uint8_t wire[OMA_FRAME_MAX_BYTES];
    size_t wire_length = read_fixture(
        "protocol/vectors/valid/world-event.bin", wire, sizeof(wire));
    oma_frame_t event;
    oma_core_t core;
    oma_core_effects_t effects;

    if (oma_protocol_decode(wire, wire_length, &event) != OMA_PROTOCOL_OK) {
        fprintf(stderr, "FAIL world gap fixture\n");
        return 1;
    }
    event.payload[7] = 3U;
    if (oma_core_init(&core, oma_id) != OMA_CORE_OK ||
        oma_core_receive_frame(&core, &event, 0U, error_id, &effects) != OMA_CORE_OK ||
        core.mood != 50U || core.last_world_sequence != 0U || !core.world_sequence_gap ||
        effects.frame_count != 1U || effects.frames[0].type != OMA_MESSAGE_ERROR ||
        effects.frames[0].payload[24] != 0x00U || effects.frames[0].payload[25] != 0x0cU ||
        oma_protocol_encode(&effects.frames[0], wire, sizeof(wire), &wire_length) !=
            OMA_PROTOCOL_OK) {
        fprintf(stderr, "FAIL world sequence gap error\n");
        return 1;
    }
    return 0;
}

static int test_result_requires_authoritative_source_and_result_phase(void)
{
    static const uint8_t local_id[OMA_ID_BYTES] = {
        0x00U, 0x01U, 0x02U, 0x03U, 0x04U, 0x05U, 0x06U, 0x07U,
        0x08U, 0x09U, 0x0aU, 0x0bU, 0x0cU, 0x0dU, 0x0eU, 0x0fU,
    };
    static const uint8_t peer_id[OMA_ID_BYTES] = {
        0x10U, 0x11U, 0x12U, 0x13U, 0x14U, 0x15U, 0x16U, 0x17U,
        0x18U, 0x19U, 0x1aU, 0x1bU, 0x1cU, 0x1dU, 0x1eU, 0x1fU,
    };
    static const uint8_t request_id[OMA_MESSAGE_ID_BYTES] = {0, 0, 0, 1, 0, 0, 0, 1};
    static const uint8_t response_id[OMA_MESSAGE_ID_BYTES] = {0, 0, 0, 1, 0, 0, 0, 9};
    uint8_t wire[OMA_FRAME_MAX_BYTES];
    size_t wire_length = read_fixture(
        "protocol/vectors/valid/interaction-result.bin", wire, sizeof(wire));
    oma_frame_t result;
    oma_core_t core;
    oma_core_effects_t effects;

    if (oma_protocol_decode(wire, wire_length, &result) != OMA_PROTOCOL_OK ||
        oma_core_init(&core, local_id) != OMA_CORE_OK ||
        oma_core_start_greet(&core, peer_id, request_id, &effects) != OMA_CORE_OK) {
        fprintf(stderr, "FAIL authoritative result setup\n");
        return 1;
    }
    result.source_id[0] ^= 0x80U;
    if (oma_core_receive_frame(&core, &result, 200U, response_id, &effects) !=
            OMA_CORE_UNRELATED_FRAME ||
        core.state != OMA_CORE_ACTIVE || core.phase != OMA_ACTIVE_OUTGOING_WAIT_RESULT ||
        core.mood != 50U || core.friend_count != 0U || effects.frame_count != 0U) {
        fprintf(stderr, "FAIL wrong-source result authorization\n");
        return 1;
    }

    wire_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin", wire, sizeof(wire));
    if (oma_protocol_decode(wire, wire_length, &result) != OMA_PROTOCOL_OK ||
        oma_core_init(&core, peer_id) != OMA_CORE_OK ||
        oma_core_receive_frame(&core, &result, 100U, response_id, &effects) != OMA_CORE_OK) {
        fprintf(stderr, "FAIL pre-decision result setup\n");
        return 1;
    }
    wire_length = read_fixture(
        "protocol/vectors/valid/interaction-result.bin", wire, sizeof(wire));
    if (oma_protocol_decode(wire, wire_length, &result) != OMA_PROTOCOL_OK) {
        fprintf(stderr, "FAIL pre-decision result fixture\n");
        return 1;
    }
    memcpy(result.destination_id, peer_id, OMA_ID_BYTES);
    memcpy(result.source_id, peer_id, OMA_ID_BYTES);
    if (oma_core_receive_frame(&core, &result, 101U, response_id, &effects) !=
            OMA_CORE_INVALID_STATE ||
        core.state != OMA_CORE_ACTIVE || core.phase != OMA_ACTIVE_INCOMING_WAIT_DECISION ||
        core.mood != 50U || core.friend_count != 0U || effects.frame_count != 0U) {
        fprintf(stderr, "FAIL pre-decision result authorization\n");
        return 1;
    }
    return 0;
}

static int test_world_gap_remains_until_highest_seen_sequence_applies(void)
{
    static const uint8_t local_id[OMA_ID_BYTES] = {
        0x00U, 0x01U, 0x02U, 0x03U, 0x04U, 0x05U, 0x06U, 0x07U,
        0x08U, 0x09U, 0x0aU, 0x0bU, 0x0cU, 0x0dU, 0x0eU, 0x0fU,
    };
    static const uint8_t response_id[OMA_MESSAGE_ID_BYTES] = {0, 0, 0, 1, 0, 0, 0, 10};
    uint8_t wire[OMA_FRAME_MAX_BYTES];
    size_t wire_length = read_fixture(
        "protocol/vectors/valid/world-event.bin", wire, sizeof(wire));
    oma_frame_t event;
    oma_core_t core;
    oma_core_effects_t effects;

    if (oma_protocol_decode(wire, wire_length, &event) != OMA_PROTOCOL_OK ||
        oma_core_init(&core, local_id) != OMA_CORE_OK) {
        fprintf(stderr, "FAIL persistent world-gap setup\n");
        return 1;
    }
    event.payload[7] = 3U;
    if (oma_core_receive_frame(&core, &event, 0U, response_id, &effects) != OMA_CORE_OK ||
        !core.world_sequence_gap || core.last_world_sequence != 0U) {
        fprintf(stderr, "FAIL persistent world-gap detection\n");
        return 1;
    }
    event.payload[7] = 1U;
    if (oma_core_receive_frame(&core, &event, 1U, response_id, &effects) != OMA_CORE_OK ||
        !core.world_sequence_gap || core.last_world_sequence != 1U) {
        fprintf(stderr, "FAIL persistent world-gap after first catch-up\n");
        return 1;
    }
    event.payload[7] = 2U;
    if (oma_core_receive_frame(&core, &event, 2U, response_id, &effects) != OMA_CORE_OK ||
        !core.world_sequence_gap || core.last_world_sequence != 2U) {
        fprintf(stderr, "FAIL persistent world-gap before high-water apply\n");
        return 1;
    }
    event.payload[7] = 3U;
    if (oma_core_receive_frame(&core, &event, 3U, response_id, &effects) != OMA_CORE_OK ||
        core.world_sequence_gap || core.last_world_sequence != 3U) {
        fprintf(stderr, "FAIL persistent world-gap resolution\n");
        return 1;
    }
    return 0;
}

static int test_status_snapshot_uses_frozen_26_byte_layout(void)
{
    static const uint8_t oma_id[OMA_ID_BYTES] = {
        0x00U, 0x01U, 0x02U, 0x03U, 0x04U, 0x05U, 0x06U, 0x07U,
        0x08U, 0x09U, 0x0aU, 0x0bU, 0x0cU, 0x0dU, 0x0eU, 0x0fU,
    };
    uint8_t status[OMA_CORE_STATUS_BYTES];
    oma_core_t core;

    if (oma_core_init(&core, oma_id) != OMA_CORE_OK ||
        oma_core_write_status(&core, 0U, 1U, 0U, 1U, status) != OMA_CORE_OK ||
        status[0] != OMA_PROTOCOL_VERSION || memcmp(&status[1], oma_id, OMA_ID_BYTES) != 0 ||
        status[17] != 0U || status[18] != 1U || status[19] != 0U || status[20] != 1U ||
        status[21] != 0U || status[22] != 50U || status[23] != 50U ||
        status[24] != 0U || status[25] != 0U) {
        fprintf(stderr, "FAIL frozen status snapshot\n");
        return 1;
    }
    return 0;
}

static int test_builds_bounded_error_response(void)
{
    static const uint8_t response_id[OMA_MESSAGE_ID_BYTES] = {
        0x11U, 0x22U, 0x33U, 0x44U, 0x00U, 0x00U, 0x00U, 0x01U,
    };
    uint8_t wire[OMA_FRAME_MAX_BYTES];
    size_t wire_length;
    oma_frame_t request;
    oma_core_effects_t effects;
    oma_core_t core;

    wire_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin", wire, sizeof(wire));
    if (oma_protocol_decode(wire, wire_length, &request) != OMA_PROTOCOL_OK ||
        oma_core_init(&core, request.destination_id) != OMA_CORE_OK ||
        oma_core_make_error_response(
            &core, &request, response_id, OMA_ERROR_INTERNAL, &effects) != OMA_CORE_OK ||
        effects.frame_count != 1U ||
        effects.frames[0].type != OMA_MESSAGE_ERROR ||
        effects.frames[0].flags != OMA_FLAG_RESPONSE ||
        memcmp(effects.frames[0].source_id, request.destination_id, OMA_ID_BYTES) != 0 ||
        memcmp(effects.frames[0].destination_id, request.source_id, OMA_ID_BYTES) != 0 ||
        effects.frames[0].payload_length != 27U ||
        memcmp(effects.frames[0].payload, request.source_id, OMA_ID_BYTES) != 0 ||
        memcmp(&effects.frames[0].payload[16], request.message_id,
            OMA_MESSAGE_ID_BYTES) != 0 ||
        effects.frames[0].payload[24] != 0x00U ||
        effects.frames[0].payload[25] != 0x10U ||
        effects.frames[0].payload[26] != 0U ||
        oma_protocol_encode(&effects.frames[0], wire, sizeof(wire), &wire_length) !=
            OMA_PROTOCOL_OK ||
        oma_core_make_error_response(
            &core, &request, response_id, 0U, &effects) != OMA_CORE_INVALID_ARGUMENT) {
        fprintf(stderr, "FAIL bounded error response\n");
        return 1;
    }
    return 0;
}

static int test_builds_ack_for_applied_peer_list(void)
{
    static const uint8_t response_id[OMA_MESSAGE_ID_BYTES] = {
        0x11U, 0x22U, 0x33U, 0x44U, 0x00U, 0x00U, 0x00U, 0x02U,
    };
    uint8_t wire[OMA_FRAME_MAX_BYTES];
    size_t wire_length = read_fixture(
        "protocol/vectors/valid/peer-list.bin", wire, sizeof(wire));
    oma_frame_t peer_list;
    oma_core_effects_t effects;
    oma_core_t core;

    if (oma_protocol_decode(wire, wire_length, &peer_list) != OMA_PROTOCOL_OK ||
        oma_core_init(&core, peer_list.destination_id) != OMA_CORE_OK ||
        oma_core_make_ack_response(
            &core, &peer_list, response_id, 0x01U, &effects) != OMA_CORE_OK ||
        effects.frame_count != 1U || effects.frames[0].type != OMA_MESSAGE_ACK ||
        effects.frames[0].flags != OMA_FLAG_RESPONSE ||
        memcmp(effects.frames[0].source_id, peer_list.destination_id, OMA_ID_BYTES) != 0 ||
        memcmp(effects.frames[0].destination_id, peer_list.source_id, OMA_ID_BYTES) != 0 ||
        effects.frames[0].payload_length != 25U ||
        memcmp(effects.frames[0].payload, peer_list.source_id, OMA_ID_BYTES) != 0 ||
        memcmp(&effects.frames[0].payload[16], peer_list.message_id,
            OMA_MESSAGE_ID_BYTES) != 0 || effects.frames[0].payload[24] != 0x01U ||
        oma_protocol_encode(&effects.frames[0], wire, sizeof(wire), &wire_length) !=
            OMA_PROTOCOL_OK ||
        oma_core_make_ack_response(
            &core, &peer_list, response_id, 0x03U, &effects) !=
            OMA_CORE_INVALID_ARGUMENT) {
        fprintf(stderr, "FAIL peer-list ACK response\n");
        return 1;
    }
    return 0;
}

static int test_transport_disconnect_cancels_transient_interaction(void)
{
    static const uint8_t oma_id[OMA_ID_BYTES] = {0x91U};
    static const uint8_t peer_id[OMA_ID_BYTES] = {0x92U};
    static const uint8_t message_id[OMA_MESSAGE_ID_BYTES] = {0x93U};
    oma_core_t core;
    oma_core_effects_t effects;

    if (oma_core_init(&core, oma_id) != OMA_CORE_OK ||
        oma_core_start_greet(&core, peer_id, message_id, &effects) != OMA_CORE_OK) {
        return 1;
    }
    core.mood = 61U;
    core.energy = 47U;
    core.friend_count = 3U;
    core.last_world_sequence = 9U;
    if (!oma_core_cancel_active_interaction(&core) ||
        core.state != OMA_CORE_IDLE || core.phase != OMA_ACTIVE_NONE ||
        core.decision_deadline_ms != 0U || core.decision_timed_out ||
        memcmp(core.active_interaction_source,
            (uint8_t[OMA_ID_BYTES]){0}, OMA_ID_BYTES) != 0 ||
        memcmp(core.active_interaction_message,
            (uint8_t[OMA_MESSAGE_ID_BYTES]){0}, OMA_MESSAGE_ID_BYTES) != 0 ||
        memcmp(core.active_peer_id, (uint8_t[OMA_ID_BYTES]){0}, OMA_ID_BYTES) != 0 ||
        core.mood != 61U || core.energy != 47U || core.friend_count != 3U ||
        core.last_world_sequence != 9U || oma_core_cancel_active_interaction(&core)) {
        fprintf(stderr, "FAIL transport disconnect cancellation\n");
        return 1;
    }
    return 0;
}

int main(void)
{
    if (test_start_greet_emits_one_frozen_request() != 0 ||
        test_incoming_request_sets_exact_deadline_and_acknowledges_receipt() != 0 ||
        test_duplicate_incoming_request_is_acknowledged_without_new_state() != 0 ||
        test_new_request_while_active_returns_invalid_state_error() != 0 ||
        test_select_before_deadline_emits_one_accept_decision() != 0 ||
        test_tick_expires_decision_at_exact_deadline() != 0 ||
        test_accepted_result_applies_state_and_returns_summary() != 0 ||
        test_duplicate_interaction_result_is_ignored() != 0 ||
        test_world_mood_boost_applies_next_sequence_once() != 0 ||
        test_world_sequence_gap_emits_error_without_state_change() != 0 ||
        test_result_requires_authoritative_source_and_result_phase() != 0 ||
        test_world_gap_remains_until_highest_seen_sequence_applies() != 0 ||
        test_status_snapshot_uses_frozen_26_byte_layout() != 0 ||
        test_builds_bounded_error_response() != 0 ||
        test_builds_ack_for_applied_peer_list() != 0 ||
        test_transport_disconnect_cancels_transient_interaction() != 0) {
        return 1;
    }

    puts("PASS oma core start greet");
    return 0;
}
