#include "oma_protocol.h"

#include <stdbool.h>
#include <string.h>

#define OMA_ROLE_OMA 0x01U
#define OMA_ROLE_OMAWAY 0x02U
#define OMA_PRESENCE_OFFLINE 0x00U
#define OMA_PRESENCE_ONLINE 0x01U
#define OMA_PRESENCE_BUSY 0x02U
#define OMA_INTERACTION_GREET 0x01U
#define OMA_DECISION_REJECT 0x00U
#define OMA_DECISION_ACCEPT 0x01U
#define OMA_RESULT_MAX 0x04U
#define OMA_WORLD_EVENT_MOOD_BOOST 0x01U
#define OMA_ACK_STATUS_MAX 0x02U
#define OMA_ERROR_CODE_MIN 0x0001U
#define OMA_ERROR_CODE_MAX 0x0010U
#define OMA_MAX_PEERS 8U
#define OMA_MAX_ERROR_DETAIL_BYTES 64U

static uint16_t read_u16_be(const uint8_t *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8U) | bytes[1]);
}

static uint32_t read_u32_be(const uint8_t *bytes)
{
    return ((uint32_t)bytes[0] << 24U) |
           ((uint32_t)bytes[1] << 16U) |
           ((uint32_t)bytes[2] << 8U) |
           bytes[3];
}

static void write_u16_be(uint8_t *bytes, uint16_t value)
{
    bytes[0] = (uint8_t)(value >> 8U);
    bytes[1] = (uint8_t)value;
}

static void write_u32_be(uint8_t *bytes, uint32_t value)
{
    bytes[0] = (uint8_t)(value >> 24U);
    bytes[1] = (uint8_t)(value >> 16U);
    bytes[2] = (uint8_t)(value >> 8U);
    bytes[3] = (uint8_t)value;
}

static bool is_zero(const uint8_t *bytes, size_t length)
{
    size_t index;

    for (index = 0; index < length; ++index) {
        if (bytes[index] != 0U) {
            return false;
        }
    }

    return true;
}

static bool is_known_type(uint8_t type)
{
    switch (type) {
        case OMA_MESSAGE_HELLO:
        case OMA_MESSAGE_PRESENCE_UPDATE:
        case OMA_MESSAGE_PEER_LIST:
        case OMA_MESSAGE_INTERACTION_REQUEST:
        case OMA_MESSAGE_INTERACTION_DECISION:
        case OMA_MESSAGE_INTERACTION_RESULT:
        case OMA_MESSAGE_WORLD_EVENT:
        case OMA_MESSAGE_ACK:
        case OMA_MESSAGE_ERROR:
            return true;
        default:
            return false;
    }
}

static uint8_t required_flags(uint8_t type)
{
    switch (type) {
        case OMA_MESSAGE_INTERACTION_REQUEST:
            return OMA_FLAG_ACK_REQUIRED;
        case OMA_MESSAGE_INTERACTION_DECISION:
        case OMA_MESSAGE_INTERACTION_RESULT:
            return OMA_FLAG_ACK_REQUIRED | OMA_FLAG_RESPONSE;
        case OMA_MESSAGE_WORLD_EVENT:
            return OMA_FLAG_ACK_REQUIRED | OMA_FLAG_BROADCAST;
        case OMA_MESSAGE_ACK:
        case OMA_MESSAGE_ERROR:
            return OMA_FLAG_RESPONSE;
        default:
            return 0U;
    }
}

static oma_protocol_status_t validate_flags(uint8_t type, uint8_t flags)
{
    const uint8_t required = required_flags(type);

    if ((flags & (uint8_t)~OMA_FLAG_KNOWN_MASK) != 0U ||
        (flags & required) != required) {
        return OMA_PROTOCOL_INVALID_FLAGS;
    }

    return OMA_PROTOCOL_OK;
}

