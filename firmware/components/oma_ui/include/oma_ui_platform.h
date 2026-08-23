#ifndef OMA_UI_PLATFORM_H
#define OMA_UI_PLATFORM_H

#include <stdbool.h>

#include "esp_err.h"
#include "oma_ui.h"

esp_err_t oma_ui_platform_start(const oma_ui_model_t *initial_model);
bool oma_ui_platform_render(const oma_ui_model_t *model);
bool oma_ui_platform_pop_intent(oma_ui_intent_t *intent);

#endif
