#include "oma_ui_model_adapter.h"

#include <string.h>

static bool bytes_nonzero(const uint8_t *bytes, size_t length)
{
    uint8_t combined = 0U;
    size_t index;

    for (index = 0U; index < length; ++index) {
        combined |= bytes[index];
    }
    return combined != 0U;
}

static oma_ui_presence_t ui_presence(uint8_t presence)
{
    switch (presence) {
        case OMA_PRESENCE_ONLINE:
            return OMA_UI_PRESENCE_ONLINE;
        case OMA_PRESENCE_BUSY:
            return OMA_UI_PRESENCE_BUSY;
        default:
            return OMA_UI_PRESENCE_OFFLINE;
    }
}

static void copy_interaction_peer(
    const oma_core_t *core,
    const oma_peer_directory_t *directory,
    oma_ui_model_t *model
)
{
    uint8_t index;

    if (!bytes_nonzero(core->active_peer_id, OMA_ID_BYTES)) {
        return;
    }
    model->interaction_peer_valid = true;
    memcpy(
        model->interaction_peer.oma_id,
        core->active_peer_id,
        OMA_ID_BYTES);
    model->interaction_peer.profile = OMA_UI_PROFILE_UNKNOWN;
    model->interaction_peer.presence = OMA_UI_PRESENCE_OFFLINE;
    for (index = 0U; index < directory->count; ++index) {
        if (memcmp(
                directory->peers[index].oma_id,
                core->active_peer_id,
                OMA_ID_BYTES) == 0) {
            model->interaction_peer.presence =
                ui_presence(directory->peers[index].presence);
            break;
        }
    }
}

bool oma_ui_model_build(
    const oma_core_t *core,
    const oma_peer_directory_t *directory,
    bool omaway_connected,
    const oma_ui_view_state_t *view,
    uint32_t now_ms,
    oma_ui_model_t *model
)
{
    uint8_t index;

    if (core == NULL || directory == NULL || view == NULL || model == NULL ||
        directory->count > OMA_MAX_PEERS) {
        return false;
    }

    memset(model, 0, sizeof(*model));
    model->local_profile = OMA_UI_PROFILE_CARPINCHO;
    memcpy(model->local_oma_id, core->oma_id, OMA_ID_BYTES);
    model->mood = core->mood;
    model->energy = core->energy;
    model->friend_count = core->friend_count;
    model->omaway_connected = omaway_connected;
    model->world_sequence_gap = core->world_sequence_gap;
    model->peer_count = directory->count;
    model->selected_peer = directory->selected;
    for (index = 0U; index < directory->count; ++index) {
        memcpy(
            model->peers[index].oma_id,
            directory->peers[index].oma_id,
            OMA_ID_BYTES);
        model->peers[index].presence =
            ui_presence(directory->peers[index].presence);
        model->peers[index].profile = OMA_UI_PROFILE_UNKNOWN;
    }

    if (core->state == OMA_CORE_ACTIVE) {
        copy_interaction_peer(core, directory, model);
        if (core->phase == OMA_ACTIVE_INCOMING_WAIT_DECISION) {
            uint32_t remaining_ms =
                (int32_t)(core->decision_deadline_ms - now_ms) > 0 ?
                    core->decision_deadline_ms - now_ms : 0U;
            uint32_t remaining_seconds = (remaining_ms + 999U) / 1000U;

            model->scene = OMA_UI_INCOMING_GREET;
            model->remaining_seconds = remaining_seconds > OMA_UI_MAX_COUNTDOWN_SECONDS ?
                OMA_UI_MAX_COUNTDOWN_SECONDS : (uint8_t)remaining_seconds;
        } else {
            model->scene = OMA_UI_OUTGOING_PENDING;
        }
    } else if (view->result_pending) {
        model->scene =
            view->result_scene == OMA_UI_RESULT_ACCEPTED ||
            view->result_scene == OMA_UI_RESULT_REJECTED ||
            view->result_scene == OMA_UI_RESULT_OTHER ?
                view->result_scene : OMA_UI_RESULT_OTHER;
        model->other_result = view->other_result;
        model->interaction_peer_valid = view->result_peer_valid;
        if (view->result_peer_valid) {
            model->interaction_peer = view->result_peer;
        }
    } else if (omaway_connected && view->peer_select_open && directory->count > 0U) {
        model->scene = OMA_UI_PEER_SELECT;
    } else {
        model->scene = omaway_connected ?
            OMA_UI_HOME_CONNECTED : OMA_UI_HOME_DISCONNECTED;
    }
    return true;
}
