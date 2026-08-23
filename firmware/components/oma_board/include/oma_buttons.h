#ifndef OMA_BUTTONS_H
#define OMA_BUTTONS_H

#include <stdbool.h>

#include "esp_err.h"
#include "oma_button_filter.h"

typedef void (*oma_button_edge_callback_t)(
    oma_button_t button,
    bool pressed,
    void *context
);

esp_err_t oma_buttons_start(
    oma_button_edge_callback_t callback,
    void *context
);

#endif
