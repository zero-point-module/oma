#ifndef OMA_BOOT_GATE_H
#define OMA_BOOT_GATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define OMA_EXPECTED_FLASH_BYTES (16U * 1024U * 1024U)
#define OMA_MINIMUM_PSRAM_BYTES (7U * 1024U * 1024U)

typedef struct {
    bool target_is_esp32s3;
    bool flash_query_ok;
    uint32_t flash_bytes;
    size_t psram_bytes;
} oma_boot_facts_t;

typedef enum {
    OMA_BOOT_READY = 0,
    OMA_BOOT_UNSUPPORTED_TARGET,
    OMA_BOOT_FLASH_QUERY_FAILED,
    OMA_BOOT_UNSUPPORTED_FLASH,
    OMA_BOOT_INSUFFICIENT_PSRAM,
} oma_boot_status_t;

oma_boot_status_t oma_boot_gate_check(const oma_boot_facts_t *facts);

#endif
