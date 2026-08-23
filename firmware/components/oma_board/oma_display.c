#include "oma_display.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_lcd_io_spi.h"
#include "esp_lcd_panel_io.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "oma_display_resources.h"
#include "src/draw/sw/lv_draw_sw_utils.h"
#include "src/drivers/display/ili9341/lv_ili9341.h"

#define OMA_LCD_HOST SPI2_HOST
#define OMA_LCD_SCLK GPIO_NUM_11
#define OMA_LCD_MOSI GPIO_NUM_15
#define OMA_LCD_CS GPIO_NUM_12
#define OMA_LCD_DC GPIO_NUM_13
#define OMA_LCD_RESET GPIO_NUM_14
#define OMA_LCD_BACKLIGHT GPIO_NUM_7
#define OMA_LCD_CLOCK_HZ (20U * 1000U * 1000U)
#define OMA_LCD_NATIVE_WIDTH 240U
#define OMA_LCD_NATIVE_HEIGHT 320U
#define OMA_LCD_DRAW_LINES 40U

static const char *const TAG = "oma_display";
static esp_lcd_panel_io_handle_t panel_io;
static lv_display_t *active_display;
static void *first_draw_buffer;
static void *second_draw_buffer;
static oma_display_resources_t display_resources;

static bool color_transfer_done(
    esp_lcd_panel_io_handle_t io,
    esp_lcd_panel_io_event_data_t *event_data,
    void *user_context
)
{
    (void)io;
    (void)event_data;
    lv_display_flush_ready((lv_display_t *)user_context);
    return false;
}

static void send_command(
    lv_display_t *display,
    const uint8_t *command,
    size_t command_size,
    const uint8_t *parameters,
    size_t parameter_size
)
{
    (void)display;
    if (command == NULL || command_size != 1U) {
        ESP_LOGE(TAG, "invalid LCD command size: %u", (unsigned int)command_size);
        return;
    }
    ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(
        panel_io, command[0], parameters, parameter_size));
}

static void send_color(
    lv_display_t *display,
    const uint8_t *command,
    size_t command_size,
    uint8_t *pixels,
    size_t pixel_bytes
)
{
    esp_err_t result;

    if (display == NULL || command == NULL || command_size != 1U ||
        pixels == NULL || (pixel_bytes & 1U) != 0U) {
        ESP_LOGE(TAG, "invalid LCD color transfer");
        if (display != NULL) {
            lv_display_flush_ready(display);
        }
        return;
    }

    lv_draw_sw_rgb565_swap(pixels, (uint32_t)(pixel_bytes / 2U));
    result = esp_lcd_panel_io_tx_color(panel_io, command[0], pixels, pixel_bytes);
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "LCD color transfer failed: %s", esp_err_to_name(result));
        lv_display_flush_ready(display);
    }
}

