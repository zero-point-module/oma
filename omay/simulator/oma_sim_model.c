#include "oma_sim.h"

#include <string.h>

static void set_id(uint8_t id[OMA_UI_OMA_ID_BYTES], uint8_t seed)
{
    uint8_t index;
    for(index = 0U; index < OMA_UI_OMA_ID_BYTES; ++index) {
        id[index] = (uint8_t)(seed + index);
    }
}

static void set_common_model(oma_ui_model_t *model)
{
    *model = (oma_ui_model_t){0};
    model->local_profile = OMA_UI_PROFILE_CARPINCHO;
    set_id(model->local_oma_id, 0xA0U);
    model->mood = 72U;
    model->energy = 61U;
    model->friend_count = 12U;
    model->battery_valid = true;
    model->battery_percent = 88U;
    model->peer_count = 3U;
    model->selected_peer = 1U;

    set_id(model->peers[0].oma_id, 0x10U);
    model->peers[0].presence = OMA_UI_PRESENCE_ONLINE;
    model->peers[0].profile = OMA_UI_PROFILE_SAPO;

    set_id(model->peers[1].oma_id, 0x30U);
    model->peers[1].presence = OMA_UI_PRESENCE_BUSY;
    model->peers[1].profile = OMA_UI_PROFILE_DWARF;

    set_id(model->peers[2].oma_id, 0x50U);
    model->peers[2].presence = OMA_UI_PRESENCE_OFFLINE;
    model->peers[2].profile = OMA_UI_PROFILE_UNKNOWN;
}

bool oma_sim_model_for_scene(const char *scene_name, oma_ui_model_t *model)
{
    if(scene_name == NULL || model == NULL) {
        return false;
    }

    set_common_model(model);
    if(strcmp(scene_name, "home-disconnected") == 0) {
        model->scene = OMA_UI_HOME_DISCONNECTED;
        model->omaway_connected = false;
        model->peer_count = 0U;
        model->selected_peer = 0U;
    }
    else if(strcmp(scene_name, "home-connected") == 0) {
        model->scene = OMA_UI_HOME_CONNECTED;
        model->omaway_connected = true;
    }
    else if(strcmp(scene_name, "peer-select") == 0) {
        model->scene = OMA_UI_PEER_SELECT;
        model->omaway_connected = true;
    }
    else if(strcmp(scene_name, "outgoing-pending") == 0) {
        model->scene = OMA_UI_OUTGOING_PENDING;
        model->omaway_connected = true;
        model->interaction_peer_valid = true;
        model->interaction_peer = model->peers[1];
        model->remaining_seconds = 9U;
    }
    else if(strcmp(scene_name, "incoming-greet") == 0) {
        model->scene = OMA_UI_INCOMING_GREET;
        model->omaway_connected = true;
        model->interaction_peer_valid = true;
        model->interaction_peer = model->peers[0];
        model->remaining_seconds = 9U;
    }
    else if(strcmp(scene_name, "result-accepted") == 0) {
        model->scene = OMA_UI_RESULT_ACCEPTED;
        model->interaction_peer_valid = true;
        model->interaction_peer = model->peers[0];
    }
    else if(strcmp(scene_name, "result-rejected") == 0) {
        model->scene = OMA_UI_RESULT_REJECTED;
        model->interaction_peer_valid = true;
        model->interaction_peer = model->peers[1];
    }
    else if(strcmp(scene_name, "result-other") == 0) {
        model->scene = OMA_UI_RESULT_OTHER;
        model->interaction_peer_valid = true;
        model->interaction_peer = model->peers[2];
        model->other_result = OMA_UI_RESULT_UNAVAILABLE;
    }
    else if(strcmp(scene_name, "world-mood-boost") == 0) {
        model->scene = OMA_UI_WORLD_MOOD_BOOST;
    }
    else if(strcmp(scene_name, "protocol-error") == 0) {
        model->scene = OMA_UI_PROTOCOL_ERROR;
        model->protocol_error_code = 0x0005U;
        model->world_sequence_gap = false;
    }
    else {
        return false;
    }
    return true;
}
