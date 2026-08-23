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

const lv_font_t oma_ui_font_stats = {
    .get_glyph_dsc = id_font_get_glyph_dsc,
    .get_glyph_bitmap = id_font_get_glyph_bitmap,
    .release_glyph = NULL,
    .line_height = 16,
    .base_line = 4,
    .subpx = LV_FONT_SUBPX_NONE,
    .kerning = LV_FONT_KERNING_NORMAL,
    .static_bitmap = 1,
    .underline_position = -2,
    .underline_thickness = 1,
    .dsc = NULL,
    .fallback = &lv_font_montserrat_16,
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

bool oma_ui_sigil_create(lv_obj_t *parent, oma_ui_sigil_t *sigil,
                         int32_t x, int32_t y, uint32_t color_hex)
{
    uint8_t index;
    static const uint8_t zero_id[OMA_UI_OMA_ID_BYTES] = {0};
    if(parent == NULL || sigil == NULL) {
        return false;
    }
    (void)memset(sigil, 0, sizeof(*sigil));
    sigil->origin_x = x;
    sigil->origin_y = y;
    sigil->line = lv_line_create(parent);
    if(sigil->line == NULL) {
        return false;
    }
    lv_obj_set_style_line_color(sigil->line, lv_color_hex(color_hex), 0);
    lv_obj_set_style_line_width(sigil->line, 1, 0);
    lv_obj_set_style_line_rounded(sigil->line, true, 0);
    for(index = 0U; index < 5U; ++index) {
        sigil->dots[index] = lv_obj_create(parent);
        if(sigil->dots[index] == NULL) {
            return false;
        }
        lv_obj_remove_style_all(sigil->dots[index]);
        lv_obj_clear_flag(sigil->dots[index], LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(sigil->dots[index], 2, 2);
        lv_obj_set_style_radius(sigil->dots[index], LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(
            sigil->dots[index], lv_color_hex(color_hex), 0);
        lv_obj_set_style_bg_opa(sigil->dots[index], LV_OPA_COVER, 0);
    }
    oma_ui_sigil_update(sigil, zero_id);
    return true;
}

void oma_ui_sigil_update(oma_ui_sigil_t *sigil,
                         const uint8_t oma_id[OMA_UI_OMA_ID_BYTES])
{
    uint8_t index;
    if(sigil == NULL || sigil->line == NULL || oma_id == NULL) {
        return;
    }
    for(index = 0U; index < 5U; ++index) {
        int32_t px = 2 + oma_id[index * 2U] % 19U;
        int32_t py = 2 + oma_id[index * 2U + 1U] % 19U;
        if(index > 0U && px == sigil->points[index - 1U].x &&
           py == sigil->points[index - 1U].y) {
            px = 2 + (px - 1 + 3) % 19;
        }
        sigil->points[index].x = px;
        sigil->points[index].y = py;
        lv_obj_set_pos(sigil->dots[index],
                       sigil->origin_x + px - 1,
                       sigil->origin_y + py - 1);
    }
    lv_line_set_points_mutable(sigil->line, sigil->points, 5U);
    lv_obj_set_pos(sigil->line, sigil->origin_x, sigil->origin_y);
    lv_obj_invalidate(sigil->line);
}

bool oma_ui_weather_create(lv_obj_t *parent, oma_ui_weather_t *weather,
                           int32_t x, int32_t y)
{
    static const lv_point_precise_t ray_points[3][2] = {
        {{32, 10}, {32, 2}},
        {{12, 46}, {4, 52}},
        {{52, 46}, {60, 52}},
    };
    uint8_t index;
    if(parent == NULL || weather == NULL) {
        return false;
    }
    (void)memset(weather, 0, sizeof(*weather));
    weather->origin_x = x;
    weather->origin_y = y;
    weather->halo = lv_obj_create(parent);
    if(weather->halo == NULL) {
        return false;
    }
    lv_obj_remove_style_all(weather->halo);
    lv_obj_clear_flag(weather->halo, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(weather->halo, x, y);
    lv_obj_set_size(weather->halo, 64, 64);
    lv_obj_set_style_radius(weather->halo, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(weather->halo, 1, 0);
    lv_obj_set_style_bg_opa(weather->halo, LV_OPA_TRANSP, 0);
    for(index = 0U; index < 3U; ++index) {
        weather->points[index][0] = ray_points[index][0];
        weather->points[index][1] = ray_points[index][1];
        weather->rays[index] = lv_line_create(parent);
        if(weather->rays[index] == NULL) {
            return false;
        }
        lv_line_set_points_mutable(
            weather->rays[index], weather->points[index], 2U);
        lv_obj_set_pos(weather->rays[index], x, y);
        lv_obj_set_style_line_width(weather->rays[index], 2, 0);
        lv_obj_set_style_line_rounded(weather->rays[index], true, 0);
    }
    oma_ui_weather_update(weather, 0U, 0U);
    return true;
}

void oma_ui_weather_update(oma_ui_weather_t *weather,
                           uint8_t mood, uint8_t energy)
{
    uint32_t color_hex;
    uint8_t visible_rays;
    uint8_t index;
    if(weather == NULL || weather->halo == NULL) {
        return;
    }
    color_hex = mood >= 80U ? OMA_UI_COLOR_GREEN_HEX :
                mood >= 50U ? OMA_UI_COLOR_GOLD_HEX :
                              OMA_UI_COLOR_MUTED_HEX;
    visible_rays = (uint8_t)(1U + (energy / 34U));
    if(visible_rays > 3U) {
        visible_rays = 3U;
    }
    lv_obj_set_style_border_color(
        weather->halo, lv_color_hex(color_hex), 0);
    lv_obj_set_style_border_opa(
        weather->halo,
        mood >= 80U ? LV_OPA_60 : mood >= 50U ? LV_OPA_40 : LV_OPA_20,
        0);
    for(index = 0U; index < 3U; ++index) {
        lv_obj_set_style_line_color(
            weather->rays[index], lv_color_hex(color_hex), 0);
        oma_ui_obj_set_hidden(weather->rays[index], index >= visible_rays);
    }
}

static const uint8_t key_markers[6] = {1U, 2U, 3U, 4U, 5U, 6U};

const void *oma_ui_key_marker(oma_ui_key_t key)
{
    if(key < OMA_UI_KEY_UP || key > OMA_UI_KEY_CANCEL) {
        return NULL;
    }
    return &key_markers[(unsigned int)key];
}

static const char *key_name(oma_ui_key_t key)
{
    switch(key) {
        case OMA_UI_KEY_UP: return "UP";
        case OMA_UI_KEY_DOWN: return "DOWN";
        case OMA_UI_KEY_LEFT: return "LEFT";
        case OMA_UI_KEY_RIGHT: return "RIGHT";
        case OMA_UI_KEY_SELECT: return "SELECT";
        case OMA_UI_KEY_CANCEL: return "CANCEL";
        default: return "KEY";
    }
}

static const char *hint_action(const char *text, const char *key_text)
{
    const char *action = text;
    const size_t key_length = strlen(key_text);
    if(strncmp(text, key_text, key_length) == 0) {
        action = text + key_length;
        while(*action == ' ' || *action == '/') {
            ++action;
        }
    }
    return *action == '\0' ? key_text : action;
}

lv_obj_t *oma_ui_component_create_hint(lv_obj_t *parent,
                                       const char *text,
                                       uint32_t accent_hex,
                                       bool focused,
                                       oma_ui_key_t key)
{
    lv_obj_t *hint;
    lv_obj_t *keycap;
    lv_obj_t *key_label;
    lv_obj_t *action_label;
    const lv_color_t accent = lv_color_hex(accent_hex);
    const char *key_text;
    const char *action;
    int32_t key_width;

    if(parent == NULL || text == NULL || key < OMA_UI_KEY_UP ||
       key > OMA_UI_KEY_CANCEL) {
        return NULL;
    }
    key_text = key_name(key);
    action = hint_action(text, key_text);
    key_width = key == OMA_UI_KEY_CANCEL ? 58 :
                key == OMA_UI_KEY_SELECT ? 54 : 44;

    hint = lv_obj_create(parent);
    if(hint == NULL) {
        return NULL;
    }
    lv_obj_set_user_data(hint, (void *)oma_ui_key_marker(key));
    lv_obj_remove_style_all(hint);
    lv_obj_set_size(hint, 120, 26);
    lv_obj_clear_flag(hint, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(hint, 6, 0);
    lv_obj_set_style_border_color(hint, accent, 0);
    lv_obj_set_style_border_width(hint, focused ? OMA_UI_FOCUS_WIDTH : 1, 0);
    lv_obj_set_style_bg_color(
        hint, lv_color_hex(focused ? accent_hex : OMA_UI_COLOR_NIGHT_HEX), 0);
    lv_obj_set_style_bg_opa(hint, LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_color(hint, lv_color_hex(OMA_UI_COLOR_NIGHT_HEX), 0);
    lv_obj_set_style_shadow_width(hint, 2, 0);
    lv_obj_set_style_shadow_offset_y(hint, 2, 0);
    lv_obj_set_style_shadow_opa(hint, LV_OPA_COVER, 0);

    keycap = lv_obj_create(hint);
    action_label = lv_label_create(hint);
    if(keycap == NULL || action_label == NULL) {
        lv_obj_delete(hint);
        return NULL;
    }
    lv_obj_remove_style_all(keycap);
    lv_obj_clear_flag(keycap, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(keycap, 4, 4);
    lv_obj_set_size(keycap, key_width, 18);
    lv_obj_set_style_radius(keycap, 4, 0);
    lv_obj_set_style_bg_color(
        keycap,
        lv_color_hex(focused ? OMA_UI_COLOR_NIGHT_HEX : OMA_UI_COLOR_RAISED_HEX),
        0);
    lv_obj_set_style_bg_opa(keycap, LV_OPA_COVER, 0);

    key_label = lv_label_create(keycap);
    if(key_label == NULL) {
        lv_obj_delete(hint);
        return NULL;
    }
    lv_label_set_text(key_label, key_text);
    lv_obj_set_style_text_font(key_label, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(key_label, accent, 0);
    lv_obj_center(key_label);

    lv_label_set_text(action_label, action);
    lv_obj_set_pos(action_label, key_width + 10, 6);
    lv_obj_set_width(action_label, 120 - key_width - 12);
    lv_label_set_long_mode(action_label, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_font(action_label, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(
        action_label,
        lv_color_hex(focused ? OMA_UI_COLOR_NIGHT_HEX : OMA_UI_COLOR_TEXT_HEX),
        0);
    return hint;
}

void oma_ui_component_set_hint_available(lv_obj_t *hint, bool available,
                                         const char *action)
{
    lv_obj_t *keycap;
    lv_obj_t *key_label;
    lv_obj_t *action_label;
    oma_ui_key_t key;
    const char *name = "KEY";
    if(hint == NULL || action == NULL || lv_obj_get_child_count(hint) < 2U) {
        return;
    }
    keycap = lv_obj_get_child(hint, 0);
    action_label = lv_obj_get_child(hint, 1);
    if(keycap == NULL || action_label == NULL ||
       lv_obj_get_child_count(keycap) == 0U) {
        return;
    }
    key_label = lv_obj_get_child(keycap, 0);
    for(key = OMA_UI_KEY_UP; key <= OMA_UI_KEY_CANCEL;
        key = (oma_ui_key_t)((unsigned int)key + 1U)) {
        if(lv_obj_get_user_data(hint) == oma_ui_key_marker(key)) {
            name = key_name(key);
            break;
        }
    }
    oma_ui_label_set_text_if_changed(key_label, name);
    oma_ui_label_set_text_if_changed(action_label,
                                     available ? action : "OFFLINE");
    oma_ui_obj_set_text_color_if_changed(
        action_label,
        available ? OMA_UI_COLOR_NIGHT_HEX : OMA_UI_COLOR_MUTED_HEX);
}

void oma_ui_component_set_pressed(lv_obj_t *hint, bool pressed)
{
    if(hint == NULL) {
        return;
    }

    lv_obj_set_style_translate_y(hint, pressed ? 2 : 0, 0);
    lv_obj_set_style_shadow_width(hint, pressed ? 0 : 2, 0);
}

void oma_ui_component_set_key_pressed(lv_obj_t *root,
                                      oma_ui_key_t key,
                                      bool pressed)
{
    const void *marker = oma_ui_key_marker(key);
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
