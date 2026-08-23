#ifndef OMA_BLE_SERVICE_H
#define OMA_BLE_SERVICE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "oma_gatt_controller.h"

typedef struct {
    bool connected;
    uint32_t generation;
} oma_ble_session_t;

esp_err_t oma_ble_service_start(const uint8_t status[OMA_GATT_STATUS_BYTES]);
oma_gatt_result_t oma_ble_service_update_status(
    const uint8_t status[OMA_GATT_STATUS_BYTES]
);
oma_gatt_result_t oma_ble_service_pop_command(oma_gatt_frame_slot_t *frame);
oma_gatt_result_t oma_ble_service_queue_event(
    uint32_t connection_generation,
    const uint8_t *frame,
    size_t frame_length
);
bool oma_ble_service_session_snapshot(oma_ble_session_t *session);
bool oma_ble_service_session_is_current(uint32_t generation);
bool oma_ble_service_is_connected(void);

#endif
