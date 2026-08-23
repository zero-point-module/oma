#include <stdint.h>
#include <stdio.h>

#include "oma_display_resources.h"

#define CHECK(condition, name) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "FAIL %s line=%d\n", name, __LINE__); \
            return 1; \
        } \
    } while (0)

typedef struct {
    oma_display_resource_t released[OMA_DISPLAY_RESOURCE_COUNT];
    uint8_t count;
} release_log_t;

static void record_release(oma_display_resource_t resource, void *context)
{
    release_log_t *log = context;
    log->released[log->count++] = resource;
}

int main(void)
{
    uint8_t prefix;

    for (prefix = 0U; prefix <= OMA_DISPLAY_RESOURCE_COUNT; ++prefix) {
        oma_display_resources_t resources;
        release_log_t log = {0};
        uint8_t index;

        oma_display_resources_init(&resources);
        for (index = 0U; index < prefix; ++index) {
            CHECK(oma_display_resources_acquire(
                      &resources, (oma_display_resource_t)index),
                  "acquire ordered resource");
        }
        oma_display_resources_unwind(&resources, record_release, &log);
        CHECK(log.count == prefix, "release every acquired resource");
        for (index = 0U; index < prefix; ++index) {
            CHECK(log.released[index] ==
                      (oma_display_resource_t)(prefix - index - 1U),
                  "release in reverse order");
        }
        CHECK(oma_display_resources_empty(&resources), "resources reusable");
        oma_display_resources_unwind(&resources, record_release, &log);
        CHECK(log.count == prefix, "second unwind is idempotent");
    }

    puts("PASS oma display resource unwind");
    return 0;
}
