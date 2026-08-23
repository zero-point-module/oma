#ifndef OMA_GATT_POLL_DISPATCH_H
#define OMA_GATT_POLL_DISPATCH_H

#include <stdbool.h>

#include "oma_gatt_controller.h"

typedef struct {
    bool schedule_notification;
    bool receive_expired;
    bool ack_timeout;
} oma_gatt_poll_action_t;

oma_gatt_poll_action_t oma_gatt_poll_action(oma_gatt_result_t result);

#endif
