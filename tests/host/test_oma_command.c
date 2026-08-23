#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "oma_command.h"

#define CHECK(condition, name) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "FAIL %s line=%d\n", name, __LINE__); \
            return 1; \
        } \
    } while (0)

typedef struct {
    unsigned int calls;
    bool succeed;
    oma_persisted_state_t state;
} persist_probe_t;

static bool persist_probe(void *context, const oma_persisted_state_t *state)
{
    persist_probe_t *probe = context;
    ++probe->calls;
    probe->state = *state;
    return probe->succeed;
}

static size_t read_fixture(const char *path, uint8_t *buffer, size_t capacity)
{
    FILE *file = fopen(path, "rb");
    size_t length;

    if (file == NULL) {
        return 0U;
    }
    length = fread(buffer, 1U, capacity, file);
    fclose(file);
    return length;
}

static int test_persist_failure_keeps_live_core_and_returns_internal_error(void)
{
    static const uint8_t oma_id[OMA_ID_BYTES] = {
        0x10U, 0x11U, 0x12U, 0x13U, 0x14U, 0x15U, 0x16U, 0x17U,
        0x18U, 0x19U, 0x1aU, 0x1bU, 0x1cU, 0x1dU, 0x1eU, 0x1fU,
    };
    static const uint8_t response_id[OMA_MESSAGE_ID_BYTES] = {
        0xaaU, 0xbbU, 0xccU, 0xddU, 0x00U, 0x00U, 0x00U, 0x01U,
    };
    uint8_t wire[OMA_FRAME_MAX_BYTES];
    size_t wire_length;
    oma_frame_t command;
    oma_core_t live;
    oma_core_t before;
    oma_command_workspace_t workspace;
    oma_core_effects_t effects;
    persist_probe_t probe = {.succeed = false};

    wire_length = read_fixture("protocol/vectors/valid/world-event.bin", wire, sizeof(wire));
    CHECK(oma_protocol_decode(wire, wire_length, &command) == OMA_PROTOCOL_OK,
          "decode world event");
    CHECK(oma_core_init(&live, oma_id) == OMA_CORE_OK, "initialize live core");
    before = live;
    CHECK(oma_command_apply(&live, &command, 10U, response_id,
              persist_probe, &probe, &workspace, &effects) == OMA_COMMAND_PERSIST_FAILED,
          "persistence failure status");
    CHECK(probe.calls == 1U && probe.state.mood == 60U &&
          probe.state.last_world_sequence == 1U,
          "persistence candidate state");
    CHECK(memcmp(&live, &before, sizeof(live)) == 0,
          "persistence failure leaves complete live core unchanged");
    CHECK(effects.frame_count == 1U && effects.frames[0].type == OMA_MESSAGE_ERROR &&
          effects.frames[0].payload[24] == 0x00U &&
          effects.frames[0].payload[25] == 0x10U &&
          effects.frames[0].payload[26] == 0U && !effects.summary.valid,
          "persistence failure internal error");
    return 0;
}

static int test_persist_success_commits_before_applied_ack(void)
{
    static const uint8_t oma_id[OMA_ID_BYTES] = {
        0x20U, 0x21U, 0x22U, 0x23U, 0x24U, 0x25U, 0x26U, 0x27U,
        0x28U, 0x29U, 0x2aU, 0x2bU, 0x2cU, 0x2dU, 0x2eU, 0x2fU,
    };
    static const uint8_t response_id[OMA_MESSAGE_ID_BYTES] = {
        0xaaU, 0xbbU, 0xccU, 0xddU, 0x00U, 0x00U, 0x00U, 0x02U,
    };
    uint8_t wire[OMA_FRAME_MAX_BYTES];
    size_t wire_length;
    oma_frame_t command;
    oma_core_t live;
    oma_command_workspace_t workspace;
    oma_core_effects_t effects;
    persist_probe_t probe = {.succeed = true};

    wire_length = read_fixture("protocol/vectors/valid/world-event.bin", wire, sizeof(wire));
    CHECK(oma_protocol_decode(wire, wire_length, &command) == OMA_PROTOCOL_OK,
          "decode successful world event");
    CHECK(oma_core_init(&live, oma_id) == OMA_CORE_OK, "initialize successful core");
    CHECK(oma_command_apply(&live, &command, 10U, response_id,
              persist_probe, &probe, &workspace, &effects) == OMA_COMMAND_OK,
          "persistence success status");
    CHECK(probe.calls == 1U && live.mood == 60U && live.last_world_sequence == 1U,
          "persistence success commits candidate");
    CHECK(effects.frame_count == 1U && effects.frames[0].type == OMA_MESSAGE_ACK &&
          effects.frames[0].payload[24] == 0x01U,
          "persistence success applied ack");
    return 0;
}

