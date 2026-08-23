#include "internal/oma_ui_internal.h"

#include "oma_assets.h"

#include <stdio.h>
#include <string.h>

static const uint8_t ellipsis_bitmap[16] = {
    0xFFU, 0xFFU, 0x00U, 0xFFU, 0xFFU, 0x00U, 0xFFU, 0xFFU,
    0xFFU, 0xFFU, 0x00U, 0xFFU, 0xFFU, 0x00U, 0xFFU, 0xFFU,
};

static const uint8_t mood_bitmap[100] = {
    0, 64, 255, 255, 128, 128, 255, 255, 64, 0,
    128, 255, 255, 255, 255, 255, 255, 255, 255, 128,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    192, 255, 255, 255, 255, 255, 255, 255, 255, 192,
    96, 255, 255, 255, 255, 255, 255, 255, 255, 96,
    0, 192, 255, 255, 255, 255, 255, 255, 192, 0,
    0, 64, 255, 255, 255, 255, 255, 255, 64, 0,
    0, 0, 128, 255, 255, 255, 255, 128, 0, 0,
    0, 0, 0, 128, 255, 255, 128, 0, 0, 0,
};

static const uint8_t friends_bitmap[120] = {
    0, 0, 64, 255, 64, 0, 0, 0, 64, 255, 64, 0,
    0, 64, 255, 255, 255, 64, 0, 64, 255, 255, 255, 64,
    0, 64, 255, 255, 255, 64, 0, 64, 255, 255, 255, 64,
    0, 0, 64, 255, 64, 0, 0, 0, 64, 255, 64, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 128, 255, 255, 128, 0, 0, 128, 255, 255, 128, 0,
    128, 255, 255, 255, 255, 0, 0, 255, 255, 255, 255, 128,
    255, 255, 255, 255, 255, 0, 0, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 0, 0, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 0, 0, 255, 255, 255, 255, 255,
};

static bool id_font_get_glyph_dsc(const lv_font_t *font,
                                  lv_font_glyph_dsc_t *glyph,
                                  uint32_t letter,
                                  uint32_t next_letter)
{
    (void)font;
    (void)next_letter;
    glyph->format = LV_FONT_GLYPH_FORMAT_A8;
    switch(letter) {
        case 0x2026U:
            glyph->adv_w = 10U;
            glyph->box_w = 8U;
            glyph->box_h = 2U;
            glyph->ofs_x = 1;
            glyph->ofs_y = 0;
            glyph->stride = 8U;
            glyph->gid.index = 0U;
            return true;
        case 0xE000U:
            glyph->adv_w = 12U;
            glyph->box_w = 10U;
            glyph->box_h = 10U;
            glyph->ofs_x = 1;
            glyph->ofs_y = -1;
            glyph->stride = 10U;
            glyph->gid.index = 1U;
            return true;
        case 0xE001U:
            glyph->adv_w = 14U;
            glyph->box_w = 12U;
            glyph->box_h = 10U;
            glyph->ofs_x = 1;
            glyph->ofs_y = -1;
            glyph->stride = 12U;
            glyph->gid.index = 2U;
            return true;
        default:
            return false;
    }
}

static const void *id_font_get_glyph_bitmap(lv_font_glyph_dsc_t *glyph,
                                             lv_draw_buf_t *draw_buffer)
{
    (void)draw_buffer;
    switch(glyph->gid.index) {
        case 0U: return ellipsis_bitmap;
        case 1U: return mood_bitmap;
        case 2U: return friends_bitmap;
        default: return NULL;
    }
}

const lv_font_t oma_ui_font_id = {
    .get_glyph_dsc = id_font_get_glyph_dsc,
    .get_glyph_bitmap = id_font_get_glyph_bitmap,
    .release_glyph = NULL,
    .line_height = 12,
    .base_line = 3,
    .subpx = LV_FONT_SUBPX_NONE,
    .kerning = LV_FONT_KERNING_NORMAL,
    .static_bitmap = 1,
    .underline_position = -2,
    .underline_thickness = 1,
    .dsc = NULL,
    .fallback = &lv_font_montserrat_12,
    .user_data = NULL,
};

bool oma_ui_format_short_id(const uint8_t oma_id[OMA_UI_OMA_ID_BYTES],
                            bool expanded,
                            char *output,
                            size_t output_size)
{
    int written;

    if(oma_id == NULL || output == NULL || output_size == 0U) {
        return false;
    }

    if(expanded) {
        written = snprintf(output,
                           output_size,
                           "%02X%02X%02X%02X…%02X%02X%02X%02X",
                           oma_id[0],
                           oma_id[1],
                           oma_id[2],
                           oma_id[3],
                           oma_id[12],
                           oma_id[13],
                           oma_id[14],
                           oma_id[15]);
    }
    else {
        written = snprintf(output,
                           output_size,
                           "%02X%02X…%02X%02X",
                           oma_id[0],
                           oma_id[1],
                           oma_id[14],
                           oma_id[15]);
    }

    return written >= 0 && (size_t)written < output_size;
}

bool oma_ui_short_ids_collide(
    const uint8_t first[OMA_UI_OMA_ID_BYTES],
    const uint8_t second[OMA_UI_OMA_ID_BYTES])
{
    if(first == NULL || second == NULL ||
       memcmp(first, second, OMA_UI_OMA_ID_BYTES) == 0) {
        return false;
    }

    return first[0] == second[0] && first[1] == second[1] &&
           first[14] == second[14] && first[15] == second[15];
}

