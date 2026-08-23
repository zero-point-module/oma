idf_component_register(
    SRCS
        "app_main.c"
        "oma_ble_fragment.c"
        "oma_ble_service.c"
        "oma_boot_gate.c"
        "oma_command.c"
        "oma_core.c"
        "oma_gatt_controller.c"
        "oma_gatt_poll_dispatch.c"
        "oma_message_id.c"
        "oma_peer_directory.c"
        "oma_protocol.c"
        "oma_session_tracker.c"
        "oma_state_store.c"
        "oma_ui_model_adapter.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES bt esp_timer nvs_flash spi_flash oma_ui
)
