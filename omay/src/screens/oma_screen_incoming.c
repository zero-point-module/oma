#include "internal/oma_ui_internal.h"

#include <stdio.h>
#include <string.h>

static lv_obj_t *incoming_countdown;
static lv_obj_t *incoming_progress;
static oma_ui_peer_t incoming_peer;
static bool incoming_peer_valid;

static lv_obj_t *make_label(lv_obj_t *parent, const char *text, int32_t x,
                            int32_t y, const lv_font_t *font,
                            uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    if(label == NULL) {
        return NULL;
    }
    lv_label_set_text(label, text);
    lv_obj_set_pos(label, x, y);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    return label;
}

static bool show_copied_peer(lv_obj_t *root, const oma_ui_model_t *model)
{
    char id[24];
    const lv_image_dsc_t *asset;
    lv_obj_t *image;

    incoming_peer_valid = model->interaction_peer_valid;
    if(!incoming_peer_valid) {
        memset(&incoming_peer, 0, sizeof(incoming_peer));
        return make_label(root, "UNKNOWN", 126, 91, &lv_font_montserrat_14,
                          OMA_UI_COLOR_MID_HEX) != NULL;
    }
    incoming_peer = model->interaction_peer;
    if(!oma_ui_format_short_id(incoming_peer.oma_id, false, id, sizeof(id)) ||
       make_label(root, id, 113, 136, &oma_ui_font_id,
                  OMA_UI_COLOR_BRIGHT_HEX) == NULL) {
        return false;
    }
    asset = oma_ui_asset_for_profile(incoming_peer.profile, 64U);
    if(asset == NULL) {
        return make_label(root, "UNKNOWN", 126, 80, &lv_font_montserrat_12,
                          OMA_UI_COLOR_MID_HEX) != NULL;
    }
    image = lv_image_create(root);
    if(image == NULL) {
        return false;
    }
    lv_image_set_src(image, asset);
    lv_obj_set_pos(image, 128, 65);
    return true;
}

bool oma_screen_incoming_enter(lv_obj_t *root, const oma_ui_model_t *model)
{
    lv_obj_t *accept;
    lv_obj_t *reject;

    incoming_countdown = NULL;
    incoming_progress = NULL;
    incoming_peer_valid = false;
    if(root == NULL || model == NULL) {
        return false;
    }
    if(make_label(root, "INCOMING GREET", 13, 10, &lv_font_montserrat_16,
                  OMA_UI_COLOR_GOLD_HEX) == NULL ||
       !show_copied_peer(root, model)) {
        return false;
    }
    incoming_countdown = make_label(root, "0", 66, 162,
                                    &lv_font_montserrat_14,
                                    OMA_UI_COLOR_GOLD_HEX);
    if(incoming_countdown == NULL) {
        return false;
    }
    lv_obj_set_width(incoming_countdown, 188);
    lv_obj_set_style_text_align(incoming_countdown, LV_TEXT_ALIGN_CENTER, 0);
    incoming_progress = lv_bar_create(root);
    if(incoming_progress == NULL) {
        incoming_countdown = NULL;
        return false;
    }
    lv_obj_set_pos(incoming_progress, 67, 188);
    lv_obj_set_size(incoming_progress, 186, 8);
    lv_bar_set_range(incoming_progress, 0, OMA_UI_MAX_COUNTDOWN_SECONDS);
    lv_obj_set_style_radius(incoming_progress, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(
        incoming_progress, lv_color_hex(OMA_UI_COLOR_FAINT_HEX), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(incoming_progress, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(
        incoming_progress, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(
        incoming_progress, lv_color_hex(OMA_UI_COLOR_GOLD_HEX),
        LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(incoming_progress, LV_OPA_COVER,
                            LV_PART_INDICATOR);

    accept = oma_ui_component_create_hint(root, "SELECT / ACCEPT",
                                          OMA_UI_COLOR_GOLD_HEX, true,
                                          OMA_UI_KEY_SELECT);
    reject = oma_ui_component_create_hint(root, "CANCEL / REJECT",
                                          OMA_UI_COLOR_ROSE_HEX, false,
                                          OMA_UI_KEY_CANCEL);
    if(accept == NULL || reject == NULL) {
        incoming_countdown = NULL;
        return false;
    }
    lv_obj_set_pos(accept, 8, 212);
    lv_obj_set_size(accept, 143, 22);
    lv_obj_set_pos(reject, 169, 212);
    lv_obj_set_size(reject, 143, 22);
    oma_screen_incoming_update(model);
    return true;
}

void oma_screen_incoming_update(const oma_ui_model_t *model)
{
    uint8_t seconds;
    char text[8];
    if(incoming_countdown == NULL || incoming_progress == NULL ||
       model == NULL) {
        return;
    }
    seconds = model->remaining_seconds;
    if(seconds > OMA_UI_MAX_COUNTDOWN_SECONDS) {
        seconds = OMA_UI_MAX_COUNTDOWN_SECONDS;
    }
    (void)snprintf(text, sizeof(text), "%u SEC", (unsigned)seconds);
    lv_label_set_text(incoming_countdown, text);
    lv_bar_set_value(incoming_progress, seconds, LV_ANIM_OFF);
}

void oma_screen_incoming_leave(void)
{
    incoming_countdown = NULL;
    incoming_progress = NULL;
    incoming_peer_valid = false;
    memset(&incoming_peer, 0, sizeof(incoming_peer));
}
