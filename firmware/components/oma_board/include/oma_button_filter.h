#ifndef OMA_BUTTON_FILTER_H
#define OMA_BUTTON_FILTER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define OMA_BUTTON_COUNT 6U
#define OMA_BUTTON_MASK 0x3fU
#define OMA_BUTTON_STABLE_SAMPLES 2U

typedef enum {
    OMA_BUTTON_UP = 0,
    OMA_BUTTON_LEFT,
    OMA_BUTTON_RIGHT,
    OMA_BUTTON_DOWN,
    OMA_BUTTON_SELECT,
    OMA_BUTTON_CANCEL,
} oma_button_t;

typedef struct {
    oma_button_t button;
    bool pressed;
} oma_button_edge_t;

typedef struct {
    uint8_t stable_bits;
    uint8_t candidate_bits;
    uint8_t candidate_samples;
} oma_button_filter_t;

void oma_button_filter_init(oma_button_filter_t *filter, uint8_t initial_bits);

bool oma_button_filter_sample(
    oma_button_filter_t *filter,
    uint8_t raw_bits,
    oma_button_edge_t *edges,
    size_t edge_capacity,
    size_t *edge_count
);

uint8_t oma_button_filter_stable_bits(const oma_button_filter_t *filter);

#endif
