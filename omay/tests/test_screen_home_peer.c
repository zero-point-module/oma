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

static lv_obj_t *make_root(void)
{
    lv_display_t *display;
    lv_obj_t *root;

    lv_init();
    display = lv_display_create(OMA_UI_WIDTH, OMA_UI_HEIGHT);
    if(display == NULL) {
        return NULL;
    }
    lv_display_set_flush_cb(display, flush_cb);
    lv_display_set_buffers(display,
                           draw_buffer,
                           NULL,
                           sizeof(draw_buffer),
                           LV_DISPLAY_RENDER_MODE_PARTIAL);
    root = lv_obj_create(NULL);
    if(root != NULL) {
        lv_screen_load(root);
    }
    return root;
}

static size_t object_count(const lv_obj_t *object)
{
    size_t count = 1U;
    uint32_t index;

    for(index = 0U; index < lv_obj_get_child_count(object); ++index) {
        count += object_count(lv_obj_get_child(object, (int32_t)index));
    }
    return count;
}

static bool tree_has_text(const lv_obj_t *object, const char *needle)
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

static bool tree_has_exact_text(const lv_obj_t *object, const char *expected)
{
    uint32_t index;

    if(lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) {
        return false;
    }
    if(lv_obj_check_type(object, &lv_label_class) &&
       strcmp(lv_label_get_text(object), expected) == 0) {
        return true;
    }
    for(index = 0U; index < lv_obj_get_child_count(object); ++index) {
        if(tree_has_exact_text(lv_obj_get_child(object, (int32_t)index), expected)) {
            return true;
        }
    }
    return false;
}

static lv_obj_t *tree_find_image_source(lv_obj_t *object, const void *source)
{
    uint32_t index;
    if(lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) {
        return NULL;
    }
    if(lv_obj_check_type(object, &lv_image_class) &&
       lv_image_get_src(object) == source) {
        return object;
    }
    for(index = 0U; index < lv_obj_get_child_count(object); ++index) {
        lv_obj_t *match = tree_find_image_source(
            lv_obj_get_child(object, (int32_t)index), source);
        if(match != NULL) {
            return match;
        }
    }
    return NULL;
}

static bool tree_has_image_source(lv_obj_t *object, const void *source)
{
    return tree_find_image_source(object, source) != NULL;
}

static void fill_id(uint8_t id[OMA_UI_OMA_ID_BYTES], uint8_t first)
{
    uint8_t index;
    for(index = 0U; index < OMA_UI_OMA_ID_BYTES; ++index) {
        id[index] = (uint8_t)(first + index);
    }
}

static int test_home(void)
{
    lv_obj_t *root = make_root();
    oma_ui_model_t model = {0};
    size_t entered_count;

    if(root == NULL) {
        return 1;
    }
    model.scene = OMA_UI_HOME_DISCONNECTED;
    model.local_profile = OMA_UI_PROFILE_BUNNY;
    fill_id(model.local_oma_id, 0xA0U);
    model.mood = 37U;
    model.energy = 82U;
    model.friend_count = 65535U;
    model.battery_valid = true;
    model.battery_percent = 64U;

    if(!oma_screen_home_enter(root, &model)) {
        fprintf(stderr, "home enter failed\n");
        return 1;
    }
    entered_count = object_count(root);
    if(entered_count > 30U || !tree_has_exact_text(root, "NIGHT SIGNAL") ||
       !tree_has_exact_text(root, "Omay") ||
       !tree_has_exact_text(root, "OFFLINE") ||
       !tree_has_text(root, "A0A1…AEAF") ||
       !tree_has_text(root, "37\nMOOD") ||
       !tree_has_text(root, "82\nENERGY") ||
       !tree_has_text(root, "65535\nFRIENDS") ||
       !tree_has_exact_text(root, "Omaway offline") ||
       tree_has_exact_text(root, "SELECT") || tree_has_text(root, "BATTERY") ||
       !tree_has_image_source(root,
                              oma_ui_asset_for_profile(OMA_UI_PROFILE_BUNNY,
                                                       128U))) {
        fprintf(stderr, "home disconnected content incorrect\n");
        return 1;
    }

    model.scene = OMA_UI_HOME_CONNECTED;
    model.omaway_connected = true;
    model.local_profile = OMA_UI_PROFILE_UNKNOWN;
    model.battery_valid = false;
    model.peer_count = 2U;
    model.peers[0].presence = OMA_UI_PRESENCE_OFFLINE;
    model.peers[1].presence = OMA_UI_PRESENCE_BUSY;
    oma_screen_home_update(&model);
    if(object_count(root) != entered_count || !tree_has_exact_text(root, "LINKED") ||
       !tree_has_text(root, "UNKNOWN") || !tree_has_exact_text(root, "SELECT") ||
       !tree_has_exact_text(root, "Peers") ||
       !tree_has_exact_text(root, "your signal") || tree_has_text(root, "BATTERY") ||
       tree_has_image_source(root,
                             oma_ui_asset_for_profile(OMA_UI_PROFILE_BUNNY,
                                                      128U))) {
        fprintf(stderr, "home update rebuilt or stale content remains\n");
        return 1;
    }
    model.peers[1].presence = OMA_UI_PRESENCE_OFFLINE;
    oma_screen_home_update(&model);
    if(tree_has_exact_text(root, "SELECT") || object_count(root) != entered_count) {
        fprintf(stderr, "home unavailable peer hint incorrect\n");
        return 1;
    }
    oma_screen_home_leave();
    lv_obj_delete(root);
    return 0;
}

