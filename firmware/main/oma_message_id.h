#ifndef OMA_MESSAGE_ID_H
#define OMA_MESSAGE_ID_H

#include <stdint.h>

#include "oma_protocol.h"

#define OMA_MESSAGE_ID_NONCE_BYTES 4U

typedef enum {
    OMA_MESSAGE_ID_OK = 0,
    OMA_MESSAGE_ID_INVALID_ARGUMENT,
    OMA_MESSAGE_ID_EXHAUSTED,
} oma_message_id_status_t;

typedef struct {
    uint8_t nonce[OMA_MESSAGE_ID_NONCE_BYTES];
    uint32_t next_counter;
} oma_message_id_generator_t;

oma_message_id_status_t oma_message_id_generator_init(
    oma_message_id_generator_t *generator,
    const uint8_t nonce[OMA_MESSAGE_ID_NONCE_BYTES]
);
oma_message_id_status_t oma_message_id_generator_next(
    oma_message_id_generator_t *generator,
    uint8_t message_id[OMA_MESSAGE_ID_BYTES]
);

#endif
