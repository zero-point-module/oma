#include "internal/oma_ui_internal.h"

#include <stdio.h>

typedef struct {
    lv_obj_t *title;
    lv_obj_t *panel;
    lv_obj_t *stripe;
    lv_obj_t *name;
    lv_obj_t *code;
    lv_obj_t *instruction;
    lv_obj_t *hint;
} error_screen_t;

static error_screen_t screen;

static const char *const error_names[] = {
    "UNKNOWN ERROR",
    "UNSUPPORTED VERSION",
    "UNKNOWN MESSAGE TYPE",
    "INVALID FLAGS",
    "INVALID LENGTH",
    "INVALID CRC",
    "INVALID SOURCE",
    "INVALID DESTINATION",
    "FRAGMENT ORDER",
    "FRAGMENT TIMEOUT",
    "QUEUE FULL",
    "DESTINATION UNAVAILABLE",
    "SEQUENCE GAP",
    "INVALID STATE",
    "INTERACTION TIMEOUT",
    "MALFORMED PAYLOAD",
    "INTERNAL ERROR"
};

static lv_obj_t *label_create(lv_obj_t *parent, const lv_font_t *font,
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

bool oma_screen_error_enter(lv_obj_t *root, const oma_ui_model_t *model)
{
    if(root == NULL || model == NULL || screen.panel != NULL) return false;
    screen.title = label_create(root, &lv_font_montserrat_16,
                                OMA_UI_COLOR_ROSE_HEX);
    screen.panel = lv_obj_create(root);
    screen.stripe = lv_obj_create(screen.panel);
    screen.name = label_create(screen.panel, &lv_font_montserrat_12,
                               OMA_UI_COLOR_TEXT_HEX);
    screen.code = label_create(screen.panel, &lv_font_montserrat_12,
                               OMA_UI_COLOR_TEXT_HEX);
    screen.instruction = label_create(screen.panel, &lv_font_montserrat_12,
                                      OMA_UI_COLOR_ROSE_HEX);
    screen.hint = oma_ui_component_create_hint(root, "CANCEL / DISMISS",
                                                OMA_UI_COLOR_GOLD_HEX, true,
                                                OMA_UI_KEY_CANCEL);
    if(screen.title == NULL || screen.panel == NULL || screen.stripe == NULL ||
       screen.name == NULL || screen.code == NULL ||
       screen.instruction == NULL || screen.hint == NULL) {
        screen = (error_screen_t){0};
        lv_obj_clean(root);
        return false;
    }
    lv_obj_set_pos(screen.title, 13, 10);
    lv_obj_set_size(screen.title, 294, 19);
    lv_obj_set_pos(screen.panel, 34, 46);
    lv_obj_set_size(screen.panel, 252, 139);
    lv_obj_clear_flag(screen.panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(screen.panel, 0, 0);
    lv_obj_set_style_bg_color(screen.panel, lv_color_hex(0x1A1038U), 0);
    lv_obj_set_style_bg_opa(screen.panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(screen.panel,
                                  lv_color_hex(OMA_UI_COLOR_ROSE_HEX), 0);
    lv_obj_set_style_border_width(screen.panel, 2, 0);
    lv_obj_set_pos(screen.stripe, -2, -2);
    lv_obj_set_size(screen.stripe, 22, 139);
    lv_obj_set_style_radius(screen.stripe, 0, 0);
    lv_obj_set_style_border_width(screen.stripe, 0, 0);
    lv_obj_set_style_bg_color(screen.stripe,
                              lv_color_hex(OMA_UI_COLOR_ROSE_HEX), 0);
    lv_obj_set_style_bg_opa(screen.stripe, LV_OPA_COVER, 0);
    lv_obj_set_pos(screen.name, 22, 40);
    lv_obj_set_width(screen.name, 224);
    lv_obj_set_style_text_align(screen.name, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(screen.code, 22, 60);
    lv_obj_set_width(screen.code, 224);
    lv_obj_set_style_text_align(screen.code, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(screen.instruction, 22, 73);
    lv_obj_set_width(screen.instruction, 224);
    lv_obj_set_style_text_align(screen.instruction, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(screen.instruction, "CANCEL / DISMISS");
    lv_obj_set_pos(screen.hint, 149, 212);
    lv_obj_set_size(screen.hint, 163, 22);
    oma_screen_error_update(model);
    return true;
}

void oma_screen_error_update(const oma_ui_model_t *model)
{
    const char *name;
    char code[7];
    char title[48];

    if(model == NULL || screen.panel == NULL) return;
    if(model->world_sequence_gap) name = "SEQUENCE GAP";
    else if(model->protocol_error_code >= 1U &&
            model->protocol_error_code <= 16U) {
        name = error_names[model->protocol_error_code];
    }
    else name = error_names[0];
    (void)snprintf(code, sizeof(code), "0x%04X",
                   (unsigned)model->protocol_error_code);
    (void)snprintf(title, sizeof(title), "%s %s", name, code);
    oma_ui_label_set_text_if_changed(screen.title, title);
    oma_ui_label_set_text_if_changed(screen.name, name);
    oma_ui_label_set_text_if_changed(screen.code, code);
    oma_ui_label_set_text_if_changed(screen.instruction, "CANCEL / DISMISS");
}

void oma_screen_error_leave(void)
{
    screen = (error_screen_t){0};
}
