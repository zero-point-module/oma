#include <stdio.h>

#include "oma_ui_startup_gate.h"

#define CHECK(condition, name) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "FAIL %s line=%d\n", name, __LINE__); \
            return 1; \
        } \
    } while (0)

int main(void)
{
    oma_ui_startup_gate_t gate;

    oma_ui_startup_gate_init(&gate);
    CHECK(oma_ui_startup_gate_state(&gate) == OMA_UI_STARTING,
          "startup begins pending");
    CHECK(oma_ui_startup_gate_complete(&gate, true),
          "worker can publish ready before timeout");
    CHECK(oma_ui_startup_gate_state(&gate) == OMA_UI_READY,
          "ready state visible");
    CHECK(!oma_ui_startup_gate_cancel(&gate),
          "ready task cannot be cancelled as startup");

    oma_ui_startup_gate_init(&gate);
    CHECK(oma_ui_startup_gate_cancel(&gate), "timeout cancels startup");
    CHECK(oma_ui_startup_gate_state(&gate) == OMA_UI_CANCELLED,
          "cancel state visible");
    CHECK(!oma_ui_startup_gate_complete(&gate, true),
          "late worker cannot publish ready");
    CHECK(oma_ui_startup_gate_state(&gate) == OMA_UI_CANCELLED,
          "late completion preserves cancel");

    oma_ui_startup_gate_init(&gate);
    CHECK(oma_ui_startup_gate_complete(&gate, false),
          "worker can publish failure");
    CHECK(oma_ui_startup_gate_state(&gate) == OMA_UI_FAILED,
          "failure state visible");

    puts("PASS oma UI startup gate");
    return 0;
}
