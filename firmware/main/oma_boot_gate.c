#include "oma_boot_gate.h"

oma_boot_status_t oma_boot_gate_check(const oma_boot_facts_t *facts)
{
    if (!facts->target_is_esp32s3) {
        return OMA_BOOT_UNSUPPORTED_TARGET;
    }

    if (!facts->flash_query_ok) {
        return OMA_BOOT_FLASH_QUERY_FAILED;
    }

    if (facts->flash_bytes != OMA_EXPECTED_FLASH_BYTES) {
        return OMA_BOOT_UNSUPPORTED_FLASH;
    }

    if (facts->psram_bytes < OMA_MINIMUM_PSRAM_BYTES) {
        return OMA_BOOT_INSUFFICIENT_PSRAM;
    }

    return OMA_BOOT_READY;
}
