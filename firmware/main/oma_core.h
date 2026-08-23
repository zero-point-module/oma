#ifndef OMA_CORE_H
#define OMA_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "oma_protocol.h"

#define OMA_CORE_DECISION_TIMEOUT_MS 15000U
#define OMA_CORE_LEDGER_CAPACITY 16U
#define OMA_CORE_DUPLICATE_CAPACITY 32U
#define OMA_CORE_MAX_OUTPUT_FRAMES 2U
#define OMA_CORE_STATUS_BYTES 26U

typedef enum {
    OMA_CORE_IDLE = 0,
    OMA_CORE_ACTIVE,
} oma_core_state_t;

typedef enum {
    OMA_ACTIVE_NONE = 0,
    OMA_ACTIVE_INCOMING_WAIT_DECISION,
    OMA_ACTIVE_INCOMING_WAIT_RESULT,
    OMA_ACTIVE_OUTGOING_WAIT_RESULT,
} oma_active_phase_t;

typedef enum {
    OMA_CORE_OK = 0,
    OMA_CORE_INVALID_ARGUMENT,
    OMA_CORE_INVALID_STATE,
    OMA_CORE_LATE_DECISION,
    OMA_CORE_UNRELATED_FRAME,
} oma_core_status_t;

typedef struct {
    bool valid;
    uint8_t interaction_source[OMA_ID_BYTES];
    uint8_t interaction_message[OMA_MESSAGE_ID_BYTES];
    uint8_t peer_id[OMA_ID_BYTES];
    uint8_t result;
    uint8_t mood_before;
    uint8_t mood_after;
    uint8_t energy_before;
    uint8_t energy_after;
    uint16_t friend_count_before;
    uint16_t friend_count_after;
    bool applied;
    bool state_changed;
} oma_core_summary_t;

typedef struct {
    uint8_t frame_count;
    oma_frame_t frames[OMA_CORE_MAX_OUTPUT_FRAMES];
    oma_core_summary_t summary;
} oma_core_effects_t;

typedef struct {
    oma_core_state_t state;
    oma_active_phase_t phase;
    uint8_t oma_id[OMA_ID_BYTES];
    uint8_t mood;
    uint8_t energy;
    uint16_t friend_count;
    uint64_t last_world_sequence;
    uint64_t highest_world_sequence_seen;
    bool world_sequence_gap;
    uint8_t active_interaction_source[OMA_ID_BYTES];
    uint8_t active_interaction_message[OMA_MESSAGE_ID_BYTES];
    uint8_t active_peer_id[OMA_ID_BYTES];
    uint32_t decision_deadline_ms;
    bool decision_timed_out;
    uint8_t interaction_ledger_sources[OMA_CORE_LEDGER_CAPACITY][OMA_ID_BYTES];
    uint8_t interaction_ledger_messages[OMA_CORE_LEDGER_CAPACITY][OMA_MESSAGE_ID_BYTES];
    uint8_t interaction_ledger_head;
    uint8_t interaction_ledger_count;
    uint8_t duplicate_sources[OMA_CORE_DUPLICATE_CAPACITY][OMA_ID_BYTES];
    uint8_t duplicate_messages[OMA_CORE_DUPLICATE_CAPACITY][OMA_MESSAGE_ID_BYTES];
    uint8_t duplicate_head;
    uint8_t duplicate_count;
} oma_core_t;

oma_core_status_t oma_core_init(oma_core_t *core, const uint8_t oma_id[OMA_ID_BYTES]);
oma_core_status_t oma_core_make_ack_response(
    const oma_core_t *core,
    const oma_frame_t *received,
    const uint8_t message_id[OMA_MESSAGE_ID_BYTES],
    uint8_t ack_status,
    oma_core_effects_t *effects
);
oma_core_status_t oma_core_make_error_response(
    const oma_core_t *core,
    const oma_frame_t *received,
    const uint8_t message_id[OMA_MESSAGE_ID_BYTES],
    uint16_t error_code,
    oma_core_effects_t *effects
);
oma_core_status_t oma_core_start_greet(
    oma_core_t *core,
    const uint8_t peer_id[OMA_ID_BYTES],
    const uint8_t message_id[OMA_MESSAGE_ID_BYTES],
    oma_core_effects_t *effects
);
oma_core_status_t oma_core_receive_frame(
    oma_core_t *core,
    const oma_frame_t *frame,
    uint32_t now_ms,
    const uint8_t response_message_id[OMA_MESSAGE_ID_BYTES],
    oma_core_effects_t *effects
);
oma_core_status_t oma_core_decide(
    oma_core_t *core,
    bool accept,
    uint32_t now_ms,
    const uint8_t message_id[OMA_MESSAGE_ID_BYTES],
    oma_core_effects_t *effects
);
bool oma_core_cancel_active_interaction(oma_core_t *core);
oma_core_status_t oma_core_tick(oma_core_t *core, uint32_t now_ms);
oma_core_status_t oma_core_write_status(
    const oma_core_t *core,
    uint8_t firmware_major,
    uint8_t firmware_minor,
    uint8_t firmware_patch,
    uint8_t state_schema,
    uint8_t status[OMA_CORE_STATUS_BYTES]
);

#endif
