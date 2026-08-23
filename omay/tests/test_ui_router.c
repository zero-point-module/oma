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

static bool tree_has_text(lv_obj_t *object, const char *needle)
{
    uint32_t index;

    if(lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) {
        return false;
    }
    if(lv_obj_check_type(object, &lv_label_class)) {
        const char *text = lv_label_get_text(object);
        if(text != NULL && strstr(text, needle) != NULL) {
            return true;
        }
    }
    for(index = 0U; index < lv_obj_get_child_count(object); ++index) {
        if(tree_has_text(lv_obj_get_child(object, (int32_t)index), needle)) {
            return true;
        }
    }
    return false;
}

static uint32_t object_count(lv_obj_t *object)
{
    uint32_t total = 1U;
    uint32_t index;
    for(index = 0U; index < lv_obj_get_child_count(object); ++index) {
        total += object_count(lv_obj_get_child(object, (int32_t)index));
    }
    return total;
}

static void fill_model(oma_ui_model_t *model)
{
    uint8_t index;

    *model = (oma_ui_model_t){0};
    model->local_profile = OMA_UI_PROFILE_BUNNY;
    model->mood = 50U;
    model->energy = 50U;
    model->battery_valid = true;
    model->battery_percent = 88U;
    model->omaway_connected = true;
    model->peer_count = 1U;
    model->peers[0].presence = OMA_UI_PRESENCE_ONLINE;
    model->peers[0].profile = OMA_UI_PROFILE_SAPO;
    model->interaction_peer_valid = true;
    model->interaction_peer = model->peers[0];
    model->remaining_seconds = 15U;
    model->protocol_error_code = 0x0005U;
    for(index = 0U; index < OMA_UI_OMA_ID_BYTES; ++index) {
        model->local_oma_id[index] = (uint8_t)(0xA0U + index);
        model->peers[0].oma_id[index] = (uint8_t)(0x10U + index);
    }
    model->interaction_peer = model->peers[0];
}

int main(void)
{
    static const struct {
        oma_ui_scene_t scene;
        const char *text;
    } cases[] = {
        {OMA_UI_HOME_DISCONNECTED, "DISCONNECTED"},
        {OMA_UI_HOME_CONNECTED, "CONNECTED"},
        {OMA_UI_PEER_SELECT, "CHOOSE A PEER"},
        {OMA_UI_OUTGOING_PENDING, "GREET SENT"},
        {OMA_UI_INCOMING_GREET, "INCOMING GREET"},
        {OMA_UI_RESULT_ACCEPTED, "GREET ACCEPTED"},
        {OMA_UI_RESULT_REJECTED, "GREET REJECTED"},
        {OMA_UI_RESULT_OTHER, "TIMEOUT"},
        {OMA_UI_WORLD_MOOD_BOOST, "WORLD MOOD BOOST"},
        {OMA_UI_PROTOCOL_ERROR, "INVALID CRC"},
    };
    lv_display_t *display;
    oma_ui_model_t model;
    lv_obj_t *root;
    size_t index;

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
    if(!oma_ui_init(ignore_intent, NULL)) {
        return EXIT_FAILURE;
    }
    root = lv_screen_active();
    fill_model(&model);

    for(index = 0U; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        uint32_t before;
        model.scene = cases[index].scene;
        model.other_result = OMA_UI_RESULT_TIMEOUT;
        oma_ui_render(&model);
        if(!tree_has_text(root, cases[index].text) || object_count(root) > 160U) {
            fprintf(stderr, "router failed scene %d (%s)\n",
                    (int)cases[index].scene, cases[index].text);
            return EXIT_FAILURE;
        }
        if(cases[index].scene != OMA_UI_HOME_DISCONNECTED &&
           cases[index].scene != OMA_UI_HOME_CONNECTED &&
           !tree_has_text(root, "A0A1…AEAF")) {
            fprintf(stderr, "scene %d lacks persistent local ID\n",
                    (int)cases[index].scene);
            return EXIT_FAILURE;
        }
        before = object_count(root);
        oma_ui_render(&model);
        if(object_count(root) != before) {
            fprintf(stderr, "unchanged render changed object count\n");
            return EXIT_FAILURE;
        }
        model.remaining_seconds = 9U;
        oma_ui_render(&model);
        if(object_count(root) != before) {
            fprintf(stderr, "same-scene update changed object count\n");
            return EXIT_FAILURE;
        }
    }

    fill_model(&model);
    model.scene = OMA_UI_OUTGOING_PENDING;
    model.interaction_peer = model.peers[0];
    oma_ui_render(&model);
    if(!tree_has_text(root, "1011…1E1F")) {
        fprintf(stderr, "initial interaction participant missing\n");
        return EXIT_FAILURE;
    }
    {
        uint8_t byte;
        for(byte = 0U; byte < OMA_UI_OMA_ID_BYTES; ++byte) {
            model.peers[0].oma_id[byte] = (uint8_t)(0x60U + byte);
        }
    }
    oma_ui_render(&model);
    if(!tree_has_text(root, "1011…1E1F")) {
        fprintf(stderr, "peer-list churn replaced active participant\n");
        return EXIT_FAILURE;
    }
    model.interaction_peer = model.peers[0];
    oma_ui_render(&model);
    if(!tree_has_text(root, "6061…6E6F") ||
       tree_has_text(root, "1011…1E1F")) {
        fprintf(stderr, "authoritative interaction replacement stayed stale\n");
        return EXIT_FAILURE;
    }
    model.interaction_peer_valid = false;
    oma_ui_render(&model);
    if(!tree_has_text(root, "UNKNOWN") ||
       tree_has_text(root, "6061…6E6F")) {
        fprintf(stderr, "invalidated interaction leaked stale ID\n");
        return EXIT_FAILURE;
    }

    oma_ui_deinit();
    lv_display_delete(display);
    lv_deinit();
    return EXIT_SUCCESS;
}
