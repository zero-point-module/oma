#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "oma_ui_model_adapter.h"

#define CHECK(condition, name) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "FAIL %s line=%d\n", name, __LINE__); \
            return 1; \
        } \
    } while (0)

static void initialize(
    oma_core_t *core,
    oma_peer_directory_t *directory,
    uint8_t oma_seed
)
{
    uint8_t oma_id[OMA_ID_BYTES] = {0};
    oma_id[0] = oma_seed;
    (void)oma_core_init(core, oma_id);
    oma_peer_directory_init(directory);
}

static int test_home_tracks_ble_connection_and_directory(void)
{
    oma_core_t core;
    oma_peer_directory_t directory;
    oma_ui_view_state_t view = {0};
    oma_ui_model_t model;

    initialize(&core, &directory, 0x11U);
    directory.count = 1U;
    directory.peers[0].oma_id[0] = 0x22U;
    directory.peers[0].presence = OMA_PRESENCE_ONLINE;
    CHECK(oma_ui_model_build(&core, &directory, false, &view, 0U, &model),
          "build disconnected home");
    CHECK(model.scene == OMA_UI_HOME_DISCONNECTED && !model.omaway_connected,
          "disconnected scene");
    CHECK(model.peer_count == 1U && model.peers[0].presence == OMA_UI_PRESENCE_ONLINE &&
          model.peers[0].profile == OMA_UI_PROFILE_UNKNOWN,
          "peer directory copied");

    CHECK(oma_ui_model_build(&core, &directory, true, &view, 0U, &model),
          "build connected home");
    CHECK(model.scene == OMA_UI_HOME_CONNECTED && model.omaway_connected,
          "connected scene");
    CHECK(memcmp(model.local_oma_id, core.oma_id, OMA_ID_BYTES) == 0 &&
          model.mood == core.mood && model.energy == core.energy &&
          model.friend_count == core.friend_count,
          "local authoritative state copied");
    return 0;
}

static int test_peer_select_requires_connection_and_peers(void)
{
    oma_core_t core;
    oma_peer_directory_t directory;
    oma_ui_view_state_t view = {.peer_select_open = true};
    oma_ui_model_t model;

    initialize(&core, &directory, 0x31U);
    CHECK(oma_ui_model_build(&core, &directory, true, &view, 0U, &model),
          "build empty requested peer select");
    CHECK(model.scene == OMA_UI_HOME_CONNECTED, "empty directory stays home");
    directory.count = 2U;
    directory.selected = 1U;
    directory.peers[0].oma_id[0] = 0x41U;
    directory.peers[0].presence = OMA_PRESENCE_ONLINE;
    directory.peers[1].oma_id[0] = 0x42U;
    directory.peers[1].presence = OMA_PRESENCE_BUSY;
    CHECK(oma_ui_model_build(&core, &directory, true, &view, 0U, &model),
          "build peer select");
    CHECK(model.scene == OMA_UI_PEER_SELECT && model.peer_count == 2U &&
          model.selected_peer == 1U,
          "peer selector state");
    return 0;
}

static int test_incoming_interaction_overrides_navigation(void)
{
    oma_core_t core;
    oma_peer_directory_t directory;
    oma_ui_view_state_t view = {.peer_select_open = true};
    oma_ui_model_t model;

    initialize(&core, &directory, 0x51U);
    core.state = OMA_CORE_ACTIVE;
    core.phase = OMA_ACTIVE_INCOMING_WAIT_DECISION;
    core.active_peer_id[0] = 0x61U;
    core.decision_deadline_ms = 15000U;
    directory.count = 1U;
    memcpy(directory.peers[0].oma_id, core.active_peer_id, OMA_ID_BYTES);
    directory.peers[0].presence = OMA_PRESENCE_ONLINE;

    CHECK(oma_ui_model_build(&core, &directory, true, &view, 1200U, &model),
          "build incoming interaction");
    CHECK(model.scene == OMA_UI_INCOMING_GREET && model.interaction_peer_valid &&
          memcmp(model.interaction_peer.oma_id, core.active_peer_id, OMA_ID_BYTES) == 0 &&
          model.interaction_peer.presence == OMA_UI_PRESENCE_ONLINE &&
          model.remaining_seconds == 14U,
          "incoming interaction model");
    return 0;
}

static int test_outgoing_interaction_uses_pending_scene(void)
{
    oma_core_t core;
    oma_peer_directory_t directory;
    oma_ui_view_state_t view = {0};
    oma_ui_model_t model;

    initialize(&core, &directory, 0x71U);
    core.state = OMA_CORE_ACTIVE;
    core.phase = OMA_ACTIVE_OUTGOING_WAIT_RESULT;
    core.active_peer_id[0] = 0x72U;
    CHECK(oma_ui_model_build(&core, &directory, true, &view, 0U, &model),
          "build outgoing interaction");
    CHECK(model.scene == OMA_UI_OUTGOING_PENDING && model.interaction_peer_valid,
          "outgoing pending model");
    return 0;
}

static int test_result_view_survives_idle_and_disconnect(void)
{
    oma_core_t core;
    oma_peer_directory_t directory;
    oma_ui_view_state_t view = {
        .result_pending = true,
        .result_scene = OMA_UI_RESULT_OTHER,
        .other_result = OMA_UI_RESULT_UNAVAILABLE,
        .result_peer_valid = true,
        .result_peer = {
            .oma_id = {0x91U},
            .presence = OMA_UI_PRESENCE_OFFLINE,
            .profile = OMA_UI_PROFILE_UNKNOWN,
        },
    };
    oma_ui_model_t model;

    initialize(&core, &directory, 0x81U);
    CHECK(oma_ui_model_build(&core, &directory, false, &view, 0U, &model),
          "build unavailable result after disconnect");
    CHECK(model.scene == OMA_UI_RESULT_OTHER &&
          model.other_result == OMA_UI_RESULT_UNAVAILABLE &&
          model.interaction_peer_valid &&
          model.interaction_peer.oma_id[0] == 0x91U &&
          !model.omaway_connected,
          "result overrides disconnected home");
    return 0;
}

int main(void)
{
    if (test_home_tracks_ble_connection_and_directory() != 0 ||
        test_peer_select_requires_connection_and_peers() != 0 ||
        test_incoming_interaction_overrides_navigation() != 0 ||
        test_outgoing_interaction_uses_pending_scene() != 0 ||
        test_result_view_survives_idle_and_disconnect() != 0) {
        return 1;
    }
    puts("PASS oma UI model adapter");
    return 0;
}