static int test_transient_request_skips_persistence(void)
{
    static const uint8_t response_id[OMA_MESSAGE_ID_BYTES] = {
        0xaaU, 0xbbU, 0xccU, 0xddU, 0x00U, 0x00U, 0x00U, 0x03U,
    };
    uint8_t wire[OMA_FRAME_MAX_BYTES];
    size_t wire_length;
    oma_frame_t command;
    oma_core_t live;
    oma_command_workspace_t workspace;
    oma_core_effects_t effects;
    persist_probe_t probe = {.succeed = true};

    wire_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin", wire, sizeof(wire));
    CHECK(oma_protocol_decode(wire, wire_length, &command) == OMA_PROTOCOL_OK,
          "decode transient request");
    CHECK(oma_core_init(&live, command.destination_id) == OMA_CORE_OK,
          "initialize transient core");
    CHECK(oma_command_apply(&live, &command, 10U, response_id,
              persist_probe, &probe, &workspace, &effects) == OMA_COMMAND_OK,
          "transient command status");
    CHECK(probe.calls == 0U && live.state == OMA_CORE_ACTIVE &&
          effects.frame_count == 1U && effects.frames[0].type == OMA_MESSAGE_ACK &&
          effects.frames[0].payload[24] == 0x00U,
          "transient request commits without persistence");
    return 0;
}

static int test_ack_required_wrong_destination_returns_error_without_mutation(void)
{
    static const uint8_t response_id[OMA_MESSAGE_ID_BYTES] = {
        0xaaU, 0xbbU, 0xccU, 0xddU, 0x00U, 0x00U, 0x00U, 0x04U,
    };
    uint8_t wire[OMA_FRAME_MAX_BYTES];
    size_t wire_length;
    oma_frame_t command;
    oma_core_t live;
    oma_core_t before;
    oma_command_workspace_t workspace;
    oma_core_effects_t effects;
    persist_probe_t probe = {.succeed = true};

    wire_length = read_fixture(
        "protocol/vectors/valid/interaction-request.bin", wire, sizeof(wire));
    CHECK(oma_protocol_decode(wire, wire_length, &command) == OMA_PROTOCOL_OK,
          "decode rejected request");
    CHECK(oma_core_init(&live, command.destination_id) == OMA_CORE_OK,
          "initialize rejected core");
    before = live;
    command.destination_id[0] ^= 0xffU;
    CHECK(oma_command_apply(&live, &command, 10U, response_id,
              persist_probe, &probe, &workspace, &effects) == OMA_COMMAND_ERROR_RESPONSE,
          "rejected command response status");
    CHECK(probe.calls == 0U && memcmp(&live, &before, sizeof(live)) == 0,
          "rejected command leaves live core unchanged");
    CHECK(effects.frame_count == 1U && effects.frames[0].type == OMA_MESSAGE_ERROR &&
          effects.frames[0].payload[24] == 0x00U &&
          effects.frames[0].payload[25] == 0x07U,
          "rejected command invalid destination error");
    return 0;
}

int main(void)
{
    if (test_persist_failure_keeps_live_core_and_returns_internal_error() != 0 ||
        test_persist_success_commits_before_applied_ack() != 0 ||
        test_transient_request_skips_persistence() != 0 ||
        test_ack_required_wrong_destination_returns_error_without_mutation() != 0) {
        return 1;
    }
    puts("PASS oma command transaction");
    return 0;
}
