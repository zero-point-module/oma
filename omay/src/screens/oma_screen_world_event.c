#include "internal/oma_ui_internal.h"

typedef struct {
    lv_obj_t *eyebrow;
    lv_obj_t *title;
    lv_obj_t *status;
    lv_obj_t *beam_outer;
    lv_obj_t *beam_middle;
    lv_obj_t *beam_core;
    lv_obj_t *moon;
    lv_obj_t *portrait;
    lv_obj_t *unknown;
    lv_obj_t *mood;
    lv_obj_t *caption;
    lv_obj_t *hint;
    oma_ui_weather_t weather;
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
        lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
    }
    return label;
}

static lv_obj_t *beam_create(lv_obj_t *root, int32_t x, int32_t width,
                             uint32_t color, lv_opa_t opacity)
{
    lv_obj_t *beam = lv_obj_create(root);
    if(beam != NULL) {
        lv_obj_remove_style_all(beam);
        lv_obj_clear_flag(beam, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_pos(beam, x, 30);
        lv_obj_set_size(beam, width, 178);
        lv_obj_set_style_bg_color(beam, lv_color_hex(color), 0);
        lv_obj_set_style_bg_opa(beam, opacity, 0);
    }
    return beam;
}

bool oma_screen_world_event_enter(lv_obj_t *root,
                                  const oma_ui_model_t *model)
{
    if(root == NULL || model == NULL || screen.title != NULL) return false;
    screen.eyebrow = label_create(root, &lv_font_montserrat_10,
                                  OMA_UI_COLOR_MUTED_HEX, "NIGHT SIGNAL");
    screen.title = label_create(root, &lv_font_montserrat_16,
                                OMA_UI_COLOR_TEXT_HEX, "WORLD MOOD BOOST");
    screen.status = label_create(root, &lv_font_montserrat_10,
                                 OMA_UI_COLOR_GREEN_HEX, "+10 MOOD");
    screen.beam_outer = beam_create(root, 70, 180,
                                    OMA_UI_COLOR_RAISED_HEX, LV_OPA_60);
    screen.beam_middle = beam_create(root, 101, 118,
                                     OMA_UI_COLOR_VIOLET_HEX, LV_OPA_20);
    screen.beam_core = beam_create(root, 132, 56,
                                   OMA_UI_COLOR_BRIGHT_HEX, LV_OPA_20);
    screen.moon = lv_obj_create(root);
    screen.portrait = lv_image_create(root);
    screen.unknown = label_create(root, &lv_font_montserrat_12,
                                  OMA_UI_COLOR_BRIGHT_HEX, "UNKNOWN");
    screen.mood = label_create(root, &lv_font_montserrat_20,
                               OMA_UI_COLOR_GREEN_HEX, "+10");
    screen.caption = label_create(root, &lv_font_montserrat_10,
                                  OMA_UI_COLOR_MUTED_HEX, "MOOD");
    screen.hint = oma_ui_component_create_hint(root, "CANCEL / Dismiss",
                                                OMA_UI_COLOR_GOLD_HEX, true,
                                                OMA_UI_KEY_CANCEL);
    if(screen.eyebrow == NULL || screen.title == NULL || screen.status == NULL ||
       screen.beam_outer == NULL || screen.beam_middle == NULL ||
       screen.beam_core == NULL || screen.moon == NULL ||
       screen.portrait == NULL || screen.unknown == NULL ||
       screen.mood == NULL || screen.caption == NULL || screen.hint == NULL ||
       !oma_ui_weather_create(root, &screen.weather, 128, 93)) {
        screen = (world_screen_t){0};
        lv_obj_clean(root);
        return false;
    }
    lv_obj_remove_style_all(screen.moon);
    lv_obj_set_pos(screen.moon, 157, 58);
    lv_obj_set_size(screen.moon, 7, 7);
    lv_obj_set_style_radius(screen.moon, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(screen.moon,
                              lv_color_hex(OMA_UI_COLOR_GOLD_HEX), 0);
    lv_obj_set_style_bg_opa(screen.moon, LV_OPA_COVER, 0);
    lv_obj_set_pos(screen.eyebrow, 13, 6);
    lv_obj_set_pos(screen.title, 13, 18);
    lv_obj_set_size(screen.title, 180, 24);
    lv_obj_set_pos(screen.status, 244, 43);
    lv_obj_set_width(screen.status, 63);
    lv_obj_set_style_text_align(screen.status, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(screen.portrait, 96, 65);
    lv_obj_set_pos(screen.unknown, 112, 108);
    lv_obj_set_width(screen.unknown, 96);
    lv_obj_set_style_text_align(screen.unknown, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(screen.mood, 247, 100);
    lv_obj_set_width(screen.mood, 70);
    lv_obj_set_pos(screen.caption, 251, 124);
    lv_obj_set_pos(screen.hint, 187, 210);
    lv_obj_set_size(screen.hint, 126, 26);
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
    oma_ui_weather_update(&screen.weather, 100U, 100U);
    oma_ui_label_set_text_if_changed(screen.title, "WORLD MOOD BOOST");
    oma_ui_label_set_text_if_changed(screen.status, "+10 MOOD");
    oma_ui_label_set_text_if_changed(screen.mood, "+10");
}

void oma_screen_world_event_leave(void)
{
    screen = (world_screen_t){0};
}
