#include <stdio.h>

#include "oma_boot_gate.h"

static int test_rejects_unsupported_target(void)
{
    const oma_boot_facts_t facts = {
        .target_is_esp32s3 = false,
        .flash_query_ok = true,
        .flash_bytes = OMA_EXPECTED_FLASH_BYTES,
        .psram_bytes = OMA_MINIMUM_PSRAM_BYTES,
    };

    if (oma_boot_gate_check(&facts) != OMA_BOOT_UNSUPPORTED_TARGET) {
        fprintf(stderr, "FAIL test_rejects_unsupported_target\n");
        return 1;
    }

    return 0;
}

static int test_rejects_flash_query_failure(void)
{
    const oma_boot_facts_t facts = {
        .target_is_esp32s3 = true,
        .flash_query_ok = false,
        .flash_bytes = OMA_EXPECTED_FLASH_BYTES,
        .psram_bytes = OMA_MINIMUM_PSRAM_BYTES,
    };

    if (oma_boot_gate_check(&facts) != OMA_BOOT_FLASH_QUERY_FAILED) {
        fprintf(stderr, "FAIL test_rejects_flash_query_failure\n");
        return 1;
    }

    return 0;
}

static int test_rejects_wrong_flash_size(void)
{
    const oma_boot_facts_t facts = {
        .target_is_esp32s3 = true,
        .flash_query_ok = true,
        .flash_bytes = 8U * 1024U * 1024U,
        .psram_bytes = OMA_MINIMUM_PSRAM_BYTES,
    };

    if (oma_boot_gate_check(&facts) != OMA_BOOT_UNSUPPORTED_FLASH) {
        fprintf(stderr, "FAIL test_rejects_wrong_flash_size\n");
        return 1;
    }

    return 0;
}

static int test_rejects_insufficient_psram(void)
{
    const oma_boot_facts_t facts = {
        .target_is_esp32s3 = true,
        .flash_query_ok = true,
        .flash_bytes = OMA_EXPECTED_FLASH_BYTES,
        .psram_bytes = OMA_MINIMUM_PSRAM_BYTES - 1U,
    };

    if (oma_boot_gate_check(&facts) != OMA_BOOT_INSUFFICIENT_PSRAM) {
        fprintf(stderr, "FAIL test_rejects_insufficient_psram\n");
        return 1;
    }

    return 0;
}

int main(void)
{
    if (test_rejects_unsupported_target() != 0) {
        return 1;
    }

    if (test_rejects_flash_query_failure() != 0) {
        return 1;
    }

    if (test_rejects_wrong_flash_size() != 0) {
        return 1;
    }

    if (test_rejects_insufficient_psram() != 0) {
        return 1;
    }

    puts("PASS oma boot gate tests");
    return 0;
}
