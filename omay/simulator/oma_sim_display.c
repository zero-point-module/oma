#include "oma_sim.h"

#include "lvgl.h"

lv_display_t *oma_sim_display_init(void)
{
    lv_display_t *display = lv_sdl_window_create(320, 240);
    if(display == NULL) {
        return NULL;
    }

    lv_sdl_window_set_title(display, "Omay");
    lv_sdl_window_set_resizeable(display, false);
    return display;
}

void oma_sim_display_deinit(lv_display_t *display)
{
    if(display != NULL) {
        lv_display_delete(display);
    }
    lv_sdl_quit();
}
