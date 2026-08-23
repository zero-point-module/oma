#ifndef OMA_DISPLAY_RESOURCES_H
#define OMA_DISPLAY_RESOURCES_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    OMA_DISPLAY_RESOURCE_SPI = 0,
    OMA_DISPLAY_RESOURCE_PANEL_IO,
    OMA_DISPLAY_RESOURCE_BUFFER_FIRST,
    OMA_DISPLAY_RESOURCE_BUFFER_SECOND,
    OMA_DISPLAY_RESOURCE_DISPLAY,
    OMA_DISPLAY_RESOURCE_COUNT,
} oma_display_resource_t;

typedef struct {
    uint32_t acquired;
} oma_display_resources_t;

typedef void (*oma_display_release_t)(
    oma_display_resource_t resource,
    void *context
);

void oma_display_resources_init(oma_display_resources_t *resources);
bool oma_display_resources_acquire(
    oma_display_resources_t *resources,
    oma_display_resource_t resource
);
void oma_display_resources_unwind(
    oma_display_resources_t *resources,
    oma_display_release_t release,
    void *context
);
bool oma_display_resources_empty(const oma_display_resources_t *resources);

#endif
