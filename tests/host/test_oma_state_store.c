#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "oma_state_store.h"

static void make_state(oma_persisted_state_t *state, uint8_t seed, uint8_t mood, uint64_t sequence)
{
    size_t index;

    memset(state, 0, sizeof(*state));
    for (index = 0U; index < OMA_ID_BYTES; ++index) {
        state->oma_id[index] = (uint8_t)(seed + index);
    }
    state->mood = mood;
    state->energy = 40U;
    state->friend_count = 7U;
    state->last_world_sequence = sequence;
    state->interaction_ledger_count = 2U;
    for (index = 0U; index < OMA_ID_BYTES; ++index) {
        state->interaction_ledger_sources[0][index] = (uint8_t)(0x20U + index);
        state->interaction_ledger_sources[1][index] = (uint8_t)(0x40U + index);
    }
    for (index = 0U; index < OMA_MESSAGE_ID_BYTES; ++index) {
        state->interaction_ledger_messages[0][index] = (uint8_t)(0x60U + index);
        state->interaction_ledger_messages[1][index] = (uint8_t)(0x70U + index);
    }
}

static int test_round_trip_and_validation(void)
{
    uint8_t record[OMA_STATE_RECORD_BYTES];
    oma_persisted_state_t input;
    oma_persisted_state_t output;
    uint32_t generation = 0U;

    make_state(&input, 1U, 55U, 12U);
    if (oma_state_record_encode(&input, 7U, record, sizeof(record)) != OMA_STATE_STORE_OK ||
        oma_state_record_decode(record, sizeof(record), &output, &generation) != OMA_STATE_STORE_OK ||
        generation != 7U || memcmp(&input, &output, sizeof(input)) != 0) {
        fprintf(stderr, "FAIL state record round trip\n");
        return 1;
    }

    record[OMA_STATE_RECORD_BYTES - 1U] ^= 0x01U;
    if (oma_state_record_decode(record, sizeof(record), &output, &generation) !=
        OMA_STATE_STORE_CORRUPT) {
        fprintf(stderr, "FAIL state record checksum\n");
        return 1;
    }
    return 0;
}

static int test_latest_valid_record_survives_interrupted_write(void)
{
    uint8_t first[OMA_STATE_RECORD_BYTES];
    uint8_t second[OMA_STATE_RECORD_BYTES];
    oma_persisted_state_t old_state;
    oma_persisted_state_t new_state;
    oma_persisted_state_t selected;
    uint32_t generation = 0U;
    uint8_t slot = 0xffU;

    make_state(&old_state, 1U, 50U, 5U);
    make_state(&new_state, 1U, 60U, 6U);
    if (oma_state_record_encode(&old_state, 10U, first, sizeof(first)) != OMA_STATE_STORE_OK ||
        oma_state_record_encode(&new_state, 11U, second, sizeof(second)) != OMA_STATE_STORE_OK ||
        oma_state_store_select(first, sizeof(first), second, sizeof(second),
            &selected, &generation, &slot) != OMA_STATE_STORE_OK ||
        generation != 11U || slot != 1U || selected.mood != 60U) {
        fprintf(stderr, "FAIL select latest state record\n");
        return 1;
    }

    second[30] ^= 0x80U;
    if (oma_state_store_select(first, sizeof(first), second, sizeof(second),
            &selected, &generation, &slot) != OMA_STATE_STORE_OK ||
        generation != 10U || slot != 0U || selected.mood != 50U) {
        fprintf(stderr, "FAIL retain prior state after corrupt write\n");
        return 1;
    }

    if (oma_state_store_select(first, sizeof(first), second, 40U,
            &selected, &generation, &slot) != OMA_STATE_STORE_OK ||
        generation != 10U || slot != 0U) {
        fprintf(stderr, "FAIL retain prior state after truncated write\n");
        return 1;
    }
    return 0;
}

static int test_rejects_unsupported_schema_and_invalid_state(void)
{
    uint8_t record[OMA_STATE_RECORD_BYTES];
    oma_persisted_state_t state;
    uint32_t generation;

    make_state(&state, 1U, 101U, 1U);
    if (oma_state_record_encode(&state, 1U, record, sizeof(record)) !=
        OMA_STATE_STORE_INVALID_STATE) {
        fprintf(stderr, "FAIL invalid state bounds\n");
        return 1;
    }

    make_state(&state, 1U, 50U, 1U);
    if (oma_state_record_encode(&state, 1U, record, sizeof(record)) != OMA_STATE_STORE_OK) {
        return 1;
    }
    record[4] = (uint8_t)(OMA_STATE_SCHEMA_VERSION + 1U);
    if (oma_state_record_decode(record, sizeof(record), &state, &generation) !=
        OMA_STATE_STORE_UNSUPPORTED) {
        fprintf(stderr, "FAIL unsupported state schema\n");
        return 1;
    }
    return 0;
}

