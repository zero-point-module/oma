#include "oma_sim.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OMA_SIM_MAX_HANDLER_SAMPLES 65536U

typedef struct {
    bool active;
    bool warm;
    uint32_t samples[OMA_SIM_MAX_HANDLER_SAMPLES];
    uint32_t sample_count;
    uint32_t stored_samples;
    uint32_t failures;
    uint32_t object_count;
    uint32_t object_baseline;
    uint32_t object_max;
    bool object_baseline_valid;
    uint32_t input_response_samples;
    uint32_t input_response_max_us;
    uint32_t current_frame;
    uint8_t frame_pixels[320U * 240U];
    uint32_t frame_pixel_count;
    uint32_t full_screen_invalidations;
    uint32_t continuous_full_screen_invalidations;
    uint32_t last_full_screen_frame;
    size_t heap_baseline;
    size_t heap_peak;
    size_t heap_end;
    uint64_t total_invalidated_pixels;
    uint32_t max_continuous_invalidated_pixels;
} oma_sim_metrics_state_t;

static oma_sim_metrics_state_t metrics;

static size_t used_memory(void)
{
    lv_mem_monitor_t monitor;
    lv_mem_monitor(&monitor);
    return monitor.total_size - monitor.free_size;
}

static uint32_t count_objects(lv_obj_t *root)
{
    uint32_t total = 1U;
    uint32_t child_count;
    uint32_t index;

    if(root == NULL) {
        return 0U;
    }
    child_count = lv_obj_get_child_count(root);
    for(index = 0U; index < child_count; ++index) {
        total += count_objects(lv_obj_get_child(root, (int32_t)index));
    }
    return total;
}

static void invalidation_event(lv_event_t *event)
{
    const lv_area_t *area = lv_event_get_invalidated_area(event);
    int32_t x1;
    int32_t y1;
    int32_t x2;
    int32_t y2;
    uint32_t pixels;

    if(!metrics.active || area == NULL) {
        return;
    }
    x1 = area->x1 < 0 ? 0 : area->x1;
    y1 = area->y1 < 0 ? 0 : area->y1;
    x2 = area->x2 > 319 ? 319 : area->x2;
    y2 = area->y2 > 239 ? 239 : area->y2;
    if(x1 > x2 || y1 > y2) {
        return;
    }
    pixels = (uint32_t)(x2 - x1 + 1) * (uint32_t)(y2 - y1 + 1);
    metrics.total_invalidated_pixels += pixels;
    if(pixels == 320U * 240U) {
        ++metrics.full_screen_invalidations;
        if(metrics.warm) {
            ++metrics.continuous_full_screen_invalidations;
        }
        metrics.last_full_screen_frame = metrics.current_frame;
    }
    if(metrics.warm) {
        int32_t x;
        int32_t y;

        for(y = y1; y <= y2; ++y) {
            for(x = x1; x <= x2; ++x) {
                const size_t offset = (size_t)y * 320U + (size_t)x;
                if(metrics.frame_pixels[offset] == 0U) {
                    metrics.frame_pixels[offset] = 1U;
                    ++metrics.frame_pixel_count;
                }
            }
        }
        if(metrics.frame_pixel_count >
           metrics.max_continuous_invalidated_pixels) {
            metrics.max_continuous_invalidated_pixels =
                metrics.frame_pixel_count;
        }
    }
}

bool oma_sim_metrics_begin(lv_display_t *display)
{
    if(display == NULL || metrics.active) {
        return false;
    }

    metrics = (oma_sim_metrics_state_t){0};
    metrics.active = true;
    metrics.heap_baseline = used_memory();
    metrics.heap_peak = metrics.heap_baseline;
    lv_display_add_event_cb(display,
                            invalidation_event,
                            LV_EVENT_INVALIDATE_AREA,
                            NULL);
    return true;
}

void oma_sim_metrics_record_handler(uint32_t duration_us)
{
    const size_t current_heap = used_memory();

    if(!metrics.active) {
        return;
    }
    ++metrics.sample_count;
    if(metrics.stored_samples < OMA_SIM_MAX_HANDLER_SAMPLES) {
        metrics.samples[metrics.stored_samples] = duration_us;
        ++metrics.stored_samples;
    }
    else {
        ++metrics.failures;
    }
    if(current_heap > metrics.heap_peak) {
        metrics.heap_peak = current_heap;
    }
}

