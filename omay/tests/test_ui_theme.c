#include <stdio.h>
#include <stdlib.h>

#include "lvgl.h"
#include "oma_ui_theme.h"
#include "internal/oma_ui_internal.h"

static int color_equals(lv_color_t actual, uint32_t expected)
{
    return lv_color_to_u32(actual) == lv_color_to_u32(lv_color_hex(expected));
}

int main(void)
{
    lv_display_t *display;
    lv_obj_t *root;
    lv_obj_t *hint;
    int failed = 0;

    lv_init();
    display = lv_display_create(320, 240);
    root = lv_obj_create(NULL);
    oma_ui_theme_apply_root(root, false);

    if(OMA_UI_SPACE_MICRO != 4 || OMA_UI_SPACE_BASE != 8 ||
       OMA_UI_SAFE_INSET != 8 || OMA_UI_STAGE_TOP != 30 ||
       OMA_UI_STAGE_BOTTOM != 207 || OMA_UI_KEY_ZONE_TOP != 209 ||
       OMA_UI_KEY_ZONE_BOTTOM != 236 ||
       OMA_UI_FONT_DISPLAY != &lv_font_montserrat_20) {
        fprintf(stderr, "Night Signal geometry or display font token mismatch\n");
        failed = 1;
    }

    if(!color_equals(lv_obj_get_style_bg_color(root, 0),
                     OMA_UI_COLOR_VOID_HEX)) {
        fprintf(stderr, "root background token mismatch\n");
        failed = 1;
    }
    if(!oma_ui_theme_add_stars(root, false) ||
       lv_obj_get_child_count(root) != 7U) {
        fprintf(stderr, "bounded starfield was not created\n");
        failed = 1;
    }
    else {
        uint32_t index;
        for(index = 0U; index < lv_obj_get_child_count(root); ++index) {
            lv_obj_t *star = lv_obj_get_child(root, (int32_t)index);
            if(lv_obj_get_width(star) > 2 || lv_obj_get_height(star) > 2 ||
               lv_obj_has_flag(star, LV_OBJ_FLAG_SCROLLABLE)) {
                fprintf(stderr, "starfield primitive exceeds its bound\n");
                failed = 1;
            }
        }
    }

    hint = oma_ui_component_create_hint(root,
                                        "SELECT",
                                        OMA_UI_COLOR_GOLD_HEX,
                                        true,
                                        OMA_UI_KEY_SELECT);
    lv_obj_update_layout(root);
    if(hint == NULL || lv_obj_get_width(hint) < 44 ||
       lv_obj_get_height(hint) < 24) {
        fprintf(stderr, "hint target is missing or undersized\n");
        failed = 1;
    }
    if(lv_obj_get_style_border_width(hint, 0) != OMA_UI_FOCUS_WIDTH) {
        fprintf(stderr, "focused hint lacks persistent outline\n");
        failed = 1;
    }
    if(!color_equals(lv_obj_get_style_bg_color(hint, 0),
                     OMA_UI_COLOR_GOLD_HEX)) {
        fprintf(stderr, "focused hint lacks active fill\n");
        failed = 1;
    }

    oma_ui_component_set_pressed(hint, true);
    if(lv_obj_get_style_translate_y(hint, 0) != 2 ||
       lv_obj_get_style_shadow_width(hint, 0) != 0) {
        fprintf(stderr, "pressed hint does not visibly lose depth\n");
        failed = 1;
    }
    oma_ui_component_set_pressed(hint, false);
    if(lv_obj_get_style_translate_y(hint, 0) != 0 ||
       lv_obj_get_style_shadow_width(hint, 0) == 0) {
        fprintf(stderr, "released hint does not restore depth\n");
        failed = 1;
    }

    lv_obj_delete(root);
    lv_display_delete(display);
    lv_deinit();
    return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
