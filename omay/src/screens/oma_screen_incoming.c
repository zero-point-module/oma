#include "internal/oma_ui_internal.h"

#include <stdio.h>
#include <string.h>

static lv_obj_t *incoming_countdown;
static oma_ui_peer_t incoming_peer;
static bool incoming_peer_valid;
static oma_ui_sigil_t incoming_local_sigil;
static oma_ui_sigil_t incoming_remote_sigil;

static lv_obj_t *make_label(lv_obj_t *parent, const char *text, int32_t x,
                            int32_t y, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    if(label == NULL) return NULL;
    lv_label_set_text(label, text);
    lv_obj_set_pos(label, x, y);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    return label;
}

static lv_obj_t *make_dot(lv_obj_t *parent, int32_t x, int32_t y,
                          int32_t size, uint32_t color)
{
    lv_obj_t *dot = lv_obj_create(parent);
    if(dot == NULL) return NULL;
    lv_obj_remove_style_all(dot);
    lv_obj_clear_flag(dot, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(dot, x, y);
    lv_obj_set_size(dot, size, size);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(dot, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    return dot;
}

static bool show_participant(lv_obj_t *root, oma_ui_profile_t profile,
                             const uint8_t id_bytes[OMA_UI_OMA_ID_BYTES],
                             int32_t image_x, int32_t id_x, bool unknown,
                             bool show_id)
{
    char id[24];
    const lv_image_dsc_t *asset = oma_ui_asset_for_profile(profile, 64U);
    lv_obj_t *image;
    if(show_id &&
       (!oma_ui_format_short_id(id_bytes, false, id, sizeof(id)) ||
        make_label(root, id, id_x, 174, &oma_ui_font_id,
                   unknown ? OMA_UI_COLOR_MUTED_HEX : OMA_UI_COLOR_TEXT_HEX) == NULL))
        return false;
    if(asset == NULL)
        return make_label(root, "UNKNOWN", image_x + 4, 103,
                          &lv_font_montserrat_12,
                          OMA_UI_COLOR_MUTED_HEX) != NULL;
    image = lv_image_create(root);
    if(image == NULL) return false;
    lv_image_set_src(image, asset);
    lv_obj_set_pos(image, image_x, 87);
    return true;
}

bool oma_screen_incoming_enter(lv_obj_t *root, const oma_ui_model_t *model)
{
    lv_obj_t *node;
    lv_obj_t *accept;
    lv_obj_t *reject;
    incoming_countdown = NULL;
    incoming_peer_valid = false;
    memset(&incoming_local_sigil, 0, sizeof(incoming_local_sigil));
    memset(&incoming_remote_sigil, 0, sizeof(incoming_remote_sigil));
    if(root == NULL || model == NULL) return false;

    incoming_peer_valid = model->interaction_peer_valid;
    if(incoming_peer_valid) incoming_peer = model->interaction_peer;
    else memset(&incoming_peer, 0, sizeof(incoming_peer));

    if(make_label(root, "NIGHT SIGNAL", 13, 4, &lv_font_montserrat_10,
                  OMA_UI_COLOR_MUTED_HEX) == NULL ||
       make_label(root, "Incoming greet", 13, 16, OMA_UI_FONT_DISPLAY,
                  OMA_UI_COLOR_BRIGHT_HEX) == NULL ||
       make_label(root, "GREET", 270, 34, &lv_font_montserrat_10,
                  OMA_UI_COLOR_GOLD_HEX) == NULL ||
       !show_participant(root, model->local_profile, model->local_oma_id,
                         34, 39, model->local_profile == OMA_UI_PROFILE_UNKNOWN,
                         true) ||
       make_label(root, "YOU", 55, 159, &lv_font_montserrat_10,
                  OMA_UI_COLOR_MUTED_HEX) == NULL ||
       !show_participant(root,
                         incoming_peer_valid ? incoming_peer.profile :
                                               OMA_UI_PROFILE_UNKNOWN,
                         incoming_peer.oma_id, 225, 226, true,
                         incoming_peer_valid) ||
       make_label(root, "NEARBY OMA", 230, 159, &lv_font_montserrat_10,
                  OMA_UI_COLOR_MUTED_HEX) == NULL)
        return false;

    if(!oma_ui_sigil_create(root, &incoming_local_sigil, 42, 48,
                            OMA_UI_COLOR_BRIGHT_HEX)) {
        return false;
    }
    oma_ui_sigil_update(&incoming_local_sigil, model->local_oma_id);
    if(incoming_peer_valid) {
        if(!oma_ui_sigil_create(root, &incoming_remote_sigil, 254, 48,
                                OMA_UI_COLOR_GOLD_HEX)) {
            return false;
        }
        oma_ui_sigil_update(&incoming_remote_sigil, incoming_peer.oma_id);
    }

    node = lv_obj_create(root);
    if(node == NULL) return false;
    lv_obj_remove_style_all(node);
    lv_obj_clear_flag(node, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(node, 137, 94);
    lv_obj_set_size(node, 46, 46);
    lv_obj_set_style_radius(node, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(node, lv_color_hex(OMA_UI_COLOR_NIGHT_HEX), 0);
    lv_obj_set_style_bg_opa(node, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(node, lv_color_hex(OMA_UI_COLOR_GOLD_HEX), 0);
    lv_obj_set_style_border_width(node, 2, 0);
    incoming_countdown = make_label(node, "15", 5, 4, OMA_UI_FONT_DISPLAY,
                                    OMA_UI_COLOR_BRIGHT_HEX);
    if(incoming_countdown == NULL ||
       make_label(node, "SEC", 14, 28, &lv_font_montserrat_10,
                  OMA_UI_COLOR_GOLD_HEX) == NULL ||
       make_dot(root, 105, 116, 5, OMA_UI_COLOR_GOLD_HEX) == NULL ||
       make_dot(root, 126, 117, 3, OMA_UI_COLOR_GOLD_HEX) == NULL ||
       make_dot(root, 189, 117, 3, OMA_UI_COLOR_GOLD_HEX) == NULL ||
       make_dot(root, 207, 116, 5, OMA_UI_COLOR_GOLD_HEX) == NULL)
        return false;

    accept = oma_ui_component_create_hint(root, "SELECT  Accept",
                                          OMA_UI_COLOR_GOLD_HEX, true,
                                          OMA_UI_KEY_SELECT);
    reject = oma_ui_component_create_hint(root, "CANCEL  Reject",
                                          OMA_UI_COLOR_ROSE_HEX, false,
                                          OMA_UI_KEY_CANCEL);
    if(accept == NULL || reject == NULL) return false;
    oma_ui_component_set_hint_available(
        accept, model->omaway_connected && model->interaction_peer_valid, "Accept");
    oma_ui_component_set_hint_available(
        reject, model->omaway_connected && model->interaction_peer_valid, "Reject");
    lv_obj_set_pos(accept, 8, 210);
    lv_obj_set_size(accept, 144, 26);
    lv_obj_set_pos(reject, 168, 210);
    lv_obj_set_size(reject, 144, 26);
    oma_screen_incoming_update(model);
    return true;
}

void oma_screen_incoming_update(const oma_ui_model_t *model)
{
    uint8_t seconds;
    char text[4];
    if(incoming_countdown == NULL || model == NULL) return;
    seconds = model->remaining_seconds;
    if(seconds > OMA_UI_MAX_COUNTDOWN_SECONDS)
        seconds = OMA_UI_MAX_COUNTDOWN_SECONDS;
    (void)snprintf(text, sizeof(text), "%u", (unsigned)seconds);
    oma_ui_label_set_text_if_changed(incoming_countdown, text);
}

void oma_screen_incoming_leave(void)
{
    incoming_countdown = NULL;
    incoming_peer_valid = false;
    memset(&incoming_peer, 0, sizeof(incoming_peer));
    memset(&incoming_local_sigil, 0, sizeof(incoming_local_sigil));
    memset(&incoming_remote_sigil, 0, sizeof(incoming_remote_sigil));
}
