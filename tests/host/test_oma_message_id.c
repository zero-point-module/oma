#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "oma_message_id.h"

#define CHECK(condition, name) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "FAIL %s line=%d\n", name, __LINE__); \
            return 1; \
        } \
    } while (0)

int main(void)
{
    static const uint8_t nonce[OMA_MESSAGE_ID_NONCE_BYTES] = {
        0xa1U, 0xb2U, 0xc3U, 0xd4U,
    };
    static const uint8_t first_expected[OMA_MESSAGE_ID_BYTES] = {
        0xa1U, 0xb2U, 0xc3U, 0xd4U, 0x00U, 0x00U, 0x00U, 0x01U,
    };
    static const uint8_t second_expected[OMA_MESSAGE_ID_BYTES] = {
        0xa1U, 0xb2U, 0xc3U, 0xd4U, 0x00U, 0x00U, 0x00U, 0x02U,
    };
    uint8_t output[OMA_MESSAGE_ID_BYTES];
    oma_message_id_generator_t generator;

    CHECK(oma_message_id_generator_init(&generator, nonce) == OMA_MESSAGE_ID_OK,
          "initialize");
    CHECK(oma_message_id_generator_next(&generator, output) == OMA_MESSAGE_ID_OK &&
          memcmp(output, first_expected, sizeof(output)) == 0,
          "first counter");
    CHECK(oma_message_id_generator_next(&generator, output) == OMA_MESSAGE_ID_OK &&
          memcmp(output, second_expected, sizeof(output)) == 0,
          "second counter");

    generator.next_counter = UINT32_MAX;
    CHECK(oma_message_id_generator_next(&generator, output) == OMA_MESSAGE_ID_OK &&
          output[4] == 0xffU && output[5] == 0xffU &&
          output[6] == 0xffU && output[7] == 0xffU,
          "maximum counter");
    CHECK(oma_message_id_generator_next(&generator, output) == OMA_MESSAGE_ID_EXHAUSTED,
          "requires new nonce after maximum");
    CHECK(oma_message_id_generator_init(NULL, nonce) == OMA_MESSAGE_ID_INVALID_ARGUMENT &&
          oma_message_id_generator_init(&generator, NULL) == OMA_MESSAGE_ID_INVALID_ARGUMENT &&
          oma_message_id_generator_next(NULL, output) == OMA_MESSAGE_ID_INVALID_ARGUMENT &&
          oma_message_id_generator_next(&generator, NULL) == OMA_MESSAGE_ID_INVALID_ARGUMENT,
          "invalid arguments");

    puts("PASS oma message id generator");
    return 0;
}
