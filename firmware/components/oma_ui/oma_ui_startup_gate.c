#include "oma_ui_startup_gate.h"

#include <stddef.h>

void oma_ui_startup_gate_init(oma_ui_startup_gate_t *gate)
{
    if (gate != NULL) {
        atomic_init(&gate->state, OMA_UI_STARTING);
    }
}

bool oma_ui_startup_gate_complete(oma_ui_startup_gate_t *gate, bool success)
{
    uint_fast8_t expected = OMA_UI_STARTING;
    const uint_fast8_t desired = success ? OMA_UI_READY : OMA_UI_FAILED;

    return gate != NULL && atomic_compare_exchange_strong_explicit(
        &gate->state,
        &expected,
        desired,
        memory_order_release,
        memory_order_relaxed);
}

bool oma_ui_startup_gate_cancel(oma_ui_startup_gate_t *gate)
{
    uint_fast8_t expected = OMA_UI_STARTING;

    return gate != NULL && atomic_compare_exchange_strong_explicit(
        &gate->state,
        &expected,
        OMA_UI_CANCELLED,
        memory_order_release,
        memory_order_relaxed);
}

oma_ui_startup_state_t oma_ui_startup_gate_state(
    const oma_ui_startup_gate_t *gate
)
{
    return gate == NULL ? OMA_UI_FAILED :
        (oma_ui_startup_state_t)atomic_load_explicit(
            &gate->state, memory_order_acquire);
}
