#include "oma_session_tracker.h"

#include <stddef.h>

void oma_session_tracker_init(oma_session_tracker_t *tracker)
{
    if (tracker != NULL) {
        tracker->initialized = false;
        tracker->connected = false;
        tracker->generation = 0U;
    }
}

bool oma_session_tracker_update(
    oma_session_tracker_t *tracker,
    bool connected,
    uint32_t generation
)
{
    bool changed;

    if (tracker == NULL) {
        return false;
    }
    if (!tracker->initialized) {
        tracker->initialized = true;
        tracker->connected = connected;
        tracker->generation = generation;
        return false;
    }

    changed = generation != tracker->generation ||
        (tracker->connected && !connected);
    tracker->connected = connected;
    tracker->generation = generation;
    return changed;
}
