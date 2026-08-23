#include "oma_button_filter.h"

void oma_button_filter_init(oma_button_filter_t *filter, uint8_t initial_bits)
{
    if (filter == NULL) {
        return;
    }
    filter->stable_bits = initial_bits & OMA_BUTTON_MASK;
    filter->candidate_bits = filter->stable_bits;
    filter->candidate_samples = 0U;
}

bool oma_button_filter_sample(
    oma_button_filter_t *filter,
    uint8_t raw_bits,
    oma_button_edge_t *edges,
    size_t edge_capacity,
    size_t *edge_count
)
{
    uint8_t changed_bits;
    size_t required = 0U;
    size_t index;

    if (edge_count != NULL) {
        *edge_count = 0U;
    }
    if (filter == NULL || edges == NULL || edge_count == NULL) {
        return false;
    }

    raw_bits &= OMA_BUTTON_MASK;
    if (raw_bits == filter->stable_bits) {
        filter->candidate_bits = raw_bits;
        filter->candidate_samples = 0U;
        return false;
    }
    if (filter->candidate_samples == 0U || raw_bits != filter->candidate_bits) {
        filter->candidate_bits = raw_bits;
        filter->candidate_samples = 1U;
        return false;
    }
    if (filter->candidate_samples < OMA_BUTTON_STABLE_SAMPLES) {
        ++filter->candidate_samples;
    }
    if (filter->candidate_samples < OMA_BUTTON_STABLE_SAMPLES) {
        return false;
    }

    changed_bits = filter->stable_bits ^ filter->candidate_bits;
    for (index = 0U; index < OMA_BUTTON_COUNT; ++index) {
        if ((changed_bits & (1U << index)) != 0U) {
            ++required;
        }
    }
    if (required > edge_capacity) {
        return false;
    }

    required = 0U;
    for (index = 0U; index < OMA_BUTTON_COUNT; ++index) {
        const uint8_t mask = (uint8_t)(1U << index);
        if ((changed_bits & mask) != 0U) {
            edges[required].button = (oma_button_t)index;
            edges[required].pressed = (filter->candidate_bits & mask) == 0U;
            ++required;
        }
    }
    filter->stable_bits = filter->candidate_bits;
    filter->candidate_samples = 0U;
    *edge_count = required;
    return required > 0U;
}

uint8_t oma_button_filter_stable_bits(const oma_button_filter_t *filter)
{
    return filter == NULL ? 0U : filter->stable_bits;
}
