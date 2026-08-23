#ifndef OMA_COMMAND_H
#define OMA_COMMAND_H

#include <stdbool.h>
#include <stdint.h>

#include "oma_state_store.h"

typedef enum {
    OMA_COMMAND_OK = 0,
    OMA_COMMAND_ERROR_RESPONSE,
    OMA_COMMAND_PERSIST_FAILED,
    OMA_COMMAND_CORE_REJECTED,
    OMA_COMMAND_INVALID_ARGUMENT,
} oma_command_status_t;

typedef bool (*oma_command_persist_fn)(
    void *context,
    const oma_persisted_state_t *state
);

typedef struct {
    oma_core_t candidate;
    oma_persisted_state_t before;
    oma_persisted_state_t after;
    oma_core_effects_t candidate_effects;
} oma_command_workspace_t;

oma_command_status_t oma_command_apply(
    oma_core_t *live,
    const oma_frame_t *command,
    uint32_t now_ms,
    const uint8_t response_id[OMA_MESSAGE_ID_BYTES],
    oma_command_persist_fn persist,
    void *persist_context,
    oma_command_workspace_t *workspace,
    oma_core_effects_t *effects
);

#endif
