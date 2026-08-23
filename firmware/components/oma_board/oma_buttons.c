#include "oma_buttons.h"

#include <stddef.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_attr.h"
#include "esp_intr_alloc.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define OMA_I2C_PORT I2C_NUM_0
#define OMA_I2C_SDA GPIO_NUM_10
#define OMA_I2C_SCL GPIO_NUM_9
#define OMA_I2C_SPEED_HZ 100000U
#define OMA_TCA9534_ADDRESS 0x20U
#define OMA_TCA9534_INPUT_REGISTER 0x00U
#define OMA_TCA9534_POLARITY_REGISTER 0x02U
#define OMA_TCA9534_CONFIG_REGISTER 0x03U
#define OMA_BUTTON_INTERRUPT GPIO_NUM_4
#define OMA_TOUCH_INTERRUPT GPIO_NUM_5
#define OMA_TOUCH_RESET GPIO_NUM_6
#define OMA_SE050_ENABLE GPIO_NUM_8
#define OMA_BUTTON_TASK_STACK_BYTES 4096U
#define OMA_BUTTON_TASK_PRIORITY 3U
#define OMA_BUTTON_SAMPLE_DELAY_MS 10U
#define OMA_BUTTON_POLL_INTERVAL_MS 15U
#define OMA_BUTTON_MAX_DEBOUNCE_SAMPLES 8U
#define OMA_BUTTON_RETRY_INTERVAL_MS 3000U
#define OMA_BUTTON_READ_FAILURE_LIMIT 3U
#define OMA_I2C_TIMEOUT_MS 100

static const char *const TAG = "oma_buttons";
static i2c_master_bus_handle_t i2c_bus;
static i2c_master_dev_handle_t button_expander;
static TaskHandle_t button_task_handle;
static oma_button_filter_t button_filter;
static oma_button_edge_callback_t edge_callback;
static void *edge_context;
static bool hardware_ready;
static bool isr_handler_installed;

static esp_err_t report_init_failure(const char *step, esp_err_t result)
{
    ESP_LOGE(
        TAG,
        "OMA_BUTTONS_FAILED step=%s error=%s code=%d",
        step,
        esp_err_to_name(result),
        result);
    return result;
}

