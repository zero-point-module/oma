#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "internal/oma_ui_internal.h"

static uint8_t draw_buffer[320U * 20U * 4U];

static void flush_cb(lv_display_t *display,
                     const lv_area_t *area,
                     uint8_t *pixels)
{
    (void)area;
    (void)pixels;
    lv_display_flush_ready(display);
}

static void ignore_intent(oma_ui_intent_t intent, void *context)
{
    (void)intent;
    (void)context;
}

static size_t used_memory(void)
{
    lv_mem_monitor_t monitor;
    lv_mem_monitor(&monitor);
    return monitor.total_size - monitor.free_size;
}

static uint32_t object_count(lv_obj_t *object)
{
    uint32_t count = 1U;
    uint32_t index;
    for(index = 0U; index < lv_obj_get_child_count(object); ++index) {
        count += object_count(lv_obj_get_child(object, (int32_t)index));
    }
    return count;
}

static bool tree_has_text(lv_obj_t *object, const char *needle)
{
    uint32_t index;
    if(lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) {
        return false;
    }
    if(lv_obj_check_type(object, &lv_label_class) &&
       strstr(lv_label_get_text(object), needle) != NULL) {
        return true;
    }
    for(index = 0U; index < lv_obj_get_child_count(object); ++index) {
        if(tree_has_text(lv_obj_get_child(object, (int32_t)index), needle)) {
            return true;
        }
    }
    return false;
}

static oma_ui_model_t model_fixture(void)
{
    oma_ui_model_t model = {0};
    uint8_t index;

    model.local_profile = OMA_UI_PROFILE_CARPINCHO;
    model.omaway_connected = true;
    model.mood = 50U;
    model.energy = 50U;
    model.battery_valid = true;
    model.battery_percent = 80U;
    model.peer_count = 2U;
    model.selected_peer = 0U;
    model.interaction_peer_valid = true;
    model.remaining_seconds = 15U;
    model.other_result = OMA_UI_RESULT_TIMEOUT;
    model.protocol_error_code = 0x0005U;
    for(index = 0U; index < OMA_UI_OMA_ID_BYTES; ++index) {
        model.local_oma_id[index] = (uint8_t)(0xA0U + index);
        model.peers[0].oma_id[index] = (uint8_t)(0x10U + index);
        model.peers[1].oma_id[index] = (uint8_t)(0x30U + index);
    }
    model.peers[0].profile = OMA_UI_PROFILE_SAPO;
    model.peers[0].presence = OMA_UI_PRESENCE_ONLINE;
    model.peers[1].profile = OMA_UI_PROFILE_BUNNY;
    model.peers[1].presence = OMA_UI_PRESENCE_BUSY;
    model.interaction_peer = model.peers[0];
    return model;
}

int main(void)
{
    lv_display_t *display;
    oma_ui_model_t model;
    size_t scene_heap[10] = {0};
    bool scene_seen[10] = {false};
    size_t baseline;
    uint32_t iteration;

    lv_init();
    display = lv_display_create(OMA_UI_WIDTH, OMA_UI_HEIGHT);
    if(display == NULL) {
        return EXIT_FAILURE;
    }
    lv_display_set_flush_cb(display, flush_cb);
    lv_display_set_buffers(display,
                           draw_buffer,
                           NULL,
                           sizeof(draw_buffer),
                           LV_DISPLAY_RENDER_MODE_PARTIAL);
    baseline = used_memory();

    if(!oma_ui_init(ignore_intent, NULL) || oma_ui_init(ignore_intent, NULL)) {
        fprintf(stderr, "init idempotence contract failed\n");
        return EXIT_FAILURE;
    }
    model = model_fixture();
    for(iteration = 0U; iteration < 10000U; ++iteration) {
        const uint8_t scene = (uint8_t)(iteration % 10U);
        const size_t used_before = used_memory();
        size_t used_after;
        lv_obj_t *root;

        model.scene = (oma_ui_scene_t)scene;
        model.remaining_seconds = (uint8_t)(iteration % 16U);
        model.selected_peer = (uint8_t)(iteration % model.peer_count);
        model.other_result = (oma_ui_other_result_t)(iteration % 3U);
        model.protocol_error_code = (uint16_t)(1U + iteration % 16U);
        oma_ui_render(&model);
        root = lv_screen_active();
        used_after = used_memory();
        if(root == NULL || object_count(root) > 160U) {
            fprintf(stderr, "object ceiling failed at iteration %u\n",
                    (unsigned)iteration);
            return EXIT_FAILURE;
        }
        if(!scene_seen[scene]) {
            scene_seen[scene] = true;
            scene_heap[scene] = used_after;
        }
        else if(used_after > scene_heap[scene] + 1024U) {
            fprintf(stderr,
                    "heap drift in scene %u: baseline %zu, before %zu, after %zu\n",
                    (unsigned)scene, scene_heap[scene], used_before, used_after);
            return EXIT_FAILURE;
        }
    }

    model.scene = (oma_ui_scene_t)255;
    oma_ui_render(&model);
    if(!tree_has_text(lv_screen_active(), "DISCONNECTED")) {
        fprintf(stderr, "invalid scene did not fail safe to home\n");
        return EXIT_FAILURE;
    }

    oma_ui_deinit();
    if(used_memory() > baseline + 1024U) {
        fprintf(stderr, "deinit retained UI heap\n");
        return EXIT_FAILURE;
    }
    if(!oma_ui_init(ignore_intent, NULL)) {
        fprintf(stderr, "reinit failed\n");
        return EXIT_FAILURE;
    }
    model.scene = OMA_UI_HOME_CONNECTED;
    oma_ui_render(&model);
    if(!tree_has_text(lv_screen_active(), "CONNECTED")) {
        fprintf(stderr, "reinitialized UI did not render\n");
        return EXIT_FAILURE;
    }
    oma_ui_deinit();
    lv_display_delete(display);
    lv_deinit();
    return EXIT_SUCCESS;
}
