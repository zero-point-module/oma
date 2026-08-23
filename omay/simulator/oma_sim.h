#ifndef OMA_SIM_H
#define OMA_SIM_H

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"
#include "oma_ui_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*oma_sim_key_callback_t)(oma_ui_key_t key,
                                       bool pressed,
                                       void *context);

lv_display_t *oma_sim_display_init(void);
void oma_sim_display_deinit(lv_display_t *display);

bool oma_sim_input_init(oma_sim_key_callback_t callback, void *context);
void oma_sim_input_deinit(void);

bool oma_sim_model_for_scene(const char *scene_name, oma_ui_model_t *model);
bool oma_sim_capture_png(lv_display_t *display, const char *path);

bool oma_sim_metrics_begin(lv_display_t *display);
void oma_sim_metrics_record_handler(uint32_t duration_us);
void oma_sim_metrics_record_input_response(uint32_t duration_us);
void oma_sim_metrics_set_frame(uint32_t frame);
void oma_sim_metrics_mark_warm(void);
void oma_sim_metrics_mark_scene_exit(void);
void oma_sim_metrics_snapshot_objects(lv_obj_t *root);
void oma_sim_metrics_finish(void);
bool oma_sim_metrics_write(const char *path);

#ifdef __cplusplus
}
#endif

#endif
