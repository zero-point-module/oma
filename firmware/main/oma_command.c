#include "oma_command.h"

#include <string.h>

static uint16_t command_error_code(
    const oma_core_t *live,
    oma_core_status_t result,
    const oma_frame_t *command
)
{
    if (result == OMA_CORE_UNRELATED_FRAME &&
        (command->flags & OMA_FLAG_BROADCAST) == 0U &&
        memcmp(command->destination_id, live->oma_id, OMA_ID_BYTES) != 0) {
        return OMA_ERROR_INVALID_DESTINATION;
    }
    if (result == OMA_CORE_INVALID_STATE || result == OMA_CORE_LATE_DECISION ||
        result == OMA_CORE_UNRELATED_FRAME) {
        return OMA_ERROR_INVALID_STATE;
    }
    return OMA_ERROR_INTERNAL;
}

oma_command_status_t oma_command_apply(
    oma_core_t *live,
    const oma_frame_t *command,
    uint32_t now_ms,
    const uint8_t response_id[OMA_MESSAGE_ID_BYTES],
    oma_command_persist_fn persist,
    void *persist_context,
    oma_command_workspace_t *workspace,
    oma_core_effects_t *effects
)
{
    oma_core_status_t core_result;
    bool persisted_state_changed;

    if (live == NULL || command == NULL || response_id == NULL ||
        workspace == NULL || effects == NULL) {
        return OMA_COMMAND_INVALID_ARGUMENT;
    }

    memset(effects, 0, sizeof(*effects));
    workspace->candidate = *live;
    oma_state_from_core(live, &workspace->before);
    core_result = oma_core_receive_frame(
        &workspace->candidate,
        command,
        now_ms,
        response_id,
        &workspace->candidate_effects);
    if (core_result != OMA_CORE_OK) {
        if ((command->flags & OMA_FLAG_ACK_REQUIRED) != 0U &&
            oma_core_make_error_response(
                live,
                command,
                response_id,
                command_error_code(live, core_result, command),
                effects) == OMA_CORE_OK) {
            return OMA_COMMAND_ERROR_RESPONSE;
        }
        return OMA_COMMAND_CORE_REJECTED;
    }

    oma_state_from_core(&workspace->candidate, &workspace->after);
    persisted_state_changed = memcmp(
        &workspace->before,
        &workspace->after,
        sizeof(workspace->before)) != 0;
    if (persisted_state_changed &&
        (persist == NULL || !persist(persist_context, &workspace->after))) {
        if (oma_core_make_error_response(
                live,
                command,
                response_id,
                OMA_ERROR_INTERNAL,
                effects) != OMA_CORE_OK) {
            memset(effects, 0, sizeof(*effects));
        }
        return OMA_COMMAND_PERSIST_FAILED;
    }

    *live = workspace->candidate;
    *effects = workspace->candidate_effects;
    return OMA_COMMAND_OK;
}
