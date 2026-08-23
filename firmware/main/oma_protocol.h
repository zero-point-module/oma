#ifndef OMA_PROTOCOL_H
#define OMA_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

#define OMA_PROTOCOL_VERSION 1U
#define OMA_FRAME_HEADER_BYTES 47U
#define OMA_FRAME_CRC_BYTES 4U
#define OMA_FRAME_MIN_BYTES 51U
#define OMA_PAYLOAD_MAX_BYTES 512U
#define OMA_FRAME_MAX_BYTES 563U
#define OMA_ID_BYTES 16U
#define OMA_MESSAGE_ID_BYTES 8U

#define OMA_FLAG_ACK_REQUIRED 0x01U
#define OMA_FLAG_BROADCAST 0x02U
#define OMA_FLAG_RESPONSE 0x04U
#define OMA_FLAG_KNOWN_MASK 0x07U

#define OMA_MESSAGE_HELLO 0x01U
#define OMA_MESSAGE_PRESENCE_UPDATE 0x02U
#define OMA_MESSAGE_PEER_LIST 0x03U
#define OMA_MESSAGE_INTERACTION_REQUEST 0x10U
#define OMA_MESSAGE_INTERACTION_DECISION 0x11U
#define OMA_MESSAGE_INTERACTION_RESULT 0x12U
#define OMA_MESSAGE_WORLD_EVENT 0x20U
#define OMA_MESSAGE_ACK 0x7eU
#define OMA_MESSAGE_ERROR 0x7fU

#define OMA_MAX_PEERS 8U
#define OMA_PRESENCE_OFFLINE 0x00U
#define OMA_PRESENCE_ONLINE 0x01U
#define OMA_PRESENCE_BUSY 0x02U

#define OMA_RESULT_REJECTED 0x00U
#define OMA_RESULT_ACCEPTED 0x01U
#define OMA_RESULT_TIMEOUT 0x02U
#define OMA_RESULT_UNAVAILABLE 0x03U
#define OMA_RESULT_FAILED 0x04U

#define OMA_ERROR_INVALID_DESTINATION 0x0007U
#define OMA_ERROR_INVALID_STATE 0x000dU
#define OMA_ERROR_INTERACTION_TIMEOUT 0x000eU
#define OMA_ERROR_INTERNAL 0x0010U

typedef enum {
    OMA_PROTOCOL_OK = 0,
    OMA_PROTOCOL_INVALID_LENGTH,
    OMA_PROTOCOL_INVALID_MAGIC,
    OMA_PROTOCOL_UNSUPPORTED_VERSION,
    OMA_PROTOCOL_INVALID_FLAGS,
    OMA_PROTOCOL_UNKNOWN_MESSAGE_TYPE,
    OMA_PROTOCOL_INVALID_CRC,
    OMA_PROTOCOL_INVALID_SOURCE,
    OMA_PROTOCOL_INVALID_DESTINATION,
    OMA_PROTOCOL_MALFORMED_PAYLOAD,
    OMA_PROTOCOL_OUTPUT_TOO_SMALL,
} oma_protocol_status_t;

typedef struct {
    uint8_t version;
    uint8_t type;
    uint8_t flags;
    uint8_t message_id[OMA_MESSAGE_ID_BYTES];
    uint8_t source_id[OMA_ID_BYTES];
    uint8_t destination_id[OMA_ID_BYTES];
    uint16_t payload_length;
    uint8_t payload[OMA_PAYLOAD_MAX_BYTES];
} oma_frame_t;

uint32_t oma_protocol_crc32(const uint8_t *bytes, size_t length);
oma_protocol_status_t oma_protocol_decode(
    const uint8_t *bytes,
    size_t length,
    oma_frame_t *frame
);
oma_protocol_status_t oma_protocol_encode(
    const oma_frame_t *frame,
    uint8_t *bytes,
    size_t capacity,
    size_t *length
);

#endif
