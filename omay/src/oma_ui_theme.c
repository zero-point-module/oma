#include "oma_ui_theme.h"

void oma_ui_theme_apply_root(lv_obj_t *root, bool error_surface)
{
    if(root == NULL) {
        return;
    }

    lv_obj_remove_style_all(root);
    lv_obj_set_size(root, 320, 240);
    lv_obj_clear_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(
        root,
        lv_color_hex(error_surface ? OMA_UI_COLOR_ERROR_BG_HEX
                                   : OMA_UI_COLOR_VOID_HEX),
        0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
}

bool oma_ui_theme_add_stars(lv_obj_t *root, bool error_surface)
{
    static const struct {
        int16_t x;
        int16_t y;
        int16_t size;
    } stars[] = {
        {18, 35, 1},
        {299, 31, 1},
        {286, 68, 2},
        {20, 190, 1},
        {301, 190, 2},
        {78, 200, 1},
        {244, 34, 1},
    };
    uint32_t index;

    if(root == NULL) {
        return false;
    }
    for(index = 0U; index < sizeof(stars) / sizeof(stars[0]); ++index) {
        lv_obj_t *star = lv_obj_create(root);
        uint32_t color;
        if(star == NULL) {
            return false;
        }
        color = error_surface ? OMA_UI_COLOR_ROSE_HEX :
                (index % 3U == 0U ? OMA_UI_COLOR_GOLD_HEX :
                                    OMA_UI_COLOR_BRIGHT_HEX);
        lv_obj_remove_style_all(star);
        lv_obj_clear_flag(star, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(star, stars[index].size, stars[index].size);
        lv_obj_set_pos(star, stars[index].x, stars[index].y);
        lv_obj_set_style_radius(star, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(star, lv_color_hex(color), 0);
        lv_obj_set_style_bg_opa(star,
                                stars[index].size == 2 ? LV_OPA_40 : LV_OPA_30,
                                0);
    }
    return true;
}