static esp_err_t release_touch_controller(void)
{
    gpio_config_t config = {
        .pin_bit_mask =
            (1ULL << OMA_TOUCH_INTERRUPT) | (1ULL << OMA_TOUCH_RESET),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t result = gpio_config(&config);

    if (result != ESP_OK) {
        return result;
    }
    if ((result = gpio_set_level(OMA_TOUCH_INTERRUPT, 0U)) != ESP_OK ||
        (result = gpio_set_level(OMA_TOUCH_RESET, 0U)) != ESP_OK) {
        return result;
    }
    vTaskDelay(pdMS_TO_TICKS(11U));
    esp_rom_delay_us(110U);
    if ((result = gpio_set_level(OMA_TOUCH_RESET, 1U)) != ESP_OK) {
        return result;
    }
    vTaskDelay(pdMS_TO_TICKS(6U));
    if ((result = gpio_set_level(OMA_TOUCH_INTERRUPT, 0U)) != ESP_OK) {
        return result;
    }
    vTaskDelay(pdMS_TO_TICKS(51U));

    config.pin_bit_mask = 1ULL << OMA_TOUCH_INTERRUPT;
    config.mode = GPIO_MODE_INPUT;
    config.pull_down_en = GPIO_PULLDOWN_ENABLE;
    result = gpio_config(&config);
    if (result != ESP_OK) {
        return result;
    }
    vTaskDelay(pdMS_TO_TICKS(100U));
    return ESP_OK;
}

static esp_err_t enable_se050(void)
{
    const gpio_config_t config = {
        .pin_bit_mask = 1ULL << OMA_SE050_ENABLE,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t result = gpio_config(&config);

    if (result == ESP_OK) {
        result = gpio_set_level(OMA_SE050_ENABLE, 0U);
    }
    if (result == ESP_OK) {
        vTaskDelay(pdMS_TO_TICKS(5U));
        result = gpio_set_level(OMA_SE050_ENABLE, 1U);
    }
    if (result == ESP_OK) {
        vTaskDelay(pdMS_TO_TICKS(5U));
    }
    return result;
}

static esp_err_t write_register(uint8_t address, uint8_t value)
{
    const uint8_t bytes[] = {address, value};
    return i2c_master_transmit(
        button_expander, bytes, sizeof(bytes), OMA_I2C_TIMEOUT_MS);
}

static esp_err_t read_input(uint8_t *value)
{
    const uint8_t address = OMA_TCA9534_INPUT_REGISTER;

    if (value == NULL || button_expander == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    return i2c_master_transmit_receive(
        button_expander,
        &address,
        sizeof(address),
        value,
        sizeof(*value),
        OMA_I2C_TIMEOUT_MS);
}

static esp_err_t sample_i2c_lines_before_driver(void)
{
    const gpio_config_t config = {
        .pin_bit_mask = (1ULL << OMA_I2C_SDA) | (1ULL << OMA_I2C_SCL),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    const esp_err_t result = gpio_config(&config);

    if (result == ESP_OK) {
        esp_rom_delay_us(10U);
        ESP_LOGI(
            TAG,
            "OMA_I2C_BEFORE_DRIVER sda=%d scl=%d",
            gpio_get_level(OMA_I2C_SDA),
            gpio_get_level(OMA_I2C_SCL));
    }
    return result;
}

static void IRAM_ATTR button_interrupt_handler(void *argument)
{
    BaseType_t high_priority_task_woken = pdFALSE;

    (void)argument;
    if (button_task_handle != NULL) {
        vTaskNotifyGiveFromISR(button_task_handle, &high_priority_task_woken);
        if (high_priority_task_woken == pdTRUE) {
            portYIELD_FROM_ISR();
        }
    }
}

static void cleanup_hardware(void)
{
    if (isr_handler_installed) {
        (void)gpio_isr_handler_remove(OMA_BUTTON_INTERRUPT);
        isr_handler_installed = false;
    }
    if (button_expander != NULL) {
        (void)i2c_master_bus_rm_device(button_expander);
        button_expander = NULL;
    }
    if (i2c_bus != NULL) {
        (void)i2c_del_master_bus(i2c_bus);
        i2c_bus = NULL;
    }
    hardware_ready = false;
}

static esp_err_t initialize_hardware(void)
{
    const i2c_master_bus_config_t bus_config = {
        .i2c_port = OMA_I2C_PORT,
        .sda_io_num = OMA_I2C_SDA,
        .scl_io_num = OMA_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7U,
        .flags.enable_internal_pullup = true,
    };
    const i2c_device_config_t device_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = OMA_TCA9534_ADDRESS,
        .scl_speed_hz = OMA_I2C_SPEED_HZ,
    };
    const gpio_config_t interrupt_config = {
        .pin_bit_mask = 1ULL << OMA_BUTTON_INTERRUPT,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_ANYEDGE,
    };
    uint8_t initial_bits;
    esp_err_t result;

    cleanup_hardware();
    result = enable_se050();
    if (result != ESP_OK) return report_init_failure("se050_enable", result);
    result = release_touch_controller();
    if (result != ESP_OK) return report_init_failure("touch_release", result);
    result = sample_i2c_lines_before_driver();
    if (result != ESP_OK) return report_init_failure("line_sample", result);
    result = i2c_new_master_bus(&bus_config, &i2c_bus);
    if (result != ESP_OK) return report_init_failure("new_bus", result);
    result = i2c_master_bus_add_device(i2c_bus, &device_config, &button_expander);
    if (result != ESP_OK) return report_init_failure("add_device", result);
    result = write_register(OMA_TCA9534_POLARITY_REGISTER, 0x00U);
    if (result != ESP_OK) return report_init_failure("polarity", result);
    result = write_register(OMA_TCA9534_CONFIG_REGISTER, 0xffU);
    if (result != ESP_OK) return report_init_failure("configuration", result);
    result = read_input(&initial_bits);
    if (result != ESP_OK) return report_init_failure("initial_read", result);
    result = gpio_config(&interrupt_config);
    if (result != ESP_OK) return report_init_failure("gpio_config", result);
    result = gpio_install_isr_service(ESP_INTR_FLAG_IRAM);
    if (result != ESP_OK && result != ESP_ERR_INVALID_STATE) {
        return report_init_failure("isr_service", result);
    }
    result = gpio_isr_handler_add(
        OMA_BUTTON_INTERRUPT, button_interrupt_handler, NULL);
    if (result != ESP_OK) return report_init_failure("isr_handler", result);

    isr_handler_installed = true;
    hardware_ready = true;
    oma_button_filter_init(&button_filter, initial_bits);
    ESP_LOGI(
        TAG,
        "OMA_BUTTONS_READY address=0x20 initial=0x%02x",
        initial_bits & OMA_BUTTON_MASK);
    return ESP_OK;
}

static void emit_edges(
    const oma_button_edge_t edges[OMA_BUTTON_COUNT],
    size_t edge_count
)
{
    size_t index;

    for (index = 0U; index < edge_count; ++index) {
        ESP_LOGI(
            TAG,
            "OMA_BUTTON_EDGE button=%u pressed=%u",
            (unsigned int)edges[index].button,
            edges[index].pressed ? 1U : 0U);
        edge_callback(edges[index].button, edges[index].pressed, edge_context);
    }
}

static void button_task(void *argument)
{
    oma_button_edge_t edges[OMA_BUTTON_COUNT];
    uint8_t read_failures = 0U;

    (void)argument;
    while (true) {
        uint32_t sample;

        if (!hardware_ready) {
            if (initialize_hardware() != ESP_OK) {
                cleanup_hardware();
                vTaskDelay(pdMS_TO_TICKS(OMA_BUTTON_RETRY_INTERVAL_MS));
                continue;
            }
            read_failures = 0U;
        }

        (void)ulTaskNotifyTake(
            pdTRUE, pdMS_TO_TICKS(OMA_BUTTON_POLL_INTERVAL_MS));
        for (sample = 0U; sample < OMA_BUTTON_MAX_DEBOUNCE_SAMPLES; ++sample) {
            uint8_t raw_bits;
            size_t edge_count = 0U;
            esp_err_t result;

            vTaskDelay(pdMS_TO_TICKS(OMA_BUTTON_SAMPLE_DELAY_MS));
            result = read_input(&raw_bits);
            if (result != ESP_OK) {
                if (++read_failures >= OMA_BUTTON_READ_FAILURE_LIMIT) {
                    ESP_LOGE(
                        TAG,
                        "OMA_BUTTONS_LOST error=%s; retrying",
                        esp_err_to_name(result));
                    cleanup_hardware();
                    read_failures = 0U;
                    vTaskDelay(pdMS_TO_TICKS(OMA_BUTTON_RETRY_INTERVAL_MS));
                }
                break;
            }
            read_failures = 0U;
            if (oma_button_filter_sample(
                    &button_filter,
                    raw_bits,
                    edges,
                    OMA_BUTTON_COUNT,
                    &edge_count)) {
                emit_edges(edges, edge_count);
                break;
            }
            if (raw_bits == oma_button_filter_stable_bits(&button_filter)) {
                break;
            }
        }
    }
}

esp_err_t oma_buttons_start(
    oma_button_edge_callback_t callback,
    void *context
)
{
    if (callback == NULL || button_task_handle != NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    edge_callback = callback;
    edge_context = context;
    if (xTaskCreate(
            button_task,
            "oma_buttons",
            OMA_BUTTON_TASK_STACK_BYTES,
            NULL,
            OMA_BUTTON_TASK_PRIORITY,
            &button_task_handle) != pdPASS) {
        button_task_handle = NULL;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}
