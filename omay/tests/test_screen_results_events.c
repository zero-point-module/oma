#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "internal/oma_ui_internal.h"

static lv_obj_t *root;
static int failed;
static uint8_t draw_buffer[320U * 20U * 4U];

static void flush_cb(lv_display_t *display,
                     const lv_area_t *area,
                     uint8_t *pixels)
{
    (void)area;
    (void)pixels;
    lv_display_flush_ready(display);
}

static bool tree_has_text(lv_obj_t *object, const char *text)
{
    uint32_t index;

    if(lv_obj_check_type(object, &lv_label_class) &&
       strcmp(lv_label_get_text(object), text) == 0) {
        return true;
    }
    for(index = 0U; index < lv_obj_get_child_count(object); ++index) {
        if(tree_has_text(lv_obj_get_child(object, index), text)) {
            return true;
        }
    }
    return false;
}

static bool tree_has_image_source(lv_obj_t *object, const void *source)
{
    uint32_t index;
    if(lv_obj_check_type(object, &lv_image_class) &&
       lv_image_get_src(object) == source) {
        return true;
    }
    for(index = 0U; index < lv_obj_get_child_count(object); ++index) {
        if(tree_has_image_source(lv_obj_get_child(object, (int32_t)index),
                                 source)) {
            return true;
        }
    }
    return false;
}

static void expect_text(const char *text)
{
    if(!tree_has_text(root, text)) {
        fprintf(stderr, "missing label: %s\n", text);
        failed = 1;
    }
}

static void expect_no_text(const char *text)
{
    if(tree_has_text(root, text)) {
        fprintf(stderr, "unexpected label: %s\n", text);
        failed = 1;
    }
}

static void expect_stable_count(uint32_t before, const char *scene)
{
    const uint32_t after = lv_obj_get_child_count(root);
    if(after != before) {
        fprintf(stderr, "%s object count changed: %u -> %u\n",
                scene, (unsigned)before, (unsigned)after);
        failed = 1;
    }
}

static oma_ui_model_t result_model(oma_ui_scene_t scene)
{
    oma_ui_model_t model = {0};
    unsigned index;

    model.scene = scene;
    model.interaction_peer_valid = true;
    model.interaction_peer.profile = OMA_UI_PROFILE_SAPO;
    for(index = 0U; index < OMA_UI_OMA_ID_BYTES; ++index) {
        model.interaction_peer.oma_id[index] = (uint8_t)(index + 1U);
    }
    return model;
}

static void test_results(void)
{
    oma_ui_model_t model = result_model(OMA_UI_RESULT_ACCEPTED);
    uint32_t count;

    if(!oma_screen_result_enter(root, &model)) {
        fprintf(stderr, "result enter failed\n");
        failed = 1;
        return;
    }
    expect_text("GREET ACCEPTED");
    expect_text("MOOD +5\nFRIEND +1");
    expect_text("0102…0F10");
    expect_text("CANCEL");
    expect_text("Dismiss");
    expect_no_text("CANCEL / DISMISS");
    count = lv_obj_get_child_count(root);

    model.scene = OMA_UI_RESULT_REJECTED;
    oma_screen_result_update(&model);
    expect_stable_count(count, "result");
    expect_text("GREET REJECTED");
    expect_text("NO STATE\nCHANGE");

    model.scene = OMA_UI_RESULT_OTHER;
    model.other_result = OMA_UI_RESULT_TIMEOUT;
    oma_screen_result_update(&model);
    expect_text("TIMEOUT");
    model.other_result = OMA_UI_RESULT_UNAVAILABLE;
    oma_screen_result_update(&model);
    expect_text("UNAVAILABLE");
    model.other_result = OMA_UI_RESULT_FAILED;
    oma_screen_result_update(&model);
    expect_text("FAILED");
    expect_stable_count(count, "result");

    model.interaction_peer_valid = false;
    oma_screen_result_update(&model);
    expect_text("UNKNOWN");
    expect_no_text("0102…0F10");
    expect_stable_count(count, "result absent participant");
    oma_screen_result_leave();
    lv_obj_clean(root);
}

