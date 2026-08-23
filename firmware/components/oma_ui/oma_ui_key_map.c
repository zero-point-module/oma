#include "oma_ui_key_map.h"

#include <stddef.h>

bool oma_ui_key_from_button(oma_button_t button, oma_ui_key_t *key)
{
    if (key == NULL) {
        return false;
    }
    switch (button) {
        case OMA_BUTTON_UP:
            *key = OMA_UI_KEY_UP;
            return true;
        case OMA_BUTTON_LEFT:
            *key = OMA_UI_KEY_LEFT;
            return true;
        case OMA_BUTTON_RIGHT:
            *key = OMA_UI_KEY_RIGHT;
            return true;
        case OMA_BUTTON_DOWN:
            *key = OMA_UI_KEY_DOWN;
            return true;
        case OMA_BUTTON_SELECT:
            *key = OMA_UI_KEY_SELECT;
            return true;
        case OMA_BUTTON_CANCEL:
            *key = OMA_UI_KEY_CANCEL;
            return true;
        default:
            return false;
    }
}
