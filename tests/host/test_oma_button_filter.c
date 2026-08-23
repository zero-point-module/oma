#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "oma_button_filter.h"

#define CHECK(condition, name) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "FAIL %s line=%d\n", name, __LINE__); \
            return 1; \
        } \
    } while (0)

static int test_requires_two_equal_samples_before_press(void)
{
    oma_button_filter_t filter;
    oma_button_edge_t edges[OMA_BUTTON_COUNT];
    size_t count = 0U;

    oma_button_filter_init(&filter, 0x3fU);
    CHECK(!oma_button_filter_sample(&filter, 0x3eU, edges, OMA_BUTTON_COUNT, &count),
          "first low sample is not stable");
    CHECK(count == 0U, "first low sample emits no edge");
    CHECK(oma_button_filter_sample(&filter, 0x3eU, edges, OMA_BUTTON_COUNT, &count),
          "second low sample commits");
    CHECK(count == 1U && edges[0].button == OMA_BUTTON_UP && edges[0].pressed,
          "up press edge");
    return 0;
}

static int test_bounce_back_to_stable_emits_nothing(void)
{
    oma_button_filter_t filter;
    oma_button_edge_t edges[OMA_BUTTON_COUNT];
    size_t count = 0U;

    oma_button_filter_init(&filter, 0x3fU);
    CHECK(!oma_button_filter_sample(&filter, 0x2fU, edges, OMA_BUTTON_COUNT, &count),
          "candidate cancel press");
    CHECK(!oma_button_filter_sample(&filter, 0x3fU, edges, OMA_BUTTON_COUNT, &count),
          "bounce returns to stable");
    CHECK(count == 0U && oma_button_filter_stable_bits(&filter) == 0x3fU,
          "bounce emits no edge");
    return 0;
}

static int test_hold_emits_once_and_release_emits_once(void)
{
    oma_button_filter_t filter;
    oma_button_edge_t edges[OMA_BUTTON_COUNT];
    size_t count = 0U;

    oma_button_filter_init(&filter, 0x1fU);
    CHECK(!oma_button_filter_sample(&filter, 0x1fU, edges, OMA_BUTTON_COUNT, &count),
          "hold emits no edge");
    CHECK(count == 0U, "hold count");
    CHECK(!oma_button_filter_sample(&filter, 0x3fU, edges, OMA_BUTTON_COUNT, &count),
          "first release sample");
    CHECK(oma_button_filter_sample(&filter, 0x3fU, edges, OMA_BUTTON_COUNT, &count),
          "second release commits");
    CHECK(count == 1U && edges[0].button == OMA_BUTTON_CANCEL && !edges[0].pressed,
          "cancel release edge");
    CHECK(!oma_button_filter_sample(&filter, 0x3fU, edges, OMA_BUTTON_COUNT, &count),
          "released hold emits no edge");
    return 0;
}

static int test_maps_all_six_active_low_buttons(void)
{
    oma_button_filter_t filter;
    oma_button_edge_t edges[OMA_BUTTON_COUNT];
    size_t count = 0U;
    size_t index;

    oma_button_filter_init(&filter, 0x3fU);
    CHECK(!oma_button_filter_sample(&filter, 0x00U, edges, OMA_BUTTON_COUNT, &count),
          "first all-buttons sample");
    CHECK(oma_button_filter_sample(&filter, 0x00U, edges, OMA_BUTTON_COUNT, &count),
          "second all-buttons sample");
    CHECK(count == OMA_BUTTON_COUNT, "all six edges emitted");
    for (index = 0U; index < OMA_BUTTON_COUNT; ++index) {
        CHECK(edges[index].button == (oma_button_t)index && edges[index].pressed,
              "button ordering and polarity");
    }
    return 0;
}

static int test_rejects_short_edge_buffer_without_state_change(void)
{
    oma_button_filter_t filter;
    oma_button_edge_t edges[1];
    size_t count = 0U;

    oma_button_filter_init(&filter, 0x3fU);
    CHECK(!oma_button_filter_sample(&filter, 0x00U, edges, 1U, &count),
          "first multi-edge sample");
    CHECK(!oma_button_filter_sample(&filter, 0x00U, edges, 1U, &count),
          "short buffer rejects commit");
    CHECK(count == 0U && oma_button_filter_stable_bits(&filter) == 0x3fU,
          "short buffer preserves stable state");
    return 0;
}

int main(void)
{
    if (test_requires_two_equal_samples_before_press() != 0 ||
        test_bounce_back_to_stable_emits_nothing() != 0 ||
        test_hold_emits_once_and_release_emits_once() != 0 ||
        test_maps_all_six_active_low_buttons() != 0 ||
        test_rejects_short_edge_buffer_without_state_change() != 0) {
        return 1;
    }
    puts("PASS oma button filter");
    return 0;
}
