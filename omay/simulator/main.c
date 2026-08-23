#include <SDL.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lvgl.h"
#include "oma_sim.h"
#include "oma_ui.h"

static void log_intent(oma_ui_intent_t intent, void *context)
{
    (void)context;
    printf("{\"event\":\"intent\",\"value\":%d}\n", (int)intent);
    fflush(stdout);
}

static void forward_key(oma_ui_key_t key, bool pressed, void *context)
{
    (void)context;
    oma_ui_handle_key(key, pressed);
}

static unsigned parse_frames(int argc, char **argv)
{
    int index;
    for(index = 1; index + 1 < argc; ++index) {
        if(strcmp(argv[index], "--frames") == 0) {
            char *end = NULL;
            unsigned long value = strtoul(argv[index + 1], &end, 10);
            if(end != argv[index + 1] && *end == '\0' && value > 0UL) {
                return (unsigned)value;
            }
        }
    }
    return 0U;
}

static const char *parse_scene(int argc, char **argv)
{
    int index;
    for(index = 1; index + 1 < argc; ++index) {
        if(strcmp(argv[index], "--scene") == 0) {
            return argv[index + 1];
        }
    }
    return "home-disconnected";
}

static const char *parse_screenshot(int argc, char **argv)
{
    int index;
    for(index = 1; index + 1 < argc; ++index) {
        if(strcmp(argv[index], "--screenshot") == 0) {
            return argv[index + 1];
        }
    }
    return NULL;
}

static const char *parse_metrics(int argc, char **argv)
{
    int index;
    for(index = 1; index + 1 < argc; ++index) {
        if(strcmp(argv[index], "--metrics") == 0) {
            return argv[index + 1];
        }
    }
    return NULL;
}

static bool parse_hold_key(int argc, char **argv, oma_ui_key_t *key)
{
    int index;
    if(key == NULL) {
        return false;
    }
    for(index = 1; index + 1 < argc; ++index) {
        const char *name;
        if(strcmp(argv[index], "--hold-key") != 0) {
            continue;
        }
        name = argv[index + 1];
        if(strcmp(name, "up") == 0) *key = OMA_UI_KEY_UP;
        else if(strcmp(name, "down") == 0) *key = OMA_UI_KEY_DOWN;
        else if(strcmp(name, "left") == 0) *key = OMA_UI_KEY_LEFT;
        else if(strcmp(name, "right") == 0) *key = OMA_UI_KEY_RIGHT;
        else if(strcmp(name, "select") == 0) *key = OMA_UI_KEY_SELECT;
        else if(strcmp(name, "cancel") == 0) *key = OMA_UI_KEY_CANCEL;
        else return false;
        return true;
    }
    return false;
}

static bool has_flag(int argc, char **argv, const char *flag)
{
    int index;
    for(index = 1; index < argc; ++index) {
        if(strcmp(argv[index], flag) == 0) {
            return true;
        }
    }
    return false;
}

static bool exercise_model(oma_ui_model_t *model)
{
    switch(model->scene) {
        case OMA_UI_HOME_DISCONNECTED:
        case OMA_UI_HOME_CONNECTED:
            model->mood = (uint8_t)((model->mood + 7U) % 101U);
            return true;
        case OMA_UI_PEER_SELECT:
            if(model->peer_count > 0U) {
                model->selected_peer =
                    (uint8_t)((model->selected_peer + 1U) % model->peer_count);
                return true;
            }
            return false;
        case OMA_UI_OUTGOING_PENDING:
        case OMA_UI_INCOMING_GREET:
            model->remaining_seconds =
                model->remaining_seconds == 0U ? OMA_UI_MAX_COUNTDOWN_SECONDS :
                                                 model->remaining_seconds - 1U;
            return true;
        case OMA_UI_RESULT_ACCEPTED:
        case OMA_UI_RESULT_REJECTED:
        case OMA_UI_RESULT_OTHER:
        case OMA_UI_WORLD_MOOD_BOOST:
        case OMA_UI_PROTOCOL_ERROR:
        default:
            return false;
    }
}