static void test_world_event(void)
{
    oma_ui_model_t model = {0};
    uint32_t count;

    model.scene = OMA_UI_WORLD_MOOD_BOOST;
    if(!oma_screen_world_event_enter(root, &model)) {
        fprintf(stderr, "world event enter failed\n");
        failed = 1;
        return;
    }
    expect_text("WORLD MOOD BOOST");
    expect_text("+10");
    expect_text("MOOD");
    expect_text("UNKNOWN");
    if(tree_has_image_source(
           root,
           oma_ui_asset_for_profile(OMA_UI_PROFILE_DWARF, 128U))) {
        fprintf(stderr, "unknown world profile used false fallback art\n");
        failed = 1;
    }
    expect_text("CANCEL");
    expect_text("Dismiss");
    expect_no_text("CANCEL / DISMISS");
    expect_no_text("MIC");
    expect_no_text("AUDIO");
    count = lv_obj_get_child_count(root);
    model.local_profile = OMA_UI_PROFILE_SAPO;
    oma_screen_world_event_update(&model);
    if(!tree_has_image_source(
           root,
           oma_ui_asset_for_profile(OMA_UI_PROFILE_SAPO, 128U))) {
        fprintf(stderr, "known world profile did not render\n");
        failed = 1;
    }
    model.local_profile = OMA_UI_PROFILE_UNKNOWN;
    oma_screen_world_event_update(&model);
    if(tree_has_image_source(
           root,
           oma_ui_asset_for_profile(OMA_UI_PROFILE_SAPO, 128U))) {
        fprintf(stderr, "world profile invalidation leaked stale art\n");
        failed = 1;
    }
    model.mood = 100U;
    oma_screen_world_event_update(&model);
    expect_stable_count(count, "world event");
    oma_screen_world_event_leave();
    lv_obj_clean(root);
}

static void test_errors(void)
{
    static const char *const labels[] = {
        "UNSUPPORTED VERSION", "UNKNOWN MESSAGE TYPE", "INVALID FLAGS",
        "INVALID LENGTH", "INVALID CRC", "INVALID SOURCE",
        "INVALID DESTINATION", "FRAGMENT ORDER", "FRAGMENT TIMEOUT",
        "QUEUE FULL", "DESTINATION UNAVAILABLE", "SEQUENCE GAP",
        "INVALID STATE", "INTERACTION TIMEOUT", "MALFORMED PAYLOAD",
        "INTERNAL ERROR"
    };
    oma_ui_model_t model = {0};
    uint32_t count;
    uint16_t code;
    char numeric[7];

    model.scene = OMA_UI_PROTOCOL_ERROR;
    model.protocol_error_code = 1U;
    if(!oma_screen_error_enter(root, &model)) {
        fprintf(stderr, "error enter failed\n");
        failed = 1;
        return;
    }
    count = lv_obj_get_child_count(root);
    for(code = 1U; code <= 16U; ++code) {
        model.protocol_error_code = code;
        model.world_sequence_gap = false;
        oma_screen_error_update(&model);
        (void)snprintf(numeric, sizeof(numeric), "0x%04X", code);
        expect_text(labels[code - 1U]);
        expect_text(numeric);
        expect_text("CANCEL");
        expect_text("Dismiss");
        expect_no_text("CANCEL / DISMISS");
        expect_no_text("RETRY");
        expect_stable_count(count, "error");
    }
    model.protocol_error_code = 0xFFFFU;
    oma_screen_error_update(&model);
    expect_text("UNKNOWN ERROR");
    expect_text("0xFFFF");
    model.protocol_error_code = 0x0010U;
    model.world_sequence_gap = true;
    oma_screen_error_update(&model);
    expect_text("SEQUENCE GAP");
    expect_text("0x0010");
    expect_stable_count(count, "error gap");
    oma_screen_error_leave();
    lv_obj_clean(root);
}

int main(void)
{
    lv_display_t *display;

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
    root = lv_obj_create(NULL);
    if(root == NULL) {
        lv_display_delete(display);
        lv_deinit();
        return EXIT_FAILURE;
    }
    lv_screen_load(root);
    fprintf(stderr, "results\n");
    test_results();
    fprintf(stderr, "world\n");
    test_world_event();
    fprintf(stderr, "errors\n");
    test_errors();
    fprintf(stderr, "cleanup\n");
    lv_obj_delete(root);
    lv_display_delete(display);
    lv_deinit();
    return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
