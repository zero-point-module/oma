#ifndef OMA_STATE_STORE_H
#define OMA_STATE_STORE_H

#include <stddef.h>
#include <stdint.h>

#include "oma_core.h"

#define OMA_STATE_SCHEMA_VERSION 1U
#define OMA_STATE_RECORD_PAYLOAD_BYTES 413U
#define OMA_STATE_RECORD_BYTES 429U

typedef enum {
    OMA_STATE_STORE_OK = 0,
    OMA_STATE_STORE_INVALID_ARGUMENT,
    OMA_STATE_STORE_INVALID_STATE,
    OMA_STATE_STORE_OUTPUT_TOO_SMALL,
    OMA_STATE_STORE_CORRUPT,
    OMA_STATE_STORE_UNSUPPORTED,
    OMA_STATE_STORE_NOT_FOUND,
} oma_state_store_status_t;

typedef struct {
    uint8_t oma_id[OMA_ID_BYTES];
    uint8_t mood;
    uint8_t energy;
    uint16_t friend_count;
    uint64_t last_world_sequence;
    uint8_t interaction_ledger_count;
    uint8_t interaction_ledger_sources[OMA_CORE_LEDGER_CAPACITY][OMA_ID_BYTES];
    uint8_t interaction_ledger_messages[OMA_CORE_LEDGER_CAPACITY][OMA_MESSAGE_ID_BYTES];
} oma_persisted_state_t;

oma_state_store_status_t oma_state_record_encode(
    const oma_persisted_state_t *state,
    uint32_t generation,
    uint8_t *record,
    size_t record_capacity
);
oma_state_store_status_t oma_state_record_decode(
    const uint8_t *record,
    size_t record_length,
    oma_persisted_state_t *state,
    uint32_t *generation
);
oma_state_store_status_t oma_state_store_select(
    const uint8_t *slot_a,
    size_t slot_a_length,
    const uint8_t *slot_b,
    size_t slot_b_length,
    oma_persisted_state_t *state,
    uint32_t *generation,
    uint8_t *selected_slot
);
void oma_state_from_core(const oma_core_t *core, oma_persisted_state_t *state);
oma_core_status_t oma_state_apply_to_core(
    const oma_persisted_state_t *state,
    oma_core_t *core
);

#endif
