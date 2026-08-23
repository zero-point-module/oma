#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "oma_protocol.h"

static size_t read_fixture(const char *path, uint8_t *buffer, size_t capacity)
{
    FILE *file = fopen(path, "rb");
    size_t length;

    if (file == NULL) {
        fprintf(stderr, "FAIL open %s\n", path);
        return 0;
    }

    length = fread(buffer, 1, capacity, file);
    fclose(file);
    return length;
}

static int test_decodes_and_reencodes_hello_vector(void)
{
    uint8_t source[OMA_FRAME_MAX_BYTES];
    uint8_t encoded[OMA_FRAME_MAX_BYTES];
    oma_frame_t frame;
    size_t encoded_length = 0;
    const size_t source_length = read_fixture(
        "protocol/vectors/valid/hello.bin",
        source,
        sizeof(source)
    );

    if (source_length == 0U) {
        return 1;
    }

    if (oma_protocol_decode(source, source_length, &frame) != OMA_PROTOCOL_OK) {
        fprintf(stderr, "FAIL decode hello\n");
        return 1;
    }

    if (frame.type != OMA_MESSAGE_HELLO || frame.payload_length != 6U) {
        fprintf(stderr, "FAIL hello fields\n");
        return 1;
    }

    if (oma_protocol_encode(&frame, encoded, sizeof(encoded), &encoded_length) != OMA_PROTOCOL_OK) {
        fprintf(stderr, "FAIL encode hello\n");
        return 1;
    }

    if (encoded_length != source_length || memcmp(encoded, source, source_length) != 0) {
        fprintf(stderr, "FAIL hello byte identity\n");
        return 1;
    }

    return 0;
}

static int test_decodes_and_reencodes_all_valid_vectors(void)
{
    static const char *const paths[] = {
        "protocol/vectors/valid/ack.bin",
        "protocol/vectors/valid/error.bin",
        "protocol/vectors/valid/hello.bin",
        "protocol/vectors/valid/interaction-decision.bin",
        "protocol/vectors/valid/interaction-request.bin",
        "protocol/vectors/valid/interaction-result.bin",
        "protocol/vectors/valid/peer-list.bin",
        "protocol/vectors/valid/presence-update.bin",
        "protocol/vectors/valid/world-event.bin",
    };
    size_t index;

    for (index = 0; index < sizeof(paths) / sizeof(paths[0]); ++index) {
        uint8_t source[OMA_FRAME_MAX_BYTES];
        uint8_t encoded[OMA_FRAME_MAX_BYTES];
        oma_frame_t frame;
        size_t encoded_length = 0;
        const size_t source_length = read_fixture(paths[index], source, sizeof(source));

        if (source_length == 0U ||
            oma_protocol_decode(source, source_length, &frame) != OMA_PROTOCOL_OK ||
            oma_protocol_encode(&frame, encoded, sizeof(encoded), &encoded_length) != OMA_PROTOCOL_OK ||
            encoded_length != source_length ||
            memcmp(encoded, source, source_length) != 0) {
            fprintf(stderr, "FAIL valid vector %s\n", paths[index]);
            return 1;
        }
    }

    return 0;
}

static int test_rejects_all_invalid_vectors_with_exact_reasons(void)
{
    static const struct {
        const char *path;
        oma_protocol_status_t status;
    } cases[] = {
        {"protocol/vectors/invalid/bad-crc.bin", OMA_PROTOCOL_INVALID_CRC},
        {"protocol/vectors/invalid/bad-destination.bin", OMA_PROTOCOL_INVALID_DESTINATION},
        {"protocol/vectors/invalid/bad-flags.bin", OMA_PROTOCOL_INVALID_FLAGS},
        {"protocol/vectors/invalid/bad-length.bin", OMA_PROTOCOL_INVALID_LENGTH},
        {"protocol/vectors/invalid/bad-magic.bin", OMA_PROTOCOL_INVALID_MAGIC},
        {"protocol/vectors/invalid/bad-source.bin", OMA_PROTOCOL_INVALID_SOURCE},
        {"protocol/vectors/invalid/bad-version.bin", OMA_PROTOCOL_UNSUPPORTED_VERSION},
        {"protocol/vectors/invalid/malformed-payload.bin", OMA_PROTOCOL_MALFORMED_PAYLOAD},
        {"protocol/vectors/invalid/unknown-type.bin", OMA_PROTOCOL_UNKNOWN_MESSAGE_TYPE},
    };
    size_t index;

    for (index = 0; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        uint8_t source[OMA_FRAME_MAX_BYTES];
        oma_frame_t frame;
        const size_t source_length = read_fixture(cases[index].path, source, sizeof(source));
        const oma_protocol_status_t actual = oma_protocol_decode(source, source_length, &frame);

        if (source_length == 0U || actual != cases[index].status) {
            fprintf(stderr, "FAIL invalid vector %s expected=%d actual=%d\n",
                    cases[index].path, cases[index].status, actual);
            return 1;
        }
    }

    return 0;
}

static int test_reports_known_flag_error_before_unknown_type(void)
{
    uint8_t source[OMA_FRAME_MAX_BYTES];
    oma_frame_t frame;
    const size_t source_length = read_fixture(
        "protocol/vectors/valid/hello.bin",
        source,
        sizeof(source)
    );

    source[3] = 0x55U;
    source[4] = 0x80U;
    if (oma_protocol_decode(source, source_length, &frame) != OMA_PROTOCOL_INVALID_FLAGS) {
        fprintf(stderr, "FAIL validation order: flags before type\n");
        return 1;
    }

    return 0;
}

static int test_checks_magic_before_maximum_length(void)
{
    uint8_t source[OMA_FRAME_MAX_BYTES + 1U] = {0};
    oma_frame_t frame;

    if (oma_protocol_decode(source, sizeof(source), &frame) != OMA_PROTOCOL_INVALID_MAGIC) {
        fprintf(stderr, "FAIL validation order: magic before maximum length\n");
        return 1;
    }

    return 0;
}

int main(void)
{
    if (test_decodes_and_reencodes_hello_vector() != 0) {
        return 1;
    }

    if (test_decodes_and_reencodes_all_valid_vectors() != 0) {
        return 1;
    }

    if (test_rejects_all_invalid_vectors_with_exact_reasons() != 0) {
        return 1;
    }

    if (test_reports_known_flag_error_before_unknown_type() != 0) {
        return 1;
    }

    if (test_checks_magic_before_maximum_length() != 0) {
        return 1;
    }

    puts("PASS oma protocol shared vectors");
    return 0;
}
