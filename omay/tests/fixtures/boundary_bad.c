#include <SDL.h>
#include "driver/gpio.h"

void forbidden_platform_setup(void)
{
    lv_init();
    lv_sdl_window_create(320, 240);
}
