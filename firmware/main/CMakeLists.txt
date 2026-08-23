idf_component_register(
    SRCS
        "app_main.c"
        "oma_ble_fragment.c"
        "oma_ble_service.c"
        "oma_boot_gate.c"
        "oma_core.c"
        "oma_gatt_controller.c"
        "oma_protocol.c"
        "oma_state_store.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES bt esp_timer nvs_flash spi_flash
)
