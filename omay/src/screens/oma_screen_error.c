#include "internal/oma_ui_internal.h"

#include <stdio.h>

typedef struct {
    lv_obj_t *rupture[5];
    lv_obj_t *shards[3];
    lv_obj_t *eyebrow;
    lv_obj_t *title;
    lv_obj_t *code_caption;
    lv_obj_t *code;
    lv_obj_t *name;
    lv_obj_t *rule;
    lv_obj_t *instruction;
    lv_obj_t *fault;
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

static lv_obj_t *block_create(lv_obj_t *root, int32_t x, int32_t y,
                              int32_t width, int32_t height,
                              uint32_t color)
{
    lv_obj_t *block = lv_obj_create(root);
    if(block != NULL) {
        lv_obj_remove_style_all(block);
        lv_obj_clear_flag(block, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_pos(block, x, y);
        lv_obj_set_size(block, width, height);
        lv_obj_set_style_bg_color(block, lv_color_hex(color), 0);
        lv_obj_set_style_bg_opa(block, LV_OPA_COVER, 0);
    }
    return block;
}

bool oma_screen_error_enter(lv_obj_t *root, const oma_ui_model_t *model)
{
    static const int16_t rupture_x[5] = {28, 21, 34, 17, 27};
    static const int16_t rupture_w[5] = {36, 43, 34, 48, 34};
    static const int16_t shard_y[3] = {52, 132, 187};
    unsigned index;
    if(root == NULL || model == NULL || screen.title != NULL) return false;

    for(index = 0U; index < 5U; ++index) {
        screen.rupture[index] = block_create(root, rupture_x[index],
                                             (int32_t)index * 48,
                                             rupture_w[index], 49,
                                             index % 2U == 0U ?
                                             0x7C1736U : 0x9D1E46U);
    }
    for(index = 0U; index < 3U; ++index) {
        screen.shards[index] = block_create(root, 78, shard_y[index],
                                            8, 6, OMA_UI_COLOR_ROSE_HEX);
    }
    screen.eyebrow = label_create(root, &lv_font_montserrat_10,
                                  OMA_UI_COLOR_ROSE_HEX,
                                  "PROTOCOL");
    screen.title = label_create(root, &lv_font_montserrat_16,
                                OMA_UI_COLOR_TEXT_HEX, "Signal fault");
    screen.code_caption = label_create(root, &lv_font_montserrat_10,
                                       OMA_UI_COLOR_MID_HEX, "EXACT CODE");
    screen.code = label_create(root, &lv_font_montserrat_20,
                               OMA_UI_COLOR_ROSE_HEX, "");
    screen.name = label_create(root, &lv_font_montserrat_16,
                               OMA_UI_COLOR_TEXT_HEX, "");
    screen.rule = block_create(root, 103, 141, 140, 2,
                               OMA_UI_COLOR_ROSE_HEX);
    screen.instruction = label_create(root, &lv_font_montserrat_10,
                                      OMA_UI_COLOR_MID_HEX,
                                      "signal rejected");
    screen.fault = label_create(root, &lv_font_montserrat_10,
                                OMA_UI_COLOR_ROSE_HEX, "FAULT");
    screen.hint = oma_ui_component_create_hint(root, "CANCEL / Dismiss",
                                                OMA_UI_COLOR_ROSE_HEX, false,
                                                OMA_UI_KEY_CANCEL);
    if(screen.eyebrow == NULL || screen.title == NULL ||
       screen.code_caption == NULL || screen.code == NULL ||
       screen.name == NULL || screen.rule == NULL ||
       screen.instruction == NULL || screen.fault == NULL ||
       screen.hint == NULL) {
        screen = (error_screen_t){0};
        lv_obj_clean(root);
        return false;
    }
    for(index = 0U; index < 5U; ++index) {
        if(screen.rupture[index] == NULL) {
            screen = (error_screen_t){0};
            lv_obj_clean(root);
            return false;
        }
    }
    for(index = 0U; index < 3U; ++index) {
        if(screen.shards[index] == NULL) {
            screen = (error_screen_t){0};
            lv_obj_clean(root);
            return false;
        }
    }
    lv_obj_set_pos(screen.eyebrow, 103, 7);
    lv_obj_set_size(screen.eyebrow, 92, 11);
    lv_obj_set_pos(screen.title, 103, 20);
    lv_obj_set_size(screen.title, 92, 24);
    lv_obj_set_pos(screen.code_caption, 103, 67);
    lv_obj_set_pos(screen.code, 103, 82);
    lv_obj_set_size(screen.code, 140, 25);
    lv_obj_set_pos(screen.name, 103, 116);
    lv_obj_set_size(screen.name, 140, 18);
    lv_obj_set_pos(screen.instruction, 103, 151);
    lv_obj_set_pos(screen.fault, 254, 111);
    lv_obj_set_pos(screen.hint, 187, 210);
    lv_obj_set_size(screen.hint, 126, 26);
    oma_screen_error_update(model);
    return true;
}

void oma_screen_error_update(const oma_ui_model_t *model)
{
    const char *name;
    char code[7];
    if(model == NULL || screen.title == NULL) return;
    if(model->world_sequence_gap) name = "SEQUENCE GAP";
    else if(model->protocol_error_code >= 1U &&
            model->protocol_error_code <= 16U) {
        name = error_names[model->protocol_error_code];
    }
    else name = error_names[0];
    (void)snprintf(code, sizeof(code), "0x%04X",
                   (unsigned)model->protocol_error_code);
    oma_ui_label_set_text_if_changed(screen.title, "Signal fault");
    oma_ui_label_set_text_if_changed(screen.name, name);
    oma_ui_label_set_text_if_changed(screen.code, code);
    oma_ui_label_set_text_if_changed(screen.instruction, "signal rejected");
}

void oma_screen_error_leave(void)
{
    screen = (error_screen_t){0};
}
