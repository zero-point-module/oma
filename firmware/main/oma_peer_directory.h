#ifndef OMA_PEER_DIRECTORY_H
#define OMA_PEER_DIRECTORY_H

#include <stdbool.h>
#include <stdint.h>

#include "oma_protocol.h"

typedef enum {
    OMA_PEER_DIRECTORY_APPLIED = 0,
    OMA_PEER_DIRECTORY_NOT_HANDLED,
    OMA_PEER_DIRECTORY_REJECTED,
    OMA_PEER_DIRECTORY_INVALID_ARGUMENT,
} oma_peer_directory_status_t;

typedef struct {
    uint8_t oma_id[OMA_ID_BYTES];
    uint8_t presence;
} oma_peer_entry_t;

typedef struct {
    uint8_t count;
    uint8_t selected;
    oma_peer_entry_t peers[OMA_MAX_PEERS];
} oma_peer_directory_t;

void oma_peer_directory_init(oma_peer_directory_t *directory);

oma_peer_directory_status_t oma_peer_directory_apply(
    oma_peer_directory_t *directory,
    const uint8_t local_oma_id[OMA_ID_BYTES],
    const oma_frame_t *frame
);

bool oma_peer_directory_select_next(oma_peer_directory_t *directory);
bool oma_peer_directory_select_previous(oma_peer_directory_t *directory);

#endif
