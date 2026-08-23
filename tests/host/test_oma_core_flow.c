#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "oma_core.h"

static const uint8_t OMA_A[OMA_ID_BYTES] = {
    0x00U, 0x01U, 0x02U, 0x03U, 0x04U, 0x05U, 0x06U, 0x07U,
    0x08U, 0x09U, 0x0aU, 0x0bU, 0x0cU, 0x0dU, 0x0eU, 0x0fU,
};
static const uint8_t OMA_B[OMA_ID_BYTES] = {
    0x10U, 0x11U, 0x12U, 0x13U, 0x14U, 0x15U, 0x16U, 0x17U,
    0x18U, 0x19U, 0x1aU, 0x1bU, 0x1cU, 0x1dU, 0x1eU, 0x1fU,
};

static void message_id(uint32_t sequence, uint8_t value[OMA_MESSAGE_ID_BYTES])
{
    memset(value, 0, OMA_MESSAGE_ID_BYTES);
    value[4] = (uint8_t)(sequence >> 24U);
    value[5] = (uint8_t)(sequence >> 16U);
    value[6] = (uint8_t)(sequence >> 8U);
    value[7] = (uint8_t)sequence;
}

static void make_result(
    const uint8_t request_id[OMA_MESSAGE_ID_BYTES],
    const uint8_t destination[OMA_ID_BYTES],
    uint32_t result_message_sequence,
    uint8_t result,
    oma_frame_t *frame
)
{
    memset(frame, 0, sizeof(*frame));
    frame->version = OMA_PROTOCOL_VERSION;
    frame->type = OMA_MESSAGE_INTERACTION_RESULT;
    frame->flags = OMA_FLAG_RESPONSE | OMA_FLAG_ACK_REQUIRED;
    message_id(result_message_sequence, frame->message_id);
    memcpy(frame->source_id, OMA_B, OMA_ID_BYTES);
    memcpy(frame->destination_id, destination, OMA_ID_BYTES);
    frame->payload_length = 25U;
    memcpy(frame->payload, OMA_A, OMA_ID_BYTES);
    memcpy(&frame->payload[16], request_id, OMA_MESSAGE_ID_BYTES);
    frame->payload[24] = result;
}

static int test_two_oma_accept_flow_applies_once_on_both(void)
{
    uint8_t request_id[OMA_MESSAGE_ID_BYTES];
    uint8_t response_id[OMA_MESSAGE_ID_BYTES];
    oma_core_t a;
    oma_core_t b;
    oma_core_effects_t effects;
    oma_frame_t request;
    oma_frame_t result;

    message_id(1U, request_id);
    if (oma_core_init(&a, OMA_A) != OMA_CORE_OK ||
        oma_core_init(&b, OMA_B) != OMA_CORE_OK ||
        oma_core_start_greet(&a, OMA_B, request_id, &effects) != OMA_CORE_OK) {
        return 1;
    }
    request = effects.frames[0];
    message_id(2U, response_id);
    if (oma_core_receive_frame(&b, &request, 100U, response_id, &effects) != OMA_CORE_OK) {
        return 1;
    }
    message_id(3U, response_id);
    if (oma_core_decide(&b, true, 15099U, response_id, &effects) != OMA_CORE_OK ||
        effects.frame_count != 1U || effects.frames[0].payload[24] != 0x01U) {
        return 1;
    }

    make_result(request_id, OMA_A, 4U, 0x01U, &result);
    message_id(6U, response_id);
    if (oma_core_receive_frame(&a, &result, 200U, response_id, &effects) != OMA_CORE_OK ||
        !effects.summary.valid || !effects.summary.state_changed) {
        return 1;
    }
    make_result(request_id, OMA_B, 5U, 0x01U, &result);
    message_id(7U, response_id);
    if (oma_core_receive_frame(&b, &result, 201U, response_id, &effects) != OMA_CORE_OK ||
        !effects.summary.valid || !effects.summary.state_changed ||
        a.state != OMA_CORE_IDLE || b.state != OMA_CORE_IDLE ||
        a.mood != 55U || b.mood != 55U ||
        a.friend_count != 1U || b.friend_count != 1U) {
        return 1;
    }

    message_id(8U, response_id);
    if (oma_core_receive_frame(&b, &result, 202U, response_id, &effects) != OMA_CORE_OK ||
        effects.frames[0].payload[24] != 0x02U || effects.summary.valid ||
        b.mood != 55U || b.friend_count != 1U) {
        return 1;
    }
    return 0;
}

static int test_timeout_rejects_late_decision_but_accepts_authoritative_result(void)
{
    uint8_t request_id[OMA_MESSAGE_ID_BYTES];
    uint8_t response_id[OMA_MESSAGE_ID_BYTES];
    oma_core_t a;
    oma_core_t b;
    oma_core_effects_t effects;
    oma_frame_t request;
    oma_frame_t result;

    message_id(1U, request_id);
    if (oma_core_init(&a, OMA_A) != OMA_CORE_OK ||
        oma_core_init(&b, OMA_B) != OMA_CORE_OK ||
        oma_core_start_greet(&a, OMA_B, request_id, &effects) != OMA_CORE_OK) {
        return 1;
    }
    request = effects.frames[0];
    message_id(2U, response_id);
    if (oma_core_receive_frame(&b, &request, 100U, response_id, &effects) != OMA_CORE_OK ||
        oma_core_tick(&b, 15100U) != OMA_CORE_OK) {
        return 1;
    }
    message_id(3U, response_id);
    if (oma_core_decide(&b, true, 15100U, response_id, &effects) != OMA_CORE_INVALID_STATE ||
        effects.frame_count != 0U) {
        return 1;
    }

    make_result(request_id, OMA_B, 5U, 0x02U, &result);
    message_id(6U, response_id);
    if (oma_core_receive_frame(&b, &result, 15200U, response_id, &effects) != OMA_CORE_OK ||
        b.state != OMA_CORE_IDLE || b.mood != 50U || b.friend_count != 0U ||
        !effects.summary.valid || effects.summary.result != 0x02U ||
        !effects.summary.applied || effects.summary.state_changed) {
        return 1;
    }
    return 0;
}

int main(void)
{
    if (test_two_oma_accept_flow_applies_once_on_both() != 0) {
        fputs("FAIL two-Oma accept flow\n", stderr);
        return 1;
    }
    if (test_timeout_rejects_late_decision_but_accepts_authoritative_result() != 0) {
        fputs("FAIL decision timeout flow\n", stderr);
        return 1;
    }
    puts("PASS oma core end-to-end flows");
    return 0;
}