void oma_sim_metrics_record_input_response(uint32_t duration_us)
{
    if(!metrics.active) {
        return;
    }
    ++metrics.input_response_samples;
    if(duration_us > metrics.input_response_max_us) {
        metrics.input_response_max_us = duration_us;
    }
}

void oma_sim_metrics_set_frame(uint32_t frame)
{
    if(metrics.current_frame != frame) {
        (void)memset(metrics.frame_pixels, 0, sizeof(metrics.frame_pixels));
        metrics.frame_pixel_count = 0U;
        metrics.current_frame = frame;
    }
}

void oma_sim_metrics_mark_warm(void)
{
    metrics.warm = true;
}

void oma_sim_metrics_mark_scene_exit(void)
{
    metrics.warm = false;
}

void oma_sim_metrics_snapshot_objects(lv_obj_t *root)
{
    const uint32_t count = count_objects(root);
    if(!metrics.object_baseline_valid) {
        metrics.object_baseline = count;
        metrics.object_baseline_valid = true;
    }
    if(count > metrics.object_max) {
        metrics.object_max = count;
    }
    metrics.object_count = count;
}

void oma_sim_metrics_finish(void)
{
    metrics.heap_end = used_memory();
}

static int compare_u32(const void *first, const void *second)
{
    const uint32_t a = *(const uint32_t *)first;
    const uint32_t b = *(const uint32_t *)second;
    return (a > b) - (a < b);
}

static uint32_t percentile(unsigned percent)
{
    size_t index;

    if(metrics.stored_samples == 0U) {
        return 0U;
    }
    index = ((size_t)metrics.stored_samples * percent + 99U) / 100U;
    if(index > 0U) {
        --index;
    }
    return metrics.samples[index];
}

bool oma_sim_metrics_write(const char *path)
{
    FILE *file;
    uint32_t maximum = 0U;

    if(!metrics.active || path == NULL) {
        return false;
    }
    qsort(metrics.samples,
          metrics.stored_samples,
          sizeof(metrics.samples[0]),
          compare_u32);
    if(metrics.stored_samples > 0U) {
        maximum = metrics.samples[metrics.stored_samples - 1U];
    }

    file = fopen(path, "w");
    if(file == NULL) {
        return false;
    }
    fprintf(file,
            "{\n"
            "  \"handler_samples\": %" PRIu32 ",\n"
            "  \"handler_p50_us\": %" PRIu32 ",\n"
            "  \"handler_p95_us\": %" PRIu32 ",\n"
            "  \"handler_p99_us\": %" PRIu32 ",\n"
            "  \"handler_max_us\": %" PRIu32 ",\n"
            "  \"object_count\": %" PRIu32 ",\n"
            "  \"object_baseline\": %" PRIu32 ",\n"
            "  \"object_max\": %" PRIu32 ",\n"
            "  \"object_delta\": %" PRIu32 ",\n"
            "  \"input_response_samples\": %" PRIu32 ",\n"
            "  \"input_response_max_us\": %" PRIu32 ",\n"
            "  \"full_screen_invalidations\": %" PRIu32 ",\n"
            "  \"continuous_full_screen_invalidations\": %" PRIu32 ",\n"
            "  \"last_full_screen_frame\": %" PRIu32 ",\n"
            "  \"heap_baseline_bytes\": %zu,\n"
            "  \"heap_peak_bytes\": %zu,\n"
            "  \"heap_end_bytes\": %zu,\n"
            "  \"total_invalidated_pixels\": %" PRIu64 ",\n"
            "  \"max_continuous_invalidated_pixels\": %" PRIu32 ",\n"
            "  \"failures\": %" PRIu32 "\n"
            "}\n",
            metrics.sample_count,
            percentile(50U),
            percentile(95U),
            percentile(99U),
            maximum,
            metrics.object_count,
            metrics.object_baseline,
            metrics.object_max,
            metrics.object_count >= metrics.object_baseline ?
                metrics.object_count - metrics.object_baseline : 0U,
            metrics.input_response_samples,
            metrics.input_response_max_us,
            metrics.full_screen_invalidations,
            metrics.continuous_full_screen_invalidations,
            metrics.last_full_screen_frame,
            metrics.heap_baseline,
            metrics.heap_peak,
            metrics.heap_end,
            metrics.total_invalidated_pixels,
            metrics.max_continuous_invalidated_pixels,
            metrics.failures);
    if(fclose(file) != 0) {
        return false;
    }
    metrics.active = false;
    return true;
}
