#ifndef OMA_SESSION_TRACKER_H
#define OMA_SESSION_TRACKER_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool initialized;
    bool connected;
    uint32_t generation;
} oma_session_tracker_t;

void oma_session_tracker_init(oma_session_tracker_t *tracker);

bool oma_session_tracker_update(
    oma_session_tracker_t *tracker,
    bool connected,
    uint32_t generation
);

#endif
