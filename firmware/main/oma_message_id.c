#include "oma_message_id.h"

#include <string.h>

oma_message_id_status_t oma_message_id_generator_init(
    oma_message_id_generator_t *generator,
    const uint8_t nonce[OMA_MESSAGE_ID_NONCE_BYTES]
)
{
    if (generator == NULL || nonce == NULL) {
        return OMA_MESSAGE_ID_INVALID_ARGUMENT;
    }

    memcpy(generator->nonce, nonce, OMA_MESSAGE_ID_NONCE_BYTES);
    generator->next_counter = 1U;
    return OMA_MESSAGE_ID_OK;
}

oma_message_id_status_t oma_message_id_generator_next(
    oma_message_id_generator_t *generator,
    uint8_t message_id[OMA_MESSAGE_ID_BYTES]
)
{
    uint32_t counter;

    if (generator == NULL || message_id == NULL) {
        return OMA_MESSAGE_ID_INVALID_ARGUMENT;
    }
    if (generator->next_counter == 0U) {
        return OMA_MESSAGE_ID_EXHAUSTED;
    }

    counter = generator->next_counter;
    memcpy(message_id, generator->nonce, OMA_MESSAGE_ID_NONCE_BYTES);
    message_id[4] = (uint8_t)(counter >> 24U);
    message_id[5] = (uint8_t)(counter >> 16U);
    message_id[6] = (uint8_t)(counter >> 8U);
    message_id[7] = (uint8_t)counter;
    generator->next_counter = counter == UINT32_MAX ? 0U : counter + 1U;
    return OMA_MESSAGE_ID_OK;
}
