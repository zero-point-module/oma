#include <stdio.h>

#include "oma_session_tracker.h"

#define CHECK(condition, name) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "FAIL %s line=%d\n", name, __LINE__); \
            return 1; \
        } \
    } while (0)

int main(void)
{
    oma_session_tracker_t tracker;

    oma_session_tracker_init(&tracker);
    CHECK(!oma_session_tracker_update(&tracker, false, 0U),
          "first observation is baseline");
    CHECK(!oma_session_tracker_update(&tracker, false, 0U),
          "unchanged disconnected session");
    CHECK(oma_session_tracker_update(&tracker, true, 1U),
          "first connection starts a session");
    CHECK(!oma_session_tracker_update(&tracker, true, 1U),
          "same live session");
    CHECK(oma_session_tracker_update(&tracker, true, 2U),
          "generation catches missed disconnect reconnect");
    CHECK(oma_session_tracker_update(&tracker, false, 2U),
          "falling connection edge");
    CHECK(!oma_session_tracker_update(&tracker, false, 2U),
          "same disconnected generation");
    puts("PASS oma session tracker");
    return 0;
}
