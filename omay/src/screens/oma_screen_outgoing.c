#include "internal/oma_ui_internal.h"

#include <stdio.h>
#include <string.h>

static lv_obj_t *outgoing_countdown;
static oma_ui_peer_t outgoing_peer;
static bool outgoing_peer_valid;
static oma_ui_sigil_t outgoing_remote_sigil;

static lv_obj_t *label(lv_obj_t *parent, const char *text, int32_t x, int32_t y,
                       const lv_font_t *font, uint32_t color)
{
    lv_obj_t *item = lv_label_create(parent);
    if(item == NULL) return NULL;
    lv_label_set_text(item, text);
    lv_obj_set_pos(item, x, y);
    lv_obj_set_style_text_font(item, font, 0);
    lv_obj_set_style_text_color(item, lv_color_hex(color), 0);
    return item;
}

static lv_obj_t *dot(lv_obj_t *root, int32_t x, int32_t y, int32_t size,
                     uint32_t color)
{
    lv_obj_t *item = lv_obj_create(root);
    if(item == NULL) return NULL;
    lv_obj_remove_style_all(item);
    lv_obj_clear_flag(item, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(item, x, y);
    lv_obj_set_size(item, size, size);
    lv_obj_set_style_radius(item, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(item, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(item, LV_OPA_COVER, 0);
    return item;
}

static bool portrait(lv_obj_t *root, oma_ui_profile_t profile,
                     const uint8_t id_bytes[OMA_UI_OMA_ID_BYTES], int32_t x,
                     bool show_id)
{
    const lv_image_dsc_t *asset = oma_ui_asset_for_profile(profile, 64U);
    lv_obj_t *image;
    char id[24];
    if(show_id) {
        if(!oma_ui_format_short_id(id_bytes, false, id, sizeof(id)) ||
           label(root, id, x - 1, 151, &oma_ui_font_id,
                 asset == NULL ? OMA_UI_COLOR_MUTED_HEX :
                                 OMA_UI_COLOR_TEXT_HEX) == NULL)
            return false;
    }
    if(asset == NULL)
        return label(root, "UNKNOWN", x + 4, 105, &lv_font_montserrat_12,
                     OMA_UI_COLOR_MUTED_HEX) != NULL;
    image = lv_image_create(root);
    if(image == NULL) return false;
    lv_image_set_src(image, asset);
    lv_obj_set_pos(image, x, 83);
    return true;
}

bool oma_screen_outgoing_enter(lv_obj_t *root, const oma_ui_model_t *model)
{
    lv_obj_t *node;
    outgoing_countdown = NULL;
    outgoing_peer_valid = false;
    memset(&outgoing_remote_sigil, 0, sizeof(outgoing_remote_sigil));
    if(root == NULL || model == NULL) return false;
    outgoing_peer_valid = model->interaction_peer_valid;
    if(outgoing_peer_valid) outgoing_peer = model->interaction_peer;
    else memset(&outgoing_peer, 0, sizeof(outgoing_peer));

    if(label(root, "NIGHT SIGNAL", 13, 4, &lv_font_montserrat_10,
             OMA_UI_COLOR_MUTED_HEX) == NULL ||
       label(root, "Greet sent", 13, 16, OMA_UI_FONT_DISPLAY,
             OMA_UI_COLOR_BRIGHT_HEX) == NULL ||
       label(root, "SENDING", 260, 34, &lv_font_montserrat_10,
             OMA_UI_COLOR_GOLD_HEX) == NULL ||
       !portrait(root, model->local_profile, model->local_oma_id, 34, false) ||
       label(root, "YOU", 52, 167, &lv_font_montserrat_10,
             OMA_UI_COLOR_MUTED_HEX) == NULL ||
       !portrait(root,
                 outgoing_peer_valid ? outgoing_peer.profile :
                                       OMA_UI_PROFILE_UNKNOWN,
                 outgoing_peer.oma_id, 232, outgoing_peer_valid) ||
       label(root, "waiting for reply", 110, 189, &lv_font_montserrat_10,
             OMA_UI_COLOR_BRIGHT_HEX) == NULL)
        return false;

    if(outgoing_peer_valid) {
        if(!oma_ui_sigil_create(root, &outgoing_remote_sigil, 266, 43,
                                OMA_UI_COLOR_GOLD_HEX)) {
            return false;
        }
        oma_ui_sigil_update(&outgoing_remote_sigil, outgoing_peer.oma_id);
    }

    node = lv_obj_create(root);
    if(node == NULL) return false;
    lv_obj_remove_style_all(node);
    lv_obj_clear_flag(node, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(node, 144, 72);
    lv_obj_set_size(node, 34, 34);
    lv_obj_set_style_radius(node, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(node, lv_color_hex(OMA_UI_COLOR_NIGHT_HEX), 0);
    lv_obj_set_style_bg_opa(node, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(node, lv_color_hex(OMA_UI_COLOR_GOLD_HEX), 0);
    lv_obj_set_style_border_width(node, 2, 0);
    outgoing_countdown = label(node, "15", 4, 2, &lv_font_montserrat_16,
                               OMA_UI_COLOR_BRIGHT_HEX);
    if(outgoing_countdown == NULL ||
       label(node, "SEC", 8, 20, &lv_font_montserrat_10,
             OMA_UI_COLOR_GOLD_HEX) == NULL ||
       dot(root, 114, 96, 6, OMA_UI_COLOR_GOLD_HEX) == NULL ||
       dot(root, 187, 81, 5, OMA_UI_COLOR_GOLD_HEX) == NULL ||
       dot(root, 222, 96, 5, OMA_UI_COLOR_GOLD_HEX) == NULL ||
       label(root, ">", 221, 88, &lv_font_montserrat_20,
             OMA_UI_COLOR_GOLD_HEX) == NULL)
        return false;
    oma_screen_outgoing_update(model);
    return true;
}

void oma_screen_outgoing_update(const oma_ui_model_t *model)
{
    uint8_t seconds;
    char text[4];
    if(outgoing_countdown == NULL || model == NULL) return;
    seconds = model->remaining_seconds;
    if(seconds > OMA_UI_MAX_COUNTDOWN_SECONDS)
        seconds = OMA_UI_MAX_COUNTDOWN_SECONDS;
    (void)snprintf(text, sizeof(text), "%u", (unsigned)seconds);
    oma_ui_label_set_text_if_changed(outgoing_countdown, text);
}

void oma_screen_outgoing_leave(void)
{
    outgoing_countdown = NULL;
    outgoing_peer_valid = false;
    memset(&outgoing_peer, 0, sizeof(outgoing_peer));
    memset(&outgoing_remote_sigil, 0, sizeof(outgoing_remote_sigil));
}