static esp_err_t configure_output(gpio_num_t pin, uint32_t level)
{
    const gpio_config_t config = {
        .pin_bit_mask = 1ULL << pin,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t result = gpio_config(&config);
    if (result == ESP_OK) {
        result = gpio_set_level(pin, level);
    }
    return result;
}

static void release_display_resource(
    oma_display_resource_t resource,
    void *context
)
{
    (void)context;
    switch (resource) {
        case OMA_DISPLAY_RESOURCE_BUFFER_SECOND:
            free(second_draw_buffer);
            second_draw_buffer = NULL;
            break;
        case OMA_DISPLAY_RESOURCE_BUFFER_FIRST:
            free(first_draw_buffer);
            first_draw_buffer = NULL;
            break;
        case OMA_DISPLAY_RESOURCE_DISPLAY:
            lv_display_delete(active_display);
            active_display = NULL;
            break;
        case OMA_DISPLAY_RESOURCE_PANEL_IO:
            (void)esp_lcd_panel_io_del(panel_io);
            panel_io = NULL;
            break;
        case OMA_DISPLAY_RESOURCE_SPI:
            (void)spi_bus_free(OMA_LCD_HOST);
            break;
        default:
            break;
    }
}

void oma_display_deinit(void)
{
    (void)gpio_set_level(OMA_LCD_BACKLIGHT, 0U);
    oma_display_resources_unwind(
        &display_resources, release_display_resource, NULL);
}

esp_err_t oma_display_init(lv_display_t **display)
{
    const spi_bus_config_t bus_config = {
        .mosi_io_num = OMA_LCD_MOSI,
        .miso_io_num = GPIO_NUM_NC,
        .sclk_io_num = OMA_LCD_SCLK,
        .quadwp_io_num = GPIO_NUM_NC,
        .quadhd_io_num = GPIO_NUM_NC,
        .max_transfer_sz = OMA_LCD_NATIVE_HEIGHT * OMA_LCD_DRAW_LINES *
            (int)sizeof(lv_color16_t),
    };
    const esp_lcd_panel_io_spi_config_t io_config = {
        .cs_gpio_num = OMA_LCD_CS,
        .dc_gpio_num = OMA_LCD_DC,
        .spi_mode = 0,
        .pclk_hz = OMA_LCD_CLOCK_HZ,
        .trans_queue_depth = 4,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    const size_t draw_buffer_bytes =
        OMA_LCD_NATIVE_HEIGHT * OMA_LCD_DRAW_LINES * sizeof(lv_color16_t);
    const esp_lcd_panel_io_callbacks_t callbacks = {
        .on_color_trans_done = color_transfer_done,
    };
    esp_err_t result;

    if (display == NULL || active_display != NULL ||
        !oma_display_resources_empty(&display_resources)) {
        return ESP_ERR_INVALID_STATE;
    }
    *display = NULL;
    oma_display_resources_init(&display_resources);
    result = configure_output(OMA_LCD_BACKLIGHT, 0U);
    if (result != ESP_OK) goto fail;
    result = configure_output(OMA_LCD_RESET, 0U);
    if (result != ESP_OK) goto fail;
    vTaskDelay(pdMS_TO_TICKS(20U));
    result = gpio_set_level(OMA_LCD_RESET, 1U);
    if (result != ESP_OK) goto fail;
    vTaskDelay(pdMS_TO_TICKS(120U));

    result = spi_bus_initialize(OMA_LCD_HOST, &bus_config, SPI_DMA_CH_AUTO);
    if (result != ESP_OK) goto fail;
    if (!oma_display_resources_acquire(
            &display_resources, OMA_DISPLAY_RESOURCE_SPI)) {
        result = ESP_ERR_INVALID_STATE;
        goto fail;
    }
    result = esp_lcd_new_panel_io_spi(
        (esp_lcd_spi_bus_handle_t)OMA_LCD_HOST, &io_config, &panel_io);
    if (result != ESP_OK) goto fail;
    if (!oma_display_resources_acquire(
            &display_resources, OMA_DISPLAY_RESOURCE_PANEL_IO)) {
        result = ESP_ERR_INVALID_STATE;
        goto fail;
    }

    active_display = lv_ili9341_create(
        OMA_LCD_NATIVE_WIDTH,
        OMA_LCD_NATIVE_HEIGHT,
        LV_LCD_FLAG_BGR,
        send_command,
        send_color);
    if (active_display == NULL) {
        result = ESP_ERR_NO_MEM;
        goto fail;
    }
    if (!oma_display_resources_acquire(
            &display_resources, OMA_DISPLAY_RESOURCE_DISPLAY)) {
        result = ESP_ERR_INVALID_STATE;
        goto fail;
    }
    lv_display_set_rotation(active_display, LV_DISPLAY_ROTATION_90);
    lv_display_set_color_format(active_display, LV_COLOR_FORMAT_RGB565);

    first_draw_buffer = spi_bus_dma_memory_alloc(
        OMA_LCD_HOST, draw_buffer_bytes, 0U);
    if (first_draw_buffer == NULL) {
        result = ESP_ERR_NO_MEM;
        goto fail;
    }
    if (!oma_display_resources_acquire(
            &display_resources, OMA_DISPLAY_RESOURCE_BUFFER_FIRST)) {
        result = ESP_ERR_INVALID_STATE;
        goto fail;
    }
    second_draw_buffer = spi_bus_dma_memory_alloc(
        OMA_LCD_HOST, draw_buffer_bytes, 0U);
    if (second_draw_buffer == NULL) {
        result = ESP_ERR_NO_MEM;
        goto fail;
    }
    if (!oma_display_resources_acquire(
            &display_resources, OMA_DISPLAY_RESOURCE_BUFFER_SECOND)) {
        result = ESP_ERR_INVALID_STATE;
        goto fail;
    }
    lv_display_set_buffers(
        active_display,
        first_draw_buffer,
        second_draw_buffer,
        draw_buffer_bytes,
        LV_DISPLAY_RENDER_MODE_PARTIAL);
    result = esp_lcd_panel_io_register_event_callbacks(
        panel_io, &callbacks, active_display);
    if (result != ESP_OK) goto fail;
    result = gpio_set_level(OMA_LCD_BACKLIGHT, 1U);
    if (result != ESP_OK) goto fail;

    *display = active_display;
    ESP_LOGI(TAG, "OMA_DISPLAY_READY width=320 height=240 buffers=%u",
             (unsigned int)(2U * draw_buffer_bytes));
    return ESP_OK;

fail:
    oma_display_deinit();
    return result;
}
