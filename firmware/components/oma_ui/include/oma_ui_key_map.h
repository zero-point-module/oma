#ifndef OMA_UI_KEY_MAP_H
#define OMA_UI_KEY_MAP_H

#include <stdbool.h>

#include "oma_button_filter.h"
#include "oma_ui_types.h"

bool oma_ui_key_from_button(oma_button_t button, oma_ui_key_t *key);

#endif
