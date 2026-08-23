#include "oma_sim.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static bool write_bytes(FILE *file, const void *data, size_t size)
{
    return fwrite(data, 1U, size, file) == size;
}

static bool write_u32_be(FILE *file, uint32_t value)
{
    const uint8_t bytes[4] = {
        (uint8_t)(value >> 24U),
        (uint8_t)(value >> 16U),
        (uint8_t)(value >> 8U),
        (uint8_t)value,
    };
    return write_bytes(file, bytes, sizeof(bytes));
}

static void store_u32_be(uint8_t output[4], uint32_t value)
{
    output[0] = (uint8_t)(value >> 24U);
    output[1] = (uint8_t)(value >> 16U);
    output[2] = (uint8_t)(value >> 8U);
    output[3] = (uint8_t)value;
}

static bool write_chunk(FILE *file,
                        const char type[4],
                        const uint8_t *data,
                        uint32_t size)
{
    uLong crc = crc32(0L, Z_NULL, 0);

    crc = crc32(crc, (const Bytef *)type, 4U);
    if(size > 0U) {
        crc = crc32(crc, data, size);
    }

    return write_u32_be(file, size) && write_bytes(file, type, 4U) &&
           (size == 0U || write_bytes(file, data, size)) &&
           write_u32_be(file, (uint32_t)crc);
}

bool oma_sim_capture_png(lv_display_t *display, const char *path)
{
    static const uint8_t signature[8] = {
        0x89U, 0x50U, 0x4EU, 0x47U, 0x0DU, 0x0AU, 0x1AU, 0x0AU,
    };
    SDL_Renderer *renderer;
    int32_t width;
    int32_t height;
    size_t pixel_bytes;
    size_t raw_bytes;
    uint8_t *pixels = NULL;
    uint8_t *raw = NULL;
    uint8_t *compressed = NULL;
    uLongf compressed_size;
    FILE *file = NULL;
    uint8_t ihdr[13] = {0};
    bool success = false;
    int32_t row;

    if(display == NULL || path == NULL) {
        return false;
    }
    renderer = (SDL_Renderer *)lv_sdl_window_get_renderer(display);
    width = lv_display_get_horizontal_resolution(display);
    height = lv_display_get_vertical_resolution(display);
    if(renderer == NULL || width <= 0 || height <= 0) {
        return false;
    }

    pixel_bytes = (size_t)width * (size_t)height * 4U;
    raw_bytes = ((size_t)width * 4U + 1U) * (size_t)height;
    pixels = malloc(pixel_bytes);
    raw = malloc(raw_bytes);
    if(pixels == NULL || raw == NULL) {
        goto cleanup;
    }

    lv_refr_now(display);
    if(SDL_RenderReadPixels(renderer,
                            NULL,
                            SDL_PIXELFORMAT_RGBA32,
                            pixels,
                            width * 4) != 0) {
        goto cleanup;
    }

    for(row = 0; row < height; ++row) {
        const size_t source_offset = (size_t)row * (size_t)width * 4U;
        const size_t target_offset =
            (size_t)row * ((size_t)width * 4U + 1U);
        raw[target_offset] = 0U;
        memcpy(raw + target_offset + 1U,
               pixels + source_offset,
               (size_t)width * 4U);
    }

    compressed_size = compressBound((uLong)raw_bytes);
    compressed = malloc((size_t)compressed_size);
    if(compressed == NULL ||
       compress2(compressed,
                 &compressed_size,
                 raw,
                 (uLong)raw_bytes,
                 Z_BEST_COMPRESSION) != Z_OK ||
       compressed_size > UINT32_MAX) {
        goto cleanup;
    }

    store_u32_be(&ihdr[0], (uint32_t)width);
    store_u32_be(&ihdr[4], (uint32_t)height);
    ihdr[8] = 8U;
    ihdr[9] = 6U;

    file = fopen(path, "wb");
    if(file == NULL) {
        goto cleanup;
    }
    success = write_bytes(file, signature, sizeof(signature)) &&
              write_chunk(file, "IHDR", ihdr, sizeof(ihdr)) &&
              write_chunk(file,
                          "IDAT",
                          compressed,
                          (uint32_t)compressed_size) &&
              write_chunk(file, "IEND", NULL, 0U) && fclose(file) == 0;
    file = NULL;

cleanup:
    if(file != NULL) {
        fclose(file);
    }
    free(compressed);
    free(raw);
    free(pixels);
    return success;
}