static int test_selection_distinguishes_missing_from_corrupt(void)
{
    uint8_t record[OMA_STATE_RECORD_BYTES];
    uint8_t valid_record[OMA_STATE_RECORD_BYTES];
    oma_persisted_state_t state;
    oma_persisted_state_t selected;
    uint32_t generation;
    uint8_t slot;

    if (oma_state_store_select(
            NULL, 0U, NULL, 0U, &selected, &generation, &slot) !=
        OMA_STATE_STORE_NOT_FOUND) {
        fprintf(stderr, "FAIL both state records missing\n");
        return 1;
    }

    make_state(&state, 1U, 50U, 1U);
    if (oma_state_record_encode(&state, 1U, record, sizeof(record)) != OMA_STATE_STORE_OK) {
        return 1;
    }
    record[OMA_STATE_RECORD_BYTES - 1U] ^= 0x01U;
    if (oma_state_store_select(
            record, sizeof(record), NULL, 0U,
            &selected, &generation, &slot) != OMA_STATE_STORE_CORRUPT) {
        fprintf(stderr, "FAIL corrupt state is not first boot\n");
        return 1;
    }

    if (oma_state_record_encode(&state, 2U, record, sizeof(record)) != OMA_STATE_STORE_OK ||
        oma_state_record_encode(&state, 1U, valid_record, sizeof(valid_record)) !=
            OMA_STATE_STORE_OK) {
        return 1;
    }
    record[4] = (uint8_t)(OMA_STATE_SCHEMA_VERSION + 1U);
    if (oma_state_store_select(
            record, sizeof(record), NULL, 0U,
            &selected, &generation, &slot) != OMA_STATE_STORE_UNSUPPORTED) {
        fprintf(stderr, "FAIL unsupported state is not first boot\n");
        return 1;
    }
    if (oma_state_store_select(
            valid_record, sizeof(valid_record), record, sizeof(record),
            &selected, &generation, &slot) != OMA_STATE_STORE_OK ||
        generation != 1U || slot != 0U) {
        fprintf(stderr, "FAIL valid state does not beat unsupported peer\n");
        return 1;
    }
    return 0;
}

static int test_outgoing_result_replay_is_deduplicated_after_reboot(void)
{
    static const uint8_t oma_id[OMA_ID_BYTES] = {0x81U};
    static const uint8_t peer_id[OMA_ID_BYTES] = {0x82U};
    static const uint8_t request_id[OMA_MESSAGE_ID_BYTES] = {0x83U};
    static const uint8_t first_ack_id[OMA_MESSAGE_ID_BYTES] = {0x84U};
    static const uint8_t replay_ack_id[OMA_MESSAGE_ID_BYTES] = {0x85U};
    uint8_t record[OMA_STATE_RECORD_BYTES];
    oma_core_t core;
    oma_core_t restored;
    oma_core_effects_t effects;
    oma_frame_t result_frame = {0};
    oma_persisted_state_t persisted;
    oma_persisted_state_t decoded;
    uint32_t generation;

    if (oma_core_init(&core, oma_id) != OMA_CORE_OK ||
        oma_core_start_greet(&core, peer_id, request_id, &effects) != OMA_CORE_OK) {
        return 1;
    }
    result_frame.type = OMA_MESSAGE_INTERACTION_RESULT;
    memcpy(result_frame.source_id, peer_id, OMA_ID_BYTES);
    memcpy(result_frame.destination_id, oma_id, OMA_ID_BYTES);
    result_frame.payload_length = 25U;
    memcpy(result_frame.payload, oma_id, OMA_ID_BYTES);
    memcpy(&result_frame.payload[16], request_id, OMA_MESSAGE_ID_BYTES);
    result_frame.payload[24] = OMA_RESULT_ACCEPTED;
    if (oma_core_receive_frame(
            &core, &result_frame, 1U, first_ack_id, &effects) != OMA_CORE_OK ||
        core.mood != 55U || effects.frames[0].payload[24] != 0x01U) {
        fprintf(stderr, "FAIL outgoing result setup\n");
        return 1;
    }

    oma_state_from_core(&core, &persisted);
    if (oma_state_record_encode(&persisted, 7U, record, sizeof(record)) !=
            OMA_STATE_STORE_OK ||
        oma_state_record_decode(record, sizeof(record), &decoded, &generation) !=
            OMA_STATE_STORE_OK ||
        generation != 7U || oma_state_apply_to_core(&decoded, &restored) != OMA_CORE_OK ||
        oma_core_receive_frame(
            &restored, &result_frame, 2U, replay_ack_id, &effects) != OMA_CORE_OK ||
        restored.mood != 55U || effects.frame_count != 1U ||
        effects.frames[0].type != OMA_MESSAGE_ACK ||
        effects.frames[0].payload[24] != 0x02U) {
        fprintf(stderr, "FAIL outgoing result replay after reboot\n");
        return 1;
    }
    return 0;
}

int main(void)
{
    if (test_round_trip_and_validation() != 0 ||
        test_latest_valid_record_survives_interrupted_write() != 0 ||
        test_rejects_unsupported_schema_and_invalid_state() != 0 ||
        test_selection_distinguishes_missing_from_corrupt() != 0 ||
        test_outgoing_result_replay_is_deduplicated_after_reboot() != 0) {
        return 1;
    }
    puts("PASS oma power-safe state store");
    return 0;
}