static bool is_valid_utf8(const uint8_t *bytes, size_t length)
{
    size_t index = 0U;

    while (index < length) {
        const uint8_t first = bytes[index];

        if (first <= 0x7fU) {
            ++index;
            continue;
        }
        if (first >= 0xc2U && first <= 0xdfU) {
            if (index + 1U >= length || bytes[index + 1U] < 0x80U || bytes[index + 1U] > 0xbfU) {
                return false;
            }
            index += 2U;
            continue;
        }
        if (first >= 0xe0U && first <= 0xefU) {
            uint8_t second;
            if (index + 2U >= length) {
                return false;
            }
            second = bytes[index + 1U];
            if (bytes[index + 2U] < 0x80U || bytes[index + 2U] > 0xbfU ||
                (first == 0xe0U && second < 0xa0U) ||
                (first == 0xedU && second > 0x9fU) ||
                (first != 0xe0U && first != 0xedU && (second < 0x80U || second > 0xbfU))) {
                return false;
            }
            index += 3U;
            continue;
        }
        if (first >= 0xf0U && first <= 0xf4U) {
            uint8_t second;
            if (index + 3U >= length) {
                return false;
            }
            second = bytes[index + 1U];
            if (bytes[index + 2U] < 0x80U || bytes[index + 2U] > 0xbfU ||
                bytes[index + 3U] < 0x80U || bytes[index + 3U] > 0xbfU ||
                (first == 0xf0U && second < 0x90U) ||
                (first == 0xf4U && second > 0x8fU) ||
                (first != 0xf0U && first != 0xf4U && (second < 0x80U || second > 0xbfU))) {
                return false;
            }
            index += 4U;
            continue;
        }
        return false;
    }

    return true;
}

static oma_protocol_status_t validate_identifiers(const oma_frame_t *frame)
{
    const bool source_is_gateway = is_zero(frame->source_id, OMA_ID_BYTES);
    const bool destination_is_gateway = is_zero(frame->destination_id, OMA_ID_BYTES);
    const bool broadcast = (frame->flags & OMA_FLAG_BROADCAST) != 0U;
    bool gateway_destination_allowed;

    if (broadcast && !destination_is_gateway) {
        return OMA_PROTOCOL_INVALID_DESTINATION;
    }

    gateway_destination_allowed =
        frame->type == OMA_MESSAGE_HELLO ||
        frame->type == OMA_MESSAGE_INTERACTION_DECISION ||
        frame->type == OMA_MESSAGE_ACK ||
        frame->type == OMA_MESSAGE_ERROR;
    if (!broadcast && destination_is_gateway && !gateway_destination_allowed) {
        return OMA_PROTOCOL_INVALID_DESTINATION;
    }

    switch (frame->type) {
        case OMA_MESSAGE_HELLO:
            if (source_is_gateway == destination_is_gateway) {
                return OMA_PROTOCOL_INVALID_SOURCE;
            }
            break;
        case OMA_MESSAGE_PRESENCE_UPDATE:
        case OMA_MESSAGE_PEER_LIST:
            if (!source_is_gateway) {
                return OMA_PROTOCOL_INVALID_SOURCE;
            }
            if (destination_is_gateway) {
                return OMA_PROTOCOL_INVALID_DESTINATION;
            }
            break;
        case OMA_MESSAGE_INTERACTION_REQUEST:
        case OMA_MESSAGE_INTERACTION_RESULT:
            if (source_is_gateway) {
                return OMA_PROTOCOL_INVALID_SOURCE;
            }
            if (destination_is_gateway) {
                return OMA_PROTOCOL_INVALID_DESTINATION;
            }
            break;
        case OMA_MESSAGE_INTERACTION_DECISION:
            if (source_is_gateway) {
                return OMA_PROTOCOL_INVALID_SOURCE;
            }
            if (!destination_is_gateway) {
                return OMA_PROTOCOL_INVALID_DESTINATION;
            }
            break;
        case OMA_MESSAGE_WORLD_EVENT:
            if (!source_is_gateway) {
                return OMA_PROTOCOL_INVALID_SOURCE;
            }
            if (!destination_is_gateway) {
                return OMA_PROTOCOL_INVALID_DESTINATION;
            }
            break;
        default:
            break;
    }

    return OMA_PROTOCOL_OK;
}

static bool valid_presence(uint8_t value)
{
    return value <= OMA_PRESENCE_BUSY;
}

static oma_protocol_status_t validate_peer_list(const oma_frame_t *frame)
{
    uint8_t count;
    size_t index;

    if (frame->payload_length < 1U) {
        return OMA_PROTOCOL_MALFORMED_PAYLOAD;
    }
    count = frame->payload[0];
    if (count > OMA_MAX_PEERS || frame->payload_length != 1U + (uint16_t)count * 17U) {
        return OMA_PROTOCOL_MALFORMED_PAYLOAD;
    }
    for (index = 0U; index < count; ++index) {
        const size_t offset = 1U + index * 17U;
        if (is_zero(&frame->payload[offset], OMA_ID_BYTES) ||
            !valid_presence(frame->payload[offset + OMA_ID_BYTES])) {
            return OMA_PROTOCOL_MALFORMED_PAYLOAD;
        }
    }
    return OMA_PROTOCOL_OK;
}

