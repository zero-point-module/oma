idf_component_register(
    SRCS
        "oma_button_filter.c"
        "oma_buttons.c"
        "oma_display.c"
        "oma_display_resources.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_spi esp_lcd lvgl
)
