#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#include "oma_ui.h"

#define ARRAY_COUNT(value) (sizeof(value) / sizeof((value)[0]))

static const oma_ui_scene_t all_scenes[] = {
    OMA_UI_HOME_DISCONNECTED,
    OMA_UI_HOME_CONNECTED,
    OMA_UI_PEER_SELECT,
    OMA_UI_OUTGOING_PENDING,
    OMA_UI_INCOMING_GREET,
    OMA_UI_RESULT_ACCEPTED,
    OMA_UI_RESULT_REJECTED,
    OMA_UI_RESULT_OTHER,
    OMA_UI_WORLD_MOOD_BOOST,
    OMA_UI_PROTOCOL_ERROR,
};

static const oma_ui_key_t all_keys[] = {
    OMA_UI_KEY_UP,
    OMA_UI_KEY_DOWN,
    OMA_UI_KEY_LEFT,
    OMA_UI_KEY_RIGHT,
    OMA_UI_KEY_SELECT,
    OMA_UI_KEY_CANCEL,
};

static const oma_ui_intent_t all_intents[] = {
    OMA_UI_INTENT_OPEN_PEER_SELECT,
    OMA_UI_INTENT_PREVIOUS_PEER,
    OMA_UI_INTENT_NEXT_PEER,
    OMA_UI_INTENT_SEND_GREET,
    OMA_UI_INTENT_ACCEPT_GREET,
    OMA_UI_INTENT_REJECT_GREET,
    OMA_UI_INTENT_DISMISS,
};

static const oma_ui_profile_t all_profiles[] = {
    OMA_UI_PROFILE_UNKNOWN,
    OMA_UI_PROFILE_BUNNY,
    OMA_UI_PROFILE_CARPINCHO,
    OMA_UI_PROFILE_DWARF,
    OMA_UI_PROFILE_SAPO,
};

_Static_assert(ARRAY_COUNT(all_scenes) == 10,
               "the production contract requires ten scenes");
_Static_assert(ARRAY_COUNT(all_keys) == 6,
               "the production contract requires six physical keys");
_Static_assert(ARRAY_COUNT(all_intents) == 7,
               "the production contract requires seven intents");
_Static_assert(ARRAY_COUNT(all_profiles) == 5,
               "the local presentation contract requires five profiles");
_Static_assert(OMA_UI_MAX_PEERS == 8,
               "the wire contract permits at most eight peers");
_Static_assert(sizeof(((oma_ui_peer_t *)0)->oma_id) == 16,
               "an Oma ID is exactly sixteen bytes");
_Static_assert(ARRAY_COUNT(((oma_ui_model_t *)0)->peers) == OMA_UI_MAX_PEERS,
               "the peer list is fixed and bounded");

int main(void)
{
    oma_ui_model_t model = {0};
    const bool enumerations_are_reachable =
        all_scenes[0] == OMA_UI_HOME_DISCONNECTED &&
        all_scenes[ARRAY_COUNT(all_scenes) - 1U] == OMA_UI_PROTOCOL_ERROR &&
        all_keys[0] == OMA_UI_KEY_UP &&
        all_keys[ARRAY_COUNT(all_keys) - 1U] == OMA_UI_KEY_CANCEL &&
        all_intents[0] == OMA_UI_INTENT_OPEN_PEER_SELECT &&
        all_intents[ARRAY_COUNT(all_intents) - 1U] == OMA_UI_INTENT_DISMISS &&
        all_profiles[0] == OMA_UI_PROFILE_UNKNOWN &&
        all_profiles[ARRAY_COUNT(all_profiles) - 1U] == OMA_UI_PROFILE_SAPO;

    model.peer_count = 1;
    model.selected_peer = 0;
    model.peers[0].oma_id[0] = 0xB2;

    model.interaction_peer_valid = true;
    model.interaction_peer.oma_id[0] = 0xA1;

    return enumerations_are_reachable &&
                   model.interaction_peer.oma_id[0] == 0xA1 &&
                   model.peers[0].oma_id[0] == 0xB2
               ? EXIT_SUCCESS
               : EXIT_FAILURE;
}
