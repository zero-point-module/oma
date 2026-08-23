#include "internal/oma_ui_internal.h"

#include <stdio.h>
#include <string.h>

static lv_obj_t *outgoing_countdown;
static lv_obj_t *outgoing_progress;
static oma_ui_peer_t outgoing_peer;
static bool outgoing_peer_valid;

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

static bool show_peer(lv_obj_t *root, const oma_ui_model_t *model)
{
    char id[24];
    const lv_image_dsc_t *asset;
    lv_obj_t *image;

    outgoing_peer_valid = model->interaction_peer_valid;
    if(!outgoing_peer_valid) {
        memset(&outgoing_peer, 0, sizeof(outgoing_peer));
        return make_label(root, "UNKNOWN", 218, 80, &lv_font_montserrat_12,
                          OMA_UI_COLOR_MID_HEX) != NULL;
    }
    outgoing_peer = model->interaction_peer;
    if(!oma_ui_format_short_id(outgoing_peer.oma_id, false, id, sizeof(id)) ||
       make_label(root, id, 205, 142, &oma_ui_font_id,
                  OMA_UI_COLOR_BRIGHT_HEX) == NULL) {
        return false;
    }
    asset = oma_ui_asset_for_profile(outgoing_peer.profile, 64U);
    if(asset == NULL) {
        return make_label(root, "UNKNOWN", 218, 80, &lv_font_montserrat_12,
                          OMA_UI_COLOR_MID_HEX) != NULL;
    }
    image = lv_image_create(root);
    if(image == NULL) {
        return false;
    }
    lv_image_set_src(image, asset);
    lv_obj_set_pos(image, 218, 68);
    return true;
}

bool oma_screen_outgoing_enter(lv_obj_t *root, const oma_ui_model_t *model)
{
    lv_obj_t *local_image;
    const lv_image_dsc_t *local_asset;

    outgoing_countdown = NULL;
    outgoing_progress = NULL;
    outgoing_peer_valid = false;
    if(root == NULL || model == NULL) {
        return false;
    }
    if(make_label(root, "GREET SENT", 13, 10, &lv_font_montserrat_16,
                  OMA_UI_COLOR_GOLD_HEX) == NULL ||
       make_label(root, "YOU", 38, 142, &lv_font_montserrat_12,
                  OMA_UI_COLOR_TEXT_HEX) == NULL ||
       make_label(root, "OMAWAY", 126, 142, &lv_font_montserrat_12,
                  OMA_UI_COLOR_GOLD_HEX) == NULL ||
       make_label(root, ">", 91, 96, &lv_font_montserrat_16,
                  OMA_UI_COLOR_MID_HEX) == NULL ||
       make_label(root, ">", 198, 96, &lv_font_montserrat_16,
                  OMA_UI_COLOR_MID_HEX) == NULL || !show_peer(root, model)) {
        outgoing_countdown = NULL;
        return false;
    }
    local_asset = oma_ui_asset_for_profile(model->local_profile, 64U);
    if(local_asset != NULL) {
        local_image = lv_image_create(root);
        if(local_image == NULL) {
            outgoing_countdown = NULL;
            return false;
        }
        lv_image_set_src(local_image, local_asset);
        lv_obj_set_pos(local_image, 24, 68);
    }
    outgoing_countdown = make_label(root, "0", 66, 166,
                                    &lv_font_montserrat_14,
                                    OMA_UI_COLOR_GOLD_HEX);
    if(outgoing_countdown == NULL) {
        return false;
    }
    lv_obj_set_width(outgoing_countdown, 188);
    lv_obj_set_style_text_align(outgoing_countdown, LV_TEXT_ALIGN_CENTER, 0);
    outgoing_progress = lv_bar_create(root);
    if(outgoing_progress == NULL) {
        outgoing_countdown = NULL;
        return false;
    }
    lv_obj_set_pos(outgoing_progress, 67, 188);
    lv_obj_set_size(outgoing_progress, 186, 8);
    lv_bar_set_range(outgoing_progress, 0, OMA_UI_MAX_COUNTDOWN_SECONDS);
    lv_obj_set_style_radius(outgoing_progress, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(
        outgoing_progress, lv_color_hex(OMA_UI_COLOR_FAINT_HEX), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(outgoing_progress, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(
        outgoing_progress, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(
        outgoing_progress, lv_color_hex(OMA_UI_COLOR_GOLD_HEX),
        LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(outgoing_progress, LV_OPA_COVER,
                            LV_PART_INDICATOR);
    oma_screen_outgoing_update(model);
    return true;
}

void oma_screen_outgoing_update(const oma_ui_model_t *model)
{
    uint8_t seconds;
    char text[8];
    if(outgoing_countdown == NULL || outgoing_progress == NULL ||
       model == NULL) {
        return;
    }
    seconds = model->remaining_seconds;
    if(seconds > OMA_UI_MAX_COUNTDOWN_SECONDS) {
        seconds = OMA_UI_MAX_COUNTDOWN_SECONDS;
    }
    (void)snprintf(text, sizeof(text), "%u SEC", (unsigned)seconds);
    lv_label_set_text(outgoing_countdown, text);
    lv_bar_set_value(outgoing_progress, seconds, LV_ANIM_OFF);
}

void oma_screen_outgoing_leave(void)
{
    outgoing_countdown = NULL;
    outgoing_progress = NULL;
    outgoing_peer_valid = false;
    memset(&outgoing_peer, 0, sizeof(outgoing_peer));
}
