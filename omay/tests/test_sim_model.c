#include <stdio.h>
#include <stdlib.h>

#include "oma_sim.h"

int main(void)
{
    static const struct {
        const char *name;
        oma_ui_scene_t scene;
    } cases[] = {
        {"home-disconnected", OMA_UI_HOME_DISCONNECTED},
        {"home-connected", OMA_UI_HOME_CONNECTED},
        {"peer-select", OMA_UI_PEER_SELECT},
        {"outgoing-pending", OMA_UI_OUTGOING_PENDING},
        {"incoming-greet", OMA_UI_INCOMING_GREET},
        {"result-accepted", OMA_UI_RESULT_ACCEPTED},
        {"result-rejected", OMA_UI_RESULT_REJECTED},
        {"result-other", OMA_UI_RESULT_OTHER},
        {"world-mood-boost", OMA_UI_WORLD_MOOD_BOOST},
        {"protocol-error", OMA_UI_PROTOCOL_ERROR},
    };
    oma_ui_model_t model;
    size_t index;

    for(index = 0U; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        if(!oma_sim_model_for_scene(cases[index].name, &model) ||
           model.scene != cases[index].scene) {
            fprintf(stderr, "fixture failed for %s\n", cases[index].name);
            return EXIT_FAILURE;
        }
    }
    if(oma_sim_model_for_scene("not-a-scene", &model) ||
       oma_sim_model_for_scene(NULL, &model) ||
       oma_sim_model_for_scene("home-connected", NULL)) {
        fprintf(stderr, "invalid fixture request was accepted\n");
        return EXIT_FAILURE;
    }
    if(!oma_sim_model_for_scene("peer-select", &model) ||
       model.peer_count != 3U || model.selected_peer != 1U ||
       model.interaction_peer_valid) {
        fprintf(stderr, "peer fixture is not deterministic\n");
        return EXIT_FAILURE;
    }
    if(!oma_sim_model_for_scene("protocol-error", &model) ||
       model.protocol_error_code != 0x0005U) {
        fprintf(stderr, "error fixture is not exact\n");
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