static oma_protocol_status_t validate_error_payload(const oma_frame_t *frame)
{
    uint8_t detail_length;
    uint16_t error_code;

    if (frame->payload_length < 27U) {
        return OMA_PROTOCOL_MALFORMED_PAYLOAD;
    }
    error_code = read_u16_be(&frame->payload[24]);
    detail_length = frame->payload[26];
    if (detail_length > OMA_MAX_ERROR_DETAIL_BYTES ||
        frame->payload_length != 27U + detail_length ||
        error_code < OMA_ERROR_CODE_MIN || error_code > OMA_ERROR_CODE_MAX ||
        !is_valid_utf8(&frame->payload[27], detail_length)) {
        return OMA_PROTOCOL_MALFORMED_PAYLOAD;
    }
    return OMA_PROTOCOL_OK;
}

static oma_protocol_status_t validate_payload(const oma_frame_t *frame)
{
    switch (frame->type) {
        case OMA_MESSAGE_HELLO:
            if (frame->payload_length != 6U ||
                (frame->payload[0] != OMA_ROLE_OMA && frame->payload[0] != OMA_ROLE_OMAWAY) ||
                (frame->payload[5] & 0xf0U) != 0U) {
                return OMA_PROTOCOL_MALFORMED_PAYLOAD;
            }
            return OMA_PROTOCOL_OK;
        case OMA_MESSAGE_PRESENCE_UPDATE:
            if (frame->payload_length != 6U ||
                !valid_presence(frame->payload[0]) ||
                frame->payload[1] > 100U || frame->payload[2] > 100U ||
                frame->payload[5] != 0U) {
                return OMA_PROTOCOL_MALFORMED_PAYLOAD;
            }
            return OMA_PROTOCOL_OK;
        case OMA_MESSAGE_PEER_LIST:
            return validate_peer_list(frame);
        case OMA_MESSAGE_INTERACTION_REQUEST:
            return frame->payload_length == 1U && frame->payload[0] == OMA_INTERACTION_GREET ?
                OMA_PROTOCOL_OK : OMA_PROTOCOL_MALFORMED_PAYLOAD;
        case OMA_MESSAGE_INTERACTION_DECISION:
            if (frame->payload_length != 25U ||
                is_zero(frame->payload, OMA_ID_BYTES) ||
                (frame->payload[24] != OMA_DECISION_REJECT && frame->payload[24] != OMA_DECISION_ACCEPT)) {
                return OMA_PROTOCOL_MALFORMED_PAYLOAD;
            }
            return OMA_PROTOCOL_OK;
        case OMA_MESSAGE_INTERACTION_RESULT:
            if (frame->payload_length != 25U ||
                is_zero(frame->payload, OMA_ID_BYTES) ||
                frame->payload[24] > OMA_RESULT_MAX) {
                return OMA_PROTOCOL_MALFORMED_PAYLOAD;
            }
            return OMA_PROTOCOL_OK;
        case OMA_MESSAGE_WORLD_EVENT:
            if (frame->payload_length != 9U ||
                memcmp(frame->message_id, frame->payload, OMA_MESSAGE_ID_BYTES) != 0 ||
                frame->payload[8] != OMA_WORLD_EVENT_MOOD_BOOST) {
                return OMA_PROTOCOL_MALFORMED_PAYLOAD;
            }
            return OMA_PROTOCOL_OK;
        case OMA_MESSAGE_ACK:
            return frame->payload_length == 25U && frame->payload[24] <= OMA_ACK_STATUS_MAX ?
                OMA_PROTOCOL_OK : OMA_PROTOCOL_MALFORMED_PAYLOAD;
        case OMA_MESSAGE_ERROR:
            return validate_error_payload(frame);
        default:
            return OMA_PROTOCOL_UNKNOWN_MESSAGE_TYPE;
    }
}

uint32_t oma_protocol_crc32(const uint8_t *bytes, size_t length)
{
    uint32_t crc = UINT32_MAX;
    size_t byte_index;

    for (byte_index = 0; byte_index < length; ++byte_index) {
        unsigned int bit;
        crc ^= bytes[byte_index];
        for (bit = 0; bit < 8U; ++bit) {
            crc = (crc >> 1U) ^ ((crc & 1U) != 0U ? 0xedb88320U : 0U);
        }
    }

    return crc ^ UINT32_MAX;
}

