#ifndef OMA_DISPLAY_H
#define OMA_DISPLAY_H

#include "esp_err.h"
#include "lvgl.h"

esp_err_t oma_display_init(lv_display_t **display);
void oma_display_deinit(void);

#endif
