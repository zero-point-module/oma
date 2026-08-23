#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "internal/oma_ui_internal.h"

static int expect_text(const char *actual, const char *expected)
{
    if(strcmp(actual, expected) != 0) {
        fprintf(stderr, "expected '%s', got '%s'\n", expected, actual);
        return 1;
    }
    return 0;
}

static bool tree_has_text(lv_obj_t *object, const char *text)
{
    uint32_t index;
    if(lv_obj_check_type(object, &lv_label_class) &&
       strcmp(lv_label_get_text(object), text) == 0) {
        return true;
    }
    for(index = 0U; index < lv_obj_get_child_count(object); ++index) {
        if(tree_has_text(lv_obj_get_child(object, (int32_t)index), text)) {
            return true;
        }
    }
    return false;
}

int main(void)
{
    const uint8_t first[OMA_UI_OMA_ID_BYTES] = {
        0xA1, 0xB2, 0xC3, 0xD4, 0x01, 0x02, 0x03, 0x04,
        0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0xC3, 0xD4,
    };
    const uint8_t collision[OMA_UI_OMA_ID_BYTES] = {
        0xA1, 0xB2, 0xEE, 0xFF, 0x10, 0x11, 0x12, 0x13,
        0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0xC3, 0xD4,
    };
    const uint8_t distinct[OMA_UI_OMA_ID_BYTES] = {
        0xA1, 0xB3, 0xEE, 0xFF, 0x10, 0x11, 0x12, 0x13,
        0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0xC3, 0xD4,
    };
    char output[32];
    int failed = 0;

    if(!oma_ui_format_short_id(first, false, output, sizeof(output))) {
        fprintf(stderr, "short formatting failed\n");
        return EXIT_FAILURE;
    }
    failed |= expect_text(output, "A1B2…C3D4");

    if(!oma_ui_format_short_id(first, true, output, sizeof(output))) {
        fprintf(stderr, "expanded formatting failed\n");
        return EXIT_FAILURE;
    }
    failed |= expect_text(output, "A1B2C3D4…090AC3D4");

    if(!oma_ui_short_ids_collide(first, collision)) {
        fprintf(stderr, "expected visible collision\n");
        failed = 1;
    }
    if(oma_ui_short_ids_collide(first, distinct)) {
        fprintf(stderr, "unexpected visible collision\n");
        failed = 1;
    }
    if(oma_ui_format_short_id(first, false, output, 8U)) {
        fprintf(stderr, "undersized output buffer was accepted\n");
        failed = 1;
    }

    {
        lv_font_glyph_dsc_t glyph;
        if(!lv_font_get_glyph_dsc(&oma_ui_font_id, &glyph, 0x2026U, 'C') ||
           glyph.box_w == 0U || glyph.box_h == 0U ||
           !lv_font_get_glyph_dsc(&oma_ui_font_id, &glyph, 0xE000U, '7') ||
           !lv_font_get_glyph_dsc(&oma_ui_font_id, &glyph, 0xE001U, '1') ||
           !lv_font_get_glyph_dsc(&oma_ui_font_id, &glyph, 'A', '1') ||
           !lv_font_get_glyph_dsc(&oma_ui_font_stats, &glyph, 0xE000U, '7') ||
           !lv_font_get_glyph_dsc(&oma_ui_font_stats, &glyph, '7', '1') ||
           oma_ui_font_stats.line_height < 16) {
            fprintf(stderr, "ID/stat font lacks custom glyph or Montserrat fallback\n");
            failed = 1;
        }
    }

    {
        static const oma_ui_profile_t profiles[] = {
            OMA_UI_PROFILE_BUNNY,
            OMA_UI_PROFILE_CARPINCHO,
            OMA_UI_PROFILE_DWARF,
            OMA_UI_PROFILE_SAPO,
        };
        static const uint16_t sizes[] = {128U, 64U, 32U, 16U};
        size_t profile_index;
        size_t size_index;

        for(profile_index = 0U;
            profile_index < sizeof(profiles) / sizeof(profiles[0]);
            ++profile_index) {
            for(size_index = 0U;
                size_index < sizeof(sizes) / sizeof(sizes[0]);
                ++size_index) {
                const lv_image_dsc_t *asset = oma_ui_asset_for_profile(
                    profiles[profile_index], sizes[size_index]);
                if(asset == NULL || asset->header.w != sizes[size_index] ||
                   asset->header.h != sizes[size_index]) {
                    fprintf(stderr, "missing profile asset\n");
                    failed = 1;
                }
            }
        }
        if(oma_ui_asset_for_profile(OMA_UI_PROFILE_UNKNOWN, 64U) != NULL ||
           oma_ui_asset_for_profile(OMA_UI_PROFILE_BUNNY, 48U) != NULL) {
            fprintf(stderr, "invalid profile asset lookup succeeded\n");
            failed = 1;
        }
    }

    {
        lv_display_t *display;
        lv_obj_t *root;
        lv_obj_t *hint;
        const void *select_marker;
        const void *cancel_marker;

        lv_init();
        display = lv_display_create(320, 240);
        root = lv_obj_create(NULL);
        select_marker = oma_ui_key_marker(OMA_UI_KEY_SELECT);
        cancel_marker = oma_ui_key_marker(OMA_UI_KEY_CANCEL);
        hint = oma_ui_component_create_hint(
            root, "SELECT / ACCEPT", OMA_UI_COLOR_GOLD_HEX, true,
            OMA_UI_KEY_SELECT);
        lv_obj_update_layout(root);
        if(display == NULL || root == NULL || hint == NULL ||
           select_marker == NULL || cancel_marker == NULL ||
           select_marker == cancel_marker ||
           lv_obj_get_user_data(hint) != select_marker ||
           lv_obj_get_width(hint) != 120 || lv_obj_get_height(hint) != 26 ||
           !tree_has_text(hint, "SELECT") || !tree_has_text(hint, "ACCEPT") ||
           tree_has_text(hint, "SELECT / ACCEPT")) {
            fprintf(stderr, "Night Signal physical key legend contract failed\n");
            failed = 1;
        }
        oma_ui_component_set_hint_available(hint, false, "ACCEPT");
        if(lv_obj_has_flag(hint, LV_OBJ_FLAG_HIDDEN) ||
           !tree_has_text(hint, "SELECT") || !tree_has_text(hint, "OFFLINE")) {
            fprintf(stderr, "disabled key legend was not stable/fail-closed\n");
            failed = 1;
        }
        oma_ui_component_set_hint_available(hint, true, "ACCEPT");
        if(!tree_has_text(hint, "SELECT") || !tree_has_text(hint, "ACCEPT")) {
            fprintf(stderr, "enabled key legend did not restore action\n");
            failed = 1;
        }
        {
            oma_ui_sigil_t sigil = {0};
            oma_ui_weather_t weather = {0};
            lv_point_precise_t saved[5];
            const uint32_t before = lv_obj_get_child_count(root);
            if(!oma_ui_sigil_create(root, &sigil, 10, 10,
                                    OMA_UI_COLOR_GOLD_HEX) ||
               lv_obj_get_child_count(root) != before + 6U) {
                fprintf(stderr, "Signal Sigil object contract failed\n");
                failed = 1;
            }
            oma_ui_sigil_update(&sigil, first);
            memcpy(saved, sigil.points, sizeof(saved));
            oma_ui_sigil_update(&sigil, first);
            if(memcmp(saved, sigil.points, sizeof(saved)) != 0) {
                fprintf(stderr, "Signal Sigil is not deterministic\n");
                failed = 1;
            }
            oma_ui_sigil_update(&sigil, distinct);
            if(memcmp(saved, sigil.points, sizeof(saved)) == 0) {
                fprintf(stderr, "Signal Sigil ignores identity changes\n");
                failed = 1;
            }
            if(!oma_ui_weather_create(root, &weather, 30, 60) ||
               lv_obj_get_child_count(root) != before + 10U) {
                fprintf(stderr, "Mood Weather object contract failed\n");
                failed = 1;
            }
            oma_ui_weather_update(&weather, 72U, 61U);
            lv_obj_update_layout(root);
            if(lv_obj_get_width(weather.halo) != 64 ||
               lv_obj_get_height(weather.halo) != 64 ||
               lv_obj_has_flag(weather.rays[0], LV_OBJ_FLAG_HIDDEN) ||
               lv_obj_has_flag(weather.rays[1], LV_OBJ_FLAG_HIDDEN) ||
               !lv_obj_has_flag(weather.rays[2], LV_OBJ_FLAG_HIDDEN)) {
                fprintf(stderr, "Mood Weather bounded state is incorrect\n");
                failed = 1;
            }
        }
        lv_obj_delete(root);
        lv_display_delete(display);
        lv_deinit();
    }

    return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
