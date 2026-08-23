#include "oma_display_resources.h"

#include <stddef.h>

void oma_display_resources_init(oma_display_resources_t *resources)
{
    if (resources != NULL) {
        resources->acquired = 0U;
    }
}

bool oma_display_resources_acquire(
    oma_display_resources_t *resources,
    oma_display_resource_t resource
)
{
    uint32_t mask;

    if (resources == NULL || resource >= OMA_DISPLAY_RESOURCE_COUNT) {
        return false;
    }
    mask = 1UL << (uint8_t)resource;
    if ((resources->acquired & mask) != 0U) {
        return false;
    }
    resources->acquired |= mask;
    return true;
}

void oma_display_resources_unwind(
    oma_display_resources_t *resources,
    oma_display_release_t release,
    void *context
)
{
    uint8_t index;

    if (resources == NULL) {
        return;
    }
    for (index = OMA_DISPLAY_RESOURCE_COUNT; index > 0U; --index) {
        const oma_display_resource_t resource =
            (oma_display_resource_t)(index - 1U);
        const uint32_t mask = 1UL << (uint8_t)resource;

        if ((resources->acquired & mask) != 0U) {
            resources->acquired &= ~mask;
            if (release != NULL) {
                release(resource, context);
            }
        }
    }
}

bool oma_display_resources_empty(const oma_display_resources_t *resources)
{
    return resources != NULL && resources->acquired == 0U;
}
