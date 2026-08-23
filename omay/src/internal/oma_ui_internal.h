#ifndef OMA_UI_INTERNAL_H
#define OMA_UI_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "lvgl.h"
#include "oma_ui.h"
#include "oma_ui_theme.h"

#define OMA_UI_WIDTH 320
#define OMA_UI_HEIGHT 240

extern const lv_font_t oma_ui_font_id;

#define OMA_UI_SYMBOL_MOOD "\xEE\x80\x80"
#define OMA_UI_SYMBOL_FRIENDS "\xEE\x80\x81"

bool oma_ui_format_short_id(const uint8_t oma_id[OMA_UI_OMA_ID_BYTES],
                            bool expanded,
                            char *output,
                            size_t output_size);
bool oma_ui_short_ids_collide(
    const uint8_t first[OMA_UI_OMA_ID_BYTES],
    const uint8_t second[OMA_UI_OMA_ID_BYTES]);

lv_obj_t *oma_ui_component_create_hint(lv_obj_t *parent,
                                       const char *text,
                                       uint32_t accent_hex,
                                       bool focused,
                                       oma_ui_key_t key);
void oma_ui_component_set_pressed(lv_obj_t *hint, bool pressed);
void oma_ui_component_set_key_pressed(lv_obj_t *root,
                                      oma_ui_key_t key,
                                      bool pressed);
void oma_ui_label_set_text_if_changed(lv_obj_t *label, const char *text);
void oma_ui_image_set_src_if_changed(lv_obj_t *image, const void *source);
void oma_ui_obj_set_hidden(lv_obj_t *object, bool hidden);
void oma_ui_obj_set_text_color_if_changed(lv_obj_t *object,
                                          uint32_t color_hex);
const lv_image_dsc_t *oma_ui_asset_for_profile(oma_ui_profile_t profile,
                                                uint16_t size);

bool oma_ui_sanitize_model(const oma_ui_model_t *source,
                           oma_ui_model_t *sanitized);
bool oma_ui_models_equal(const oma_ui_model_t *first,
                         const oma_ui_model_t *second);

bool oma_screen_home_enter(lv_obj_t *root, const oma_ui_model_t *model);
void oma_screen_home_update(const oma_ui_model_t *model);
void oma_screen_home_leave(void);

bool oma_screen_peer_select_enter(lv_obj_t *root,
                                  const oma_ui_model_t *model);
void oma_screen_peer_select_update(const oma_ui_model_t *model);
void oma_screen_peer_select_leave(void);

bool oma_screen_outgoing_enter(lv_obj_t *root,
                               const oma_ui_model_t *model);
void oma_screen_outgoing_update(const oma_ui_model_t *model);
void oma_screen_outgoing_leave(void);

bool oma_screen_incoming_enter(lv_obj_t *root,
                               const oma_ui_model_t *model);
void oma_screen_incoming_update(const oma_ui_model_t *model);
void oma_screen_incoming_leave(void);

bool oma_screen_result_enter(lv_obj_t *root, const oma_ui_model_t *model);
void oma_screen_result_update(const oma_ui_model_t *model);
void oma_screen_result_leave(void);

bool oma_screen_world_event_enter(lv_obj_t *root,
                                  const oma_ui_model_t *model);
void oma_screen_world_event_update(const oma_ui_model_t *model);
void oma_screen_world_event_leave(void);

bool oma_screen_error_enter(lv_obj_t *root, const oma_ui_model_t *model);
void oma_screen_error_update(const oma_ui_model_t *model);
void oma_screen_error_leave(void);

#endif
