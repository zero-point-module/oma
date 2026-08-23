#include "oma_gatt_poll_dispatch.h"

oma_gatt_poll_action_t oma_gatt_poll_action(oma_gatt_result_t result)
{
    oma_gatt_poll_action_t action = {0};

    switch (result) {
        case OMA_GATT_MORE:
            action.schedule_notification = true;
            break;
        case OMA_GATT_ACK_TIMEOUT:
            action.schedule_notification = true;
            action.ack_timeout = true;
            break;
        case OMA_GATT_EXPIRED:
            action.receive_expired = true;
            break;
        default:
            break;
    }
    return action;
}
