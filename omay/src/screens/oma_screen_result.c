#include "internal/oma_ui_internal.h"

#include <string.h>

typedef struct {
    lv_obj_t *panel;
    lv_obj_t *title;
    lv_obj_t *portrait;
    lv_obj_t *unknown;
    lv_obj_t *identity;
    lv_obj_t *outcome;
    lv_obj_t *hint;
} result_screen_t;

static result_screen_t screen;

static lv_obj_t *create_label(lv_obj_t *parent, const lv_font_t *font,
                              uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    if(label != NULL) {
        lv_obj_set_style_text_font(label, font, 0);
        lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
        lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
    }
    return label;
}

static const char *result_title(const oma_ui_model_t *model)
{
    if(model->scene == OMA_UI_RESULT_ACCEPTED) return "GREET ACCEPTED";
    if(model->scene == OMA_UI_RESULT_REJECTED) return "GREET REJECTED";
    if(model->other_result == OMA_UI_RESULT_TIMEOUT) return "TIMEOUT";
    if(model->other_result == OMA_UI_RESULT_UNAVAILABLE) return "UNAVAILABLE";
    return "FAILED";
}

static void update_participant(const oma_ui_model_t *model)
{
    const lv_image_dsc_t *asset = NULL;
    char id[24];

    if(model->interaction_peer_valid) {
        asset = oma_ui_asset_for_profile(model->interaction_peer.profile, 64U);
        (void)oma_ui_format_short_id(model->interaction_peer.oma_id,
                                     false, id, sizeof(id));
        oma_ui_label_set_text_if_changed(screen.identity, id);
        oma_ui_obj_set_hidden(screen.identity, false);
        oma_ui_label_set_text_if_changed(screen.unknown, "UNKNOWN");
        if(asset != NULL) {
            oma_ui_image_set_src_if_changed(screen.portrait, asset);
            oma_ui_obj_set_hidden(screen.portrait, false);
            oma_ui_obj_set_hidden(screen.unknown, true);
        }
        else {
            oma_ui_obj_set_hidden(screen.portrait, true);
            oma_ui_obj_set_hidden(screen.unknown, false);
        }
    }
    else {
        oma_ui_obj_set_hidden(screen.portrait, true);
        oma_ui_obj_set_hidden(screen.unknown, false);
        oma_ui_label_set_text_if_changed(screen.unknown, "UNKNOWN");
        oma_ui_label_set_text_if_changed(screen.identity, "UNKNOWN");
    }
}

bool oma_screen_result_enter(lv_obj_t *root, const oma_ui_model_t *model)
{
    if(root == NULL || model == NULL || screen.panel != NULL) return false;

    screen.title = create_label(root, &lv_font_montserrat_16,
                                OMA_UI_COLOR_GOLD_HEX);
    screen.panel = lv_obj_create(root);
    screen.portrait = lv_image_create(screen.panel);
    screen.unknown = create_label(screen.panel, &lv_font_montserrat_12,
                                  OMA_UI_COLOR_MID_HEX);
    screen.identity = create_label(screen.panel, &oma_ui_font_id,
                                   OMA_UI_COLOR_BRIGHT_HEX);
    screen.outcome = create_label(screen.panel, &lv_font_montserrat_12,
                                  OMA_UI_COLOR_MID_HEX);
    screen.hint = oma_ui_component_create_hint(root, "CANCEL / DISMISS",
                                                OMA_UI_COLOR_GOLD_HEX, true,
                                                OMA_UI_KEY_CANCEL);
    if(screen.title == NULL || screen.panel == NULL || screen.portrait == NULL ||
       screen.unknown == NULL || screen.identity == NULL ||
       screen.outcome == NULL || screen.hint == NULL) {
        screen = (result_screen_t){0};
        lv_obj_clean(root);
        return false;
    }

    lv_obj_set_pos(screen.title, 13, 10);
    lv_obj_set_size(screen.title, 294, 19);
    lv_obj_set_pos(screen.panel, 34, 50);
    lv_obj_set_size(screen.panel, 252, 134);
    lv_obj_clear_flag(screen.panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(screen.panel, 28, 0);
    lv_obj_set_style_bg_color(screen.panel, lv_color_hex(0x1A1038U), 0);
    lv_obj_set_style_bg_opa(screen.panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(screen.panel,
                                  lv_color_hex(OMA_UI_COLOR_BRIGHT_HEX), 0);
    lv_obj_set_style_border_width(screen.panel, 2, 0);
    lv_obj_set_pos(screen.portrait, 92, 13);
    lv_obj_set_pos(screen.unknown, 0, 34);
    lv_obj_set_width(screen.unknown, 248);
    lv_obj_set_style_text_align(screen.unknown, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(screen.identity, 0, 87);
    lv_obj_set_width(screen.identity, 248);
    lv_obj_set_style_text_align(screen.identity, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(screen.outcome, 0, 108);
    lv_obj_set_width(screen.outcome, 248);
    lv_obj_set_style_text_align(screen.outcome, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(screen.hint, 149, 212);
    lv_obj_set_size(screen.hint, 163, 22);
    oma_screen_result_update(model);
    return true;
}

void oma_screen_result_update(const oma_ui_model_t *model)
{
    if(model == NULL || screen.panel == NULL) return;
    oma_ui_label_set_text_if_changed(screen.title, result_title(model));
    oma_ui_label_set_text_if_changed(screen.outcome,
        model->scene == OMA_UI_RESULT_ACCEPTED ?
        "MOOD +5 / FRIEND +1" : "NO STATE CHANGE");
    oma_ui_obj_set_text_color_if_changed(
        screen.outcome,
        model->scene == OMA_UI_RESULT_ACCEPTED ?
        0x7EE0A3U : OMA_UI_COLOR_MID_HEX);
    update_participant(model);
}

void oma_screen_result_leave(void)
{
    screen = (result_screen_t){0};
}
