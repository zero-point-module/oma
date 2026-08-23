#include "internal/oma_ui_internal.h"

typedef struct {
    lv_obj_t *title;
    lv_obj_t *beam;
    lv_obj_t *beam_core;
    lv_obj_t *portrait;
    lv_obj_t *unknown;
    lv_obj_t *mood;
    lv_obj_t *hint;
} world_screen_t;

static world_screen_t screen;

static lv_obj_t *label_create(lv_obj_t *parent, const lv_font_t *font,
                              uint32_t color, const char *text)
{
    lv_obj_t *label = lv_label_create(parent);
    if(label != NULL) {
        lv_label_set_text(label, text);
        lv_obj_set_style_text_font(label, font, 0);
        lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    }
    return label;
}

bool oma_screen_world_event_enter(lv_obj_t *root,
                                  const oma_ui_model_t *model)
{
    if(root == NULL || model == NULL || screen.title != NULL) return false;
    screen.title = label_create(root, &lv_font_montserrat_16,
                                OMA_UI_COLOR_GOLD_HEX, "WORLD MOOD BOOST");
    screen.beam = lv_obj_create(root);
    screen.beam_core = lv_obj_create(screen.beam);
    screen.portrait = lv_image_create(root);
    screen.unknown = label_create(root, &lv_font_montserrat_12,
                                  OMA_UI_COLOR_MID_HEX, "UNKNOWN");
    screen.mood = label_create(root, &lv_font_montserrat_12, 0x7EE0A3U,
                               "MOOD +10");
    screen.hint = oma_ui_component_create_hint(root, "CANCEL / DISMISS",
                                                OMA_UI_COLOR_GOLD_HEX, true,
                                                OMA_UI_KEY_CANCEL);
    if(screen.title == NULL || screen.beam == NULL || screen.beam_core == NULL ||
       screen.portrait == NULL || screen.unknown == NULL ||
       screen.mood == NULL || screen.hint == NULL) {
        screen = (world_screen_t){0};
        lv_obj_clean(root);
        return false;
    }
    lv_obj_set_pos(screen.title, 13, 10);
    lv_obj_set_size(screen.title, 294, 19);
    lv_obj_set_pos(screen.beam, 91, 38);
    lv_obj_set_size(screen.beam, 138, 146);
    lv_obj_clear_flag(screen.beam, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(screen.beam, 0, 0);
    lv_obj_set_style_border_width(screen.beam, 0, 0);
    lv_obj_set_style_bg_color(screen.beam, lv_color_hex(0x3A2C58U), 0);
    lv_obj_set_style_bg_opa(screen.beam, LV_OPA_COVER, 0);
    lv_obj_set_pos(screen.beam_core, 34, 0);
    lv_obj_set_size(screen.beam_core, 70, 146);
    lv_obj_set_style_border_width(screen.beam_core, 0, 0);
    lv_obj_set_style_bg_color(screen.beam_core,
                              lv_color_hex(OMA_UI_COLOR_FAINT_HEX), 0);
    lv_obj_set_style_bg_opa(screen.beam_core, LV_OPA_40, 0);
    lv_obj_set_pos(screen.portrait, 96, 45);
    lv_obj_set_pos(screen.unknown, 0, 103);
    lv_obj_set_width(screen.unknown, 320);
    lv_obj_set_style_text_align(screen.unknown, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(screen.mood, 0, 174);
    lv_obj_set_width(screen.mood, 320);
    lv_obj_set_style_text_align(screen.mood, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(screen.hint, 149, 212);
    lv_obj_set_size(screen.hint, 163, 22);
    oma_screen_world_event_update(model);
    return true;
}

void oma_screen_world_event_update(const oma_ui_model_t *model)
{
    const lv_image_dsc_t *asset;
    if(model == NULL || screen.title == NULL) return;
    asset = oma_ui_asset_for_profile(model->local_profile, 128U);
    if(asset != NULL) {
        oma_ui_image_set_src_if_changed(screen.portrait, asset);
        oma_ui_obj_set_hidden(screen.portrait, false);
        oma_ui_obj_set_hidden(screen.unknown, true);
    }
    else {
        oma_ui_image_set_src_if_changed(screen.portrait, NULL);
        oma_ui_obj_set_hidden(screen.portrait, true);
        oma_ui_obj_set_hidden(screen.unknown, false);
    }
    oma_ui_label_set_text_if_changed(screen.title, "WORLD MOOD BOOST");
    oma_ui_label_set_text_if_changed(screen.mood, "MOOD +10");
}

void oma_screen_world_event_leave(void)
{
    screen = (world_screen_t){0};
}
