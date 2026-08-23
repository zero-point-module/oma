#ifndef OMA_UI_MODEL_ADAPTER_H
#define OMA_UI_MODEL_ADAPTER_H

#include <stdbool.h>
#include <stdint.h>

#include "oma_core.h"
#include "oma_peer_directory.h"
#include "oma_ui_types.h"

typedef struct {
    bool peer_select_open;
    bool result_pending;
    oma_ui_scene_t result_scene;
    oma_ui_other_result_t other_result;
    bool result_peer_valid;
    oma_ui_peer_t result_peer;
} oma_ui_view_state_t;

bool oma_ui_model_build(
    const oma_core_t *core,
    const oma_peer_directory_t *directory,
    bool omaway_connected,
    const oma_ui_view_state_t *view,
    uint32_t now_ms,
    oma_ui_model_t *model
);

#endif
