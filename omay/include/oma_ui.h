#ifndef OMA_UI_H
#define OMA_UI_H

#include <stdbool.h>

#include "oma_ui_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*oma_ui_intent_callback_t)(oma_ui_intent_t intent,
                                         void *context);

bool oma_ui_init(oma_ui_intent_callback_t callback, void *context);
void oma_ui_render(const oma_ui_model_t *model);
void oma_ui_handle_key(oma_ui_key_t key, bool pressed);
void oma_ui_deinit(void);

#ifdef __cplusplus
}
#endif

#endif