int main(int argc, char **argv)
{
    lv_display_t *display;
    oma_ui_model_t model = {0};
    oma_ui_key_t held_key = OMA_UI_KEY_UP;
    const unsigned frame_limit = parse_frames(argc, argv);
    const char *screenshot_path = parse_screenshot(argc, argv);
    const char *metrics_path = parse_metrics(argc, argv);
    const bool metrics_enabled = metrics_path != NULL;
    const bool key_held = parse_hold_key(argc, argv, &held_key);
    const bool exercise = has_flag(argc, argv, "--exercise");
    unsigned frames = 0U;
    bool running = true;
    int exit_status = EXIT_SUCCESS;

    lv_init();
    display = oma_sim_display_init();
    if(display == NULL) {
        fprintf(stderr, "failed to create SDL display\n");
        lv_deinit();
        return EXIT_FAILURE;
    }
    lv_tick_set_cb(SDL_GetTicks);

    if(metrics_enabled && !oma_sim_metrics_begin(display)) {
        fprintf(stderr, "failed to initialize simulator metrics\n");
        oma_sim_display_deinit(display);
        lv_deinit();
        return EXIT_FAILURE;
    }

    if(!oma_sim_input_init(forward_key, NULL)) {
        fprintf(stderr, "failed to initialize simulator input\n");
        oma_sim_display_deinit(display);
        lv_deinit();
        return EXIT_FAILURE;
    }
    if(!oma_ui_init(log_intent, NULL)) {
        fprintf(stderr, "failed to initialize Omay UI\n");
        oma_sim_input_deinit();
        oma_sim_display_deinit(display);
        lv_deinit();
        return EXIT_FAILURE;
    }

    if(!oma_sim_model_for_scene(parse_scene(argc, argv), &model)) {
        fprintf(stderr, "unknown simulator scene\n");
        oma_ui_deinit();
        oma_sim_input_deinit();
        oma_sim_display_deinit(display);
        lv_deinit();
        return EXIT_FAILURE;
    }
    oma_ui_render(&model);
    if(key_held) {
        oma_ui_handle_key(held_key, true);
    }

    while(running) {
        SDL_Event event;
        while(SDL_PeepEvents(&event, 1, SDL_PEEKEVENT,
                             SDL_QUIT, SDL_QUIT) == 1) {
            running = false;
            SDL_PushEvent(&event);
            break;
        }
        {
            uint64_t response_before = 0U;

            if(metrics_enabled) {
                oma_sim_metrics_set_frame(frames);
            }
            if(exercise && frames >= 5U) {
                if(frames % 20U == 0U) {
                    response_before = SDL_GetPerformanceCounter();
                    if(exercise_model(&model)) {
                        oma_ui_render(&model);
                    }
                    else {
                        response_before = 0U;
                    }
                }
                if(model.scene == OMA_UI_INCOMING_GREET &&
                   frames % 40U == 10U) {
                    response_before = SDL_GetPerformanceCounter();
                    oma_ui_handle_key(OMA_UI_KEY_SELECT, true);
                }
                else if(model.scene == OMA_UI_INCOMING_GREET &&
                        frames % 40U == 11U) {
                    response_before = SDL_GetPerformanceCounter();
                    oma_ui_handle_key(OMA_UI_KEY_SELECT, false);
                }
            }

            if(metrics_enabled) {
                const uint64_t before = SDL_GetPerformanceCounter();
                const uint64_t frequency = SDL_GetPerformanceFrequency();
                uint64_t after;
                uint64_t duration_us;

                lv_timer_handler();
                after = SDL_GetPerformanceCounter();
                duration_us = (after - before) * 1000000ULL / frequency;
                oma_sim_metrics_record_handler(
                    duration_us > UINT32_MAX ? UINT32_MAX :
                                               (uint32_t)duration_us);
                if(response_before != 0U) {
                    duration_us =
                        (after - response_before) * 1000000ULL / frequency;
                    oma_sim_metrics_record_input_response(
                        duration_us > UINT32_MAX ? UINT32_MAX :
                                                   (uint32_t)duration_us);
                }
                oma_sim_metrics_snapshot_objects(lv_screen_active());
                if(frames == 4U) {
                    oma_sim_metrics_mark_warm();
                }
            }
            else {
                lv_timer_handler();
            }
        }
        SDL_Delay(5U);
        ++frames;
        if(frame_limit > 0U && frames >= frame_limit) {
            running = false;
        }
    }

    if(screenshot_path != NULL &&
       !oma_sim_capture_png(display, screenshot_path)) {
        fprintf(stderr, "failed to capture simulator screenshot\n");
        exit_status = EXIT_FAILURE;
    }

    if(metrics_enabled) {
        oma_sim_metrics_snapshot_objects(lv_screen_active());
        oma_sim_metrics_mark_scene_exit();
    }

    oma_ui_deinit();
    if(metrics_enabled) {
        oma_sim_metrics_finish();
        if(!oma_sim_metrics_write(metrics_path)) {
            fprintf(stderr, "failed to write simulator metrics\n");
            exit_status = EXIT_FAILURE;
        }
    }
    oma_sim_input_deinit();
    oma_sim_display_deinit(display);
    lv_deinit();
    return exit_status;
}