oma_protocol_status_t oma_protocol_decode(
    const uint8_t *bytes,
    size_t length,
    oma_frame_t *frame
)
{
    uint16_t payload_length;
    size_t expected_length;
    oma_protocol_status_t status;

    if (bytes == NULL || frame == NULL || length < OMA_FRAME_MIN_BYTES) {
        return OMA_PROTOCOL_INVALID_LENGTH;
    }
    if (bytes[0] != 0x4fU || bytes[1] != 0x4dU) {
        return OMA_PROTOCOL_INVALID_MAGIC;
    }
    if (bytes[2] != OMA_PROTOCOL_VERSION) {
        return OMA_PROTOCOL_UNSUPPORTED_VERSION;
    }
    status = validate_flags(bytes[3], bytes[4]);
    if (status != OMA_PROTOCOL_OK) {
        return status;
    }
    if (!is_known_type(bytes[3])) {
        return OMA_PROTOCOL_UNKNOWN_MESSAGE_TYPE;
    }

    payload_length = read_u16_be(&bytes[45]);
    expected_length = OMA_FRAME_HEADER_BYTES + (size_t)payload_length + OMA_FRAME_CRC_BYTES;
    if (payload_length > OMA_PAYLOAD_MAX_BYTES || length != expected_length) {
        return OMA_PROTOCOL_INVALID_LENGTH;
    }
    if (read_u32_be(&bytes[length - OMA_FRAME_CRC_BYTES]) !=
        oma_protocol_crc32(bytes, length - OMA_FRAME_CRC_BYTES)) {
        return OMA_PROTOCOL_INVALID_CRC;
    }

    memset(frame, 0, sizeof(*frame));
    frame->version = bytes[2];
    frame->type = bytes[3];
    frame->flags = bytes[4];
    memcpy(frame->message_id, &bytes[5], OMA_MESSAGE_ID_BYTES);
    memcpy(frame->source_id, &bytes[13], OMA_ID_BYTES);
    memcpy(frame->destination_id, &bytes[29], OMA_ID_BYTES);
    frame->payload_length = payload_length;
    memcpy(frame->payload, &bytes[OMA_FRAME_HEADER_BYTES], payload_length);

    status = validate_identifiers(frame);
    if (status != OMA_PROTOCOL_OK) {
        return status;
    }
    return validate_payload(frame);
}

oma_protocol_status_t oma_protocol_encode(
    const oma_frame_t *frame,
    uint8_t *bytes,
    size_t capacity,
    size_t *length
)
{
    size_t required;
    oma_protocol_status_t status;

    if (frame == NULL || bytes == NULL || length == NULL || frame->payload_length > OMA_PAYLOAD_MAX_BYTES) {
        return OMA_PROTOCOL_INVALID_LENGTH;
    }
    if (frame->version != OMA_PROTOCOL_VERSION) {
        return OMA_PROTOCOL_UNSUPPORTED_VERSION;
    }
    if (!is_known_type(frame->type)) {
        return OMA_PROTOCOL_UNKNOWN_MESSAGE_TYPE;
    }
    status = validate_flags(frame->type, frame->flags);
    if (status != OMA_PROTOCOL_OK) {
        return status;
    }
    status = validate_identifiers(frame);
    if (status != OMA_PROTOCOL_OK) {
        return status;
    }
    status = validate_payload(frame);
    if (status != OMA_PROTOCOL_OK) {
        return status;
    }

    required = OMA_FRAME_HEADER_BYTES + (size_t)frame->payload_length + OMA_FRAME_CRC_BYTES;
    if (required > capacity) {
        return OMA_PROTOCOL_OUTPUT_TOO_SMALL;
    }

    bytes[0] = 0x4fU;
    bytes[1] = 0x4dU;
    bytes[2] = frame->version;
    bytes[3] = frame->type;
    bytes[4] = frame->flags;
    memcpy(&bytes[5], frame->message_id, OMA_MESSAGE_ID_BYTES);
    memcpy(&bytes[13], frame->source_id, OMA_ID_BYTES);
    memcpy(&bytes[29], frame->destination_id, OMA_ID_BYTES);
    write_u16_be(&bytes[45], frame->payload_length);
    memcpy(&bytes[OMA_FRAME_HEADER_BYTES], frame->payload, frame->payload_length);
    write_u32_be(
        &bytes[required - OMA_FRAME_CRC_BYTES],
        oma_protocol_crc32(bytes, required - OMA_FRAME_CRC_BYTES)
    );
    *length = required;
    return OMA_PROTOCOL_OK;
}