static int test_peer_select(void)
{
    lv_obj_t *root = make_root();
    oma_ui_model_t model = {0};
    size_t entered_count;
    uint8_t index;

    if(root == NULL) {
        return 1;
    }
    model.scene = OMA_UI_PEER_SELECT;
    model.omaway_connected = true;
    model.peer_count = OMA_UI_MAX_PEERS;
    model.selected_peer = 1U;
    for(index = 0U; index < OMA_UI_MAX_PEERS; ++index) {
        fill_id(model.peers[index].oma_id, (uint8_t)(0x10U + index));
        model.peers[index].profile = (index == 0U) ? OMA_UI_PROFILE_UNKNOWN
                                                   : OMA_UI_PROFILE_SAPO;
        model.peers[index].presence = (oma_ui_presence_t)(index % 3U);
    }
    model.peers[0].oma_id[0] = 0xA1U;
    model.peers[0].oma_id[1] = 0xB2U;
    model.peers[0].oma_id[14] = 0xC3U;
    model.peers[0].oma_id[15] = 0xD4U;
    model.peers[1].oma_id[0] = 0xA1U;
    model.peers[1].oma_id[1] = 0xB2U;
    model.peers[1].oma_id[14] = 0xC3U;
    model.peers[1].oma_id[15] = 0xD4U;

    if(!oma_screen_peer_select_enter(root, &model)) {
        fprintf(stderr, "peer enter failed\n");
        return 1;
    }
    entered_count = object_count(root);
    if(entered_count > 45U || !tree_has_exact_text(root, "NIGHT SIGNAL") ||
       !tree_has_exact_text(root, "Tune a signal") ||
       !tree_has_exact_text(root, "2 / 8") ||
       !tree_has_exact_text(root, "SELECT") ||
       !tree_has_exact_text(root, "Greet") ||
       !tree_has_exact_text(root, "CANCEL") ||
       !tree_has_exact_text(root, "Back") ||
       !tree_has_text(root, "A1B2") || !tree_has_text(root, "C3D4") ||
       !tree_has_text(root, "UNKNOWN") || !tree_has_text(root, "OFFLINE") ||
       !tree_has_text(root, "ONLINE") || !tree_has_text(root, "BUSY") ||
       !tree_has_exact_text(root, "▲ UP  DOWN ▼") ||
       !tree_has_image_source(root,
                              oma_ui_asset_for_profile(OMA_UI_PROFILE_SAPO, 64U))) {
        fprintf(stderr, "peer selector content incorrect\n");
        return 1;
    }

    model.peer_count = 1U;
    model.selected_peer = 0U;
    model.peers[0].presence = OMA_UI_PRESENCE_ONLINE;
    oma_screen_peer_select_update(&model);
    if(object_count(root) != entered_count ||
       !tree_has_exact_text(root, "1 / 1") ||
       !tree_has_text(root, "A1B2…C3D4") ||
       tree_has_text(root, "1112…1F20")) {
        fprintf(stderr, "peer update rebuilt or collision state stale\n");
        return 1;
    }
    model.peers[0].presence = OMA_UI_PRESENCE_OFFLINE;
    oma_screen_peer_select_update(&model);
    if(!tree_has_exact_text(root, "SELECT") ||
       !tree_has_exact_text(root, "OFFLINE")) {
        fprintf(stderr, "offline selected peer control is not disabled\n");
        return 1;
    }
    model.peers[0].presence = OMA_UI_PRESENCE_ONLINE;
    model.omaway_connected = false;
    oma_screen_peer_select_update(&model);
    if(!tree_has_exact_text(root, "OFFLINE") ||
       tree_has_exact_text(root, "Greet")) {
        fprintf(stderr, "disconnected selector advertises greet\n");
        return 1;
    }
    oma_screen_peer_select_leave();
    lv_obj_delete(root);
    return 0;
}

int main(void)
{
    if(test_home() != 0 || test_peer_select() != 0) {
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
