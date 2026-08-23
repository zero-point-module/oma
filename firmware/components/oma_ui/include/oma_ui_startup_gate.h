#ifndef OMA_UI_STARTUP_GATE_H
#define OMA_UI_STARTUP_GATE_H

#include <stdbool.h>
#include <stdatomic.h>
#include <stdint.h>

typedef enum {
    OMA_UI_STARTING = 0,
    OMA_UI_READY,
    OMA_UI_FAILED,
    OMA_UI_CANCELLED,
} oma_ui_startup_state_t;

typedef struct {
    atomic_uint_fast8_t state;
} oma_ui_startup_gate_t;

void oma_ui_startup_gate_init(oma_ui_startup_gate_t *gate);
bool oma_ui_startup_gate_complete(oma_ui_startup_gate_t *gate, bool success);
bool oma_ui_startup_gate_cancel(oma_ui_startup_gate_t *gate);
oma_ui_startup_state_t oma_ui_startup_gate_state(
    const oma_ui_startup_gate_t *gate
);

#endif