lv_obj_t *oma_ui_component_create_hint(lv_obj_t *parent,
                                       const char *text,
                                       uint32_t accent_hex,
                                       bool focused,
                                       oma_ui_key_t key)
{
    lv_obj_t *hint;
    lv_obj_t *label;
    const lv_color_t accent = lv_color_hex(accent_hex);

    if(parent == NULL || text == NULL || key < OMA_UI_KEY_UP ||
       key > OMA_UI_KEY_CANCEL) {
        return NULL;
    }

    hint = lv_obj_create(parent);
    if(hint == NULL) {
        return NULL;
    }
    lv_obj_set_user_data(
        hint, (void *)(uintptr_t)((unsigned int)key + 1U));
    lv_obj_remove_style_all(hint);
    lv_obj_set_size(hint, 64, 24);
    lv_obj_clear_flag(hint, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(hint, 3, 0);
    lv_obj_set_style_border_color(hint, accent, 0);
    lv_obj_set_style_border_width(hint, focused ? OMA_UI_FOCUS_WIDTH : 1, 0);
    lv_obj_set_style_bg_color(hint, accent, 0);
    lv_obj_set_style_bg_opa(hint, focused ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_shadow_color(hint, lv_color_hex(OMA_UI_COLOR_FAINT_HEX), 0);
    lv_obj_set_style_shadow_width(hint, 3, 0);
    lv_obj_set_style_shadow_offset_y(hint, 3, 0);
    lv_obj_set_style_shadow_opa(hint, LV_OPA_COVER, 0);

    label = lv_label_create(hint);
    if(label == NULL) {
        lv_obj_delete(hint);
        return NULL;
    }
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(
        label,
        lv_color_hex(focused ? OMA_UI_COLOR_VOID_HEX : accent_hex),
        0);
    lv_obj_center(label);
    return hint;
}

void oma_ui_component_set_pressed(lv_obj_t *hint, bool pressed)
{
    if(hint == NULL) {
        return;
    }

    lv_obj_set_style_translate_y(hint, pressed ? 2 : 0, 0);
    lv_obj_set_style_shadow_width(hint, pressed ? 0 : 3, 0);
}

void oma_ui_component_set_key_pressed(lv_obj_t *root,
                                      oma_ui_key_t key,
                                      bool pressed)
{
    const void *marker = (void *)(uintptr_t)((unsigned int)key + 1U);
    uint32_t index;

    if(root == NULL) {
        return;
    }
    if(lv_obj_get_user_data(root) == marker &&
       !lv_obj_has_flag(root, LV_OBJ_FLAG_HIDDEN)) {
        oma_ui_component_set_pressed(root, pressed);
    }
    for(index = 0U; index < lv_obj_get_child_count(root); ++index) {
        oma_ui_component_set_key_pressed(
            lv_obj_get_child(root, (int32_t)index), key, pressed);
    }
}

void oma_ui_label_set_text_if_changed(lv_obj_t *label, const char *text)
{
    const char *current;
    if(label == NULL || text == NULL) {
        return;
    }
    current = lv_label_get_text(label);
    if(current == NULL || strcmp(current, text) != 0) {
        lv_label_set_text(label, text);
    }
}

void oma_ui_image_set_src_if_changed(lv_obj_t *image, const void *source)
{
    if(image != NULL && lv_image_get_src(image) != source) {
        lv_image_set_src(image, source);
    }
}

void oma_ui_obj_set_hidden(lv_obj_t *object, bool hidden)
{
    if(object == NULL || lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN) == hidden) {
        return;
    }
    if(hidden) {
        lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
    }
    else {
        lv_obj_clear_flag(object, LV_OBJ_FLAG_HIDDEN);
    }
}

void oma_ui_obj_set_text_color_if_changed(lv_obj_t *object,
                                          uint32_t color_hex)
{
    const lv_color_t color = lv_color_hex(color_hex);
    if(object != NULL &&
       !lv_color_eq(lv_obj_get_style_text_color(object, LV_PART_MAIN), color)) {
        lv_obj_set_style_text_color(object, color, 0);
    }
}

#define OMA_UI_PROFILE_ASSET_CASE(name) \
    switch(size) { \
        case 128U: return &oma_sprite_##name##_idle1_128; \
        case 64U: return &oma_sprite_##name##_idle1_64; \
        case 32U: return &oma_sprite_##name##_idle1_32; \
        case 16U: return &oma_sprite_##name##_idle1_16; \
        default: return NULL; \
    }

const lv_image_dsc_t *oma_ui_asset_for_profile(oma_ui_profile_t profile,
                                                uint16_t size)
{
    switch(profile) {
        case OMA_UI_PROFILE_BUNNY:
            OMA_UI_PROFILE_ASSET_CASE(bunny)
        case OMA_UI_PROFILE_CARPINCHO:
            OMA_UI_PROFILE_ASSET_CASE(carpincho)
        case OMA_UI_PROFILE_DWARF:
            OMA_UI_PROFILE_ASSET_CASE(dwarf)
        case OMA_UI_PROFILE_SAPO:
            OMA_UI_PROFILE_ASSET_CASE(sapo)
        case OMA_UI_PROFILE_UNKNOWN:
        default:
            return NULL;
    }
}

#undef OMA_UI_PROFILE_ASSET_CASE
