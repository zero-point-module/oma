#ifndef OMA_BLE_FRAGMENT_H
#define OMA_BLE_FRAGMENT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "oma_protocol.h"

#define OMA_BLE_GATT_VALUE_BYTES 20U
#define OMA_BLE_FRAGMENT_HEADER_BYTES 8U
#define OMA_BLE_FRAGMENT_PAYLOAD_BYTES 12U
#define OMA_BLE_MAX_FRAGMENTS 48U
#define OMA_BLE_REASSEMBLY_TIMEOUT_MS 3000U

typedef enum {
    OMA_BLE_OK = 0,
    OMA_BLE_NEED_MORE,
    OMA_BLE_COMPLETE,
    OMA_BLE_DUPLICATE,
    OMA_BLE_INVALID_ARGUMENT,
    OMA_BLE_INVALID_FRAGMENT_LENGTH,
    OMA_BLE_INVALID_FRAGMENT_MAGIC,
    OMA_BLE_UNSUPPORTED_FRAGMENT_VERSION,
    OMA_BLE_INVALID_TRANSFER_ID,
    OMA_BLE_INVALID_FRAGMENT_COUNT,
    OMA_BLE_INVALID_FRAGMENT_INDEX,
    OMA_BLE_INVALID_CHUNK_LENGTH,
    OMA_BLE_INVALID_RESERVED,
    OMA_BLE_FRAGMENT_ORDER,
    OMA_BLE_FRAGMENT_TIMEOUT,
    OMA_BLE_CAPACITY_EXCEEDED,
    OMA_BLE_INVALID_CANONICAL_FRAME,
} oma_ble_status_t;

typedef struct {
    bool active;
    uint16_t transfer_id;
    uint8_t fragment_count;
    uint8_t next_index;
    size_t length;
    uint32_t last_activity_ms;
    uint8_t bytes[OMA_FRAME_MAX_BYTES];
    uint8_t last_fragment[OMA_BLE_GATT_VALUE_BYTES];
    size_t last_fragment_length;
    bool last_completed_valid;
    uint8_t last_completed_fragment[OMA_BLE_GATT_VALUE_BYTES];
    size_t last_completed_fragment_length;
} oma_ble_reassembler_t;

oma_ble_status_t oma_ble_fragment_count(
    const uint8_t *frame,
    size_t frame_length,
    uint8_t *fragment_count
);
oma_ble_status_t oma_ble_make_fragment(
    const uint8_t *frame,
    size_t frame_length,
    uint16_t transfer_id,
    uint8_t fragment_index,
    uint8_t *fragment,
    size_t fragment_capacity,
    size_t *fragment_length
);
uint16_t oma_ble_next_transfer_id(uint16_t transfer_id);
void oma_ble_reassembler_init(oma_ble_reassembler_t *reassembler);
void oma_ble_reassembler_reset(oma_ble_reassembler_t *reassembler);
oma_ble_status_t oma_ble_reassembler_expire(
    oma_ble_reassembler_t *reassembler,
    uint32_t now_ms
);
oma_ble_status_t oma_ble_reassembler_accept_frame(oma_ble_reassembler_t *reassembler);
oma_ble_status_t oma_ble_reassembler_push(
    oma_ble_reassembler_t *reassembler,
    const uint8_t *fragment,
    size_t fragment_length,
    uint32_t now_ms,
    uint8_t *frame,
    size_t frame_capacity,
    size_t *frame_length,
    oma_protocol_status_t *protocol_status
);

#endif
