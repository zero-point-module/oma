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
           !lv_font_get_glyph_dsc(&oma_ui_font_id, &glyph, 'A', '1')) {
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

    return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
