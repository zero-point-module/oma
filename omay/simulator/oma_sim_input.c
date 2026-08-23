#include "oma_sim.h"

#include <SDL.h>

static oma_sim_key_callback_t key_callback;
static void *key_context;
static bool installed;

static bool map_key(SDL_Keycode code, oma_ui_key_t *key)
{
    switch(code) {
        case SDLK_UP:
            *key = OMA_UI_KEY_UP;
            return true;
        case SDLK_DOWN:
            *key = OMA_UI_KEY_DOWN;
            return true;
        case SDLK_LEFT:
            *key = OMA_UI_KEY_LEFT;
            return true;
        case SDLK_RIGHT:
            *key = OMA_UI_KEY_RIGHT;
            return true;
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
            *key = OMA_UI_KEY_SELECT;
            return true;
        case SDLK_ESCAPE:
        case SDLK_BACKSPACE:
            *key = OMA_UI_KEY_CANCEL;
            return true;
        default:
            return false;
    }
}

static int event_watch(void *context, SDL_Event *event)
{
    oma_ui_key_t key;
    bool pressed;

    (void)context;
    if(event->type != SDL_KEYDOWN && event->type != SDL_KEYUP) {
        return 0;
    }
    if(event->type == SDL_KEYDOWN && event->key.repeat != 0) {
        return 0;
    }
    if(!map_key(event->key.keysym.sym, &key)) {
        return 0;
    }

    pressed = event->type == SDL_KEYDOWN;
    if(key_callback != NULL) {
        key_callback(key, pressed, key_context);
    }
    return 0;
}

bool oma_sim_input_init(oma_sim_key_callback_t callback, void *context)
{
    if(callback == NULL || installed) {
        return false;
    }

    key_callback = callback;
    key_context = context;
    SDL_AddEventWatch(event_watch, NULL);
    installed = true;
    return true;
}

void oma_sim_input_deinit(void)
{
    if(installed) {
        SDL_DelEventWatch(event_watch, NULL);
    }
    installed = false;
    key_callback = NULL;
    key_context = NULL;
}
