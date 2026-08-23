#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "internal/oma_ui_internal.h"

static unsigned object_count(lv_obj_t *object)
{
    unsigned count = 1U;
    uint32_t index;
    for(index = 0U; index < lv_obj_get_child_count(object); ++index) {
        count += object_count(lv_obj_get_child(object, (int32_t)index));
    }
    return count;
}

static bool has_text(lv_obj_t *object, const char *wanted)
{
    uint32_t index;
    if(lv_obj_check_type(object, &lv_label_class) &&
       strcmp(lv_label_get_text(object), wanted) == 0) {
        return true;
    }
    for(index = 0U; index < lv_obj_get_child_count(object); ++index) {
        if(has_text(lv_obj_get_child(object, (int32_t)index), wanted)) {
            return true;
        }
    }
    return false;
}

static bool has_bar(lv_obj_t *object)
{
    uint32_t index;
    if(lv_obj_check_type(object, &lv_bar_class)) {
        return true;
    }
    for(index = 0U; index < lv_obj_get_child_count(object); ++index) {
        if(has_bar(lv_obj_get_child(object, (int32_t)index))) {
            return true;
        }
    }
    return false;
}

static bool has_image_source(lv_obj_t *object, const void *source)
{
    uint32_t index;
    if(lv_obj_check_type(object, &lv_image_class) &&
       lv_image_get_src(object) == source) {
        return true;
    }
    for(index = 0U; index < lv_obj_get_child_count(object); ++index) {
        if(has_image_source(lv_obj_get_child(object, (int32_t)index), source)) {
            return true;
        }
    }
    return false;
}

static void fill_id(uint8_t id[OMA_UI_OMA_ID_BYTES], uint8_t first,
                    uint8_t second, uint8_t penultimate, uint8_t last)
{
    memset(id, 0x55, OMA_UI_OMA_ID_BYTES);
    id[0] = first;
    id[1] = second;
    id[14] = penultimate;
    id[15] = last;
}

static int require(bool condition, const char *message)
{
    if(!condition) {
        fprintf(stderr, "%s\n", message);
        return 1;
    }
    return 0;
}

int main(void)
{
    lv_display_t *display;
    lv_obj_t *root;
    oma_ui_model_t model;
    unsigned stable_count;
    int failed = 0;

    lv_init();
    display = lv_display_create(OMA_UI_WIDTH, OMA_UI_HEIGHT);
    root = lv_obj_create(NULL);
    memset(&model, 0, sizeof(model));
    model.local_profile = OMA_UI_PROFILE_BUNNY;
    model.interaction_peer_valid = true;
    model.interaction_peer.profile = OMA_UI_PROFILE_SAPO;
    fill_id(model.local_oma_id, 0x10, 0x20, 0x30, 0x40);
    fill_id(model.interaction_peer.oma_id, 0xA1, 0xB2, 0xC3, 0xD4);
    model.remaining_seconds = 15U;

    failed |= require(oma_screen_outgoing_enter(root, &model),
                      "outgoing enter failed");
    failed |= require(has_text(root, "GREET SENT"), "missing outgoing copy");
    failed |= require(has_text(root, "YOU"), "missing local participant");
    failed |= require(has_text(root, "OMAWAY"), "missing Omaway participant");
    failed |= require(has_text(root, "A1B2…C3D4"),
                      "outgoing did not copy interaction peer");
    failed |= require(has_text(root, "15 SEC") && has_bar(root),
                      "missing outgoing countdown track");
    failed |= require(
        has_image_source(root,
                         oma_ui_asset_for_profile(OMA_UI_PROFILE_BUNNY, 64U)) &&
        has_image_source(root,
                         oma_ui_asset_for_profile(OMA_UI_PROFILE_SAPO, 64U)),
        "outgoing participants are not hero scale");
    failed |= require(!has_text(root, "CANCEL") && !has_text(root, "TX") &&
                      !has_text(root, "RX"), "outgoing exposes forbidden controls/data");
    stable_count = object_count(root);
    fill_id(model.peers[0].oma_id, 0xFE, 0xED, 0xFA, 0xCE);
    model.peer_count = 1U;
    model.remaining_seconds = 9U;
    oma_screen_outgoing_update(&model);
    failed |= require(has_text(root, "A1B2…C3D4") && has_text(root, "9 SEC"),
                      "outgoing update replaced copied peer or missed 9");
    model.remaining_seconds = 1U;
    oma_screen_outgoing_update(&model);
    failed |= require(has_text(root, "1 SEC"), "outgoing missed 1");
    model.remaining_seconds = 0U;
    oma_screen_outgoing_update(&model);
    failed |= require(has_text(root, "0 SEC"), "outgoing missed 0");
    failed |= require(object_count(root) == stable_count,
                      "outgoing update grew object tree");
    oma_screen_outgoing_leave();
    oma_screen_outgoing_update(&model);
    lv_obj_clean(root);

    memset(&model, 0, sizeof(model));
    model.interaction_peer_valid = true;
    model.interaction_peer.profile = OMA_UI_PROFILE_UNKNOWN;
    fill_id(model.interaction_peer.oma_id, 0x11, 0x22, 0x33, 0x44);
    model.remaining_seconds = 15U;
    failed |= require(oma_screen_incoming_enter(root, &model),
                      "incoming enter failed");
    failed |= require(has_text(root, "INCOMING GREET"), "missing incoming copy");
    failed |= require(has_text(root, "1122…3344"),
                      "incoming missing copied unknown peer ID");
    failed |= require(has_text(root, "UNKNOWN"), "unknown profile unsafe/missing");
    failed |= require(has_text(root, "SELECT / ACCEPT") &&
                      has_text(root, "CANCEL / REJECT"), "missing physical hints");
    failed |= require(has_text(root, "15 SEC") && has_bar(root),
                      "missing incoming countdown track");
    stable_count = object_count(root);
    fill_id(model.peers[0].oma_id, 0xAA, 0xBB, 0xCC, 0xDD);
    model.peer_count = 1U;
    model.remaining_seconds = 9U;
    oma_screen_incoming_update(&model);
    failed |= require(has_text(root, "1122…3344") && has_text(root, "9 SEC"),
                      "incoming update replaced copied peer or missed 9");
    model.remaining_seconds = 1U;
    oma_screen_incoming_update(&model);
    failed |= require(has_text(root, "1 SEC"), "incoming missed 1");
    model.remaining_seconds = 0U;
    oma_screen_incoming_update(&model);
    failed |= require(has_text(root, "0 SEC"), "incoming missed 0");
    failed |= require(object_count(root) == stable_count,
                      "incoming update grew object tree");
    oma_screen_incoming_leave();
    oma_screen_incoming_update(&model);

    lv_obj_delete(root);
    lv_display_delete(display);
    lv_deinit();
    return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
