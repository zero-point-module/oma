#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "internal/oma_ui_internal.h"

int main(void)
{
    oma_ui_model_t source = {0};
    oma_ui_model_t sanitized = {0};
    int failed = 0;

    source.scene = (oma_ui_scene_t)99;
    source.local_profile = (oma_ui_profile_t)99;
    source.mood = 255U;
    source.energy = 101U;
    source.battery_valid = true;
    source.battery_percent = 200U;
    source.peer_count = 255U;
    source.selected_peer = 200U;
    source.remaining_seconds = 99U;
    source.other_result = (oma_ui_other_result_t)99;
    source.peers[0].presence = (oma_ui_presence_t)99;
    source.peers[0].profile = (oma_ui_profile_t)99;
    source.interaction_peer_valid = false;
    source.interaction_peer.oma_id[0] = 0xAA;
    source.interaction_peer.profile = OMA_UI_PROFILE_DWARF;

    if(!oma_ui_sanitize_model(&source, &sanitized)) {
        fprintf(stderr, "sanitizer rejected non-null model\n");
        return EXIT_FAILURE;
    }

    if(sanitized.scene != OMA_UI_HOME_DISCONNECTED ||
       sanitized.local_profile != OMA_UI_PROFILE_UNKNOWN) {
        fprintf(stderr, "invalid scene or profile did not fail safe\n");
        failed = 1;
    }
    if(sanitized.mood != 100U || sanitized.energy != 100U ||
       sanitized.battery_percent != 100U ||
       sanitized.remaining_seconds != OMA_UI_MAX_COUNTDOWN_SECONDS) {
        fprintf(stderr, "bounded percentages or countdown were not clamped\n");
        failed = 1;
    }
    if(sanitized.peer_count != OMA_UI_MAX_PEERS ||
       sanitized.selected_peer != OMA_UI_MAX_PEERS - 1U) {
        fprintf(stderr, "peer bounds were not clamped\n");
        failed = 1;
    }
    if(sanitized.peers[0].presence != OMA_UI_PRESENCE_OFFLINE ||
       sanitized.peers[0].profile != OMA_UI_PROFILE_UNKNOWN ||
       sanitized.other_result != OMA_UI_RESULT_FAILED) {
        fprintf(stderr, "invalid enumerations did not fail safe\n");
        failed = 1;
    }
    if(sanitized.interaction_peer_valid ||
       memcmp(sanitized.interaction_peer.oma_id,
              (uint8_t[OMA_UI_OMA_ID_BYTES]){0},
              OMA_UI_OMA_ID_BYTES) != 0 ||
       sanitized.interaction_peer.profile != OMA_UI_PROFILE_UNKNOWN) {
        fprintf(stderr, "invalid interaction peer leaked stale identity\n");
        failed = 1;
    }
    if(oma_ui_sanitize_model(NULL, &sanitized) ||
       oma_ui_sanitize_model(&source, NULL)) {
        fprintf(stderr, "null sanitizer input was accepted\n");
        failed = 1;
    }

    {
        oma_ui_model_t first_model;
        oma_ui_model_t second_model;

        memset(&first_model, 0x11, sizeof(first_model));
        memset(&second_model, 0xEE, sizeof(second_model));
        first_model.scene = OMA_UI_HOME_CONNECTED;
        second_model.scene = OMA_UI_HOME_CONNECTED;
        first_model.local_profile = OMA_UI_PROFILE_SAPO;
        second_model.local_profile = OMA_UI_PROFILE_SAPO;
        memset(first_model.local_oma_id, 0, OMA_UI_OMA_ID_BYTES);
        memset(second_model.local_oma_id, 0, OMA_UI_OMA_ID_BYTES);
        first_model.mood = second_model.mood = 50U;
        first_model.energy = second_model.energy = 50U;
        first_model.friend_count = second_model.friend_count = 2U;
        first_model.battery_valid = second_model.battery_valid = false;
        first_model.battery_percent = second_model.battery_percent = 0U;
        first_model.omaway_connected = second_model.omaway_connected = true;
        first_model.peer_count = second_model.peer_count = 0U;
        first_model.selected_peer = second_model.selected_peer = 0U;
        first_model.interaction_peer_valid =
            second_model.interaction_peer_valid = false;
        first_model.remaining_seconds = second_model.remaining_seconds = 0U;
        first_model.other_result = second_model.other_result =
            OMA_UI_RESULT_TIMEOUT;
        first_model.protocol_error_code = second_model.protocol_error_code = 0U;
        first_model.world_sequence_gap = second_model.world_sequence_gap = false;

        if(!oma_ui_models_equal(&first_model, &second_model)) {
            fprintf(stderr, "semantic equality depended on padding or unused peers\n");
            failed = 1;
        }
        second_model.mood = 51U;
        if(oma_ui_models_equal(&first_model, &second_model)) {
            fprintf(stderr, "meaningful model change was ignored\n");
            failed = 1;
        }
    }

    return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
