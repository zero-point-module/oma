#ifndef OMA_UI_THEME_H
#define OMA_UI_THEME_H

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OMA_UI_COLOR_VOID_HEX 0x0D0720U
#define OMA_UI_COLOR_NIGHT_HEX 0x080414U
#define OMA_UI_COLOR_ERROR_BG_HEX 0x120612U
#define OMA_UI_COLOR_FAINT_HEX 0x241744U
#define OMA_UI_COLOR_MUTED_HEX 0x4B3A7AU
#define OMA_UI_COLOR_MID_HEX 0x8F7AD6U
#define OMA_UI_COLOR_BRIGHT_HEX 0xCDBFFFU
#define OMA_UI_COLOR_TEXT_HEX 0xE6DCFFU
#define OMA_UI_COLOR_GOLD_HEX 0xE8B74AU
#define OMA_UI_COLOR_ROSE_HEX 0xFF5C7AU
#define OMA_UI_COLOR_VIOLET_HEX 0x7A5CFFU
#define OMA_UI_COLOR_BUBBLE_HEX 0xE6DCFFU
#define OMA_UI_COLOR_BUBBLE_INK_HEX 0x1A1038U

#define OMA_UI_SCREEN_MARGIN 13
#define OMA_UI_FOCUS_WIDTH 2
#define OMA_UI_PRESS_RESPONSE_MS 100
#define OMA_UI_CONTROL_TRANSITION_MS 180
#define OMA_UI_PANEL_TRANSITION_MS 280

void oma_ui_theme_apply_root(lv_obj_t *root, bool error_surface);
bool oma_ui_theme_add_stars(lv_obj_t *root, bool error_surface);

#ifdef __cplusplus
}
#endif

#endif
