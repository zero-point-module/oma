#include <stdio.h>

#include "oma_gatt_poll_dispatch.h"

#define CHECK(condition, name) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "FAIL %s line=%d\n", name, __LINE__); \
            return 1; \
        } \
    } while (0)

int main(void)
{
    oma_gatt_poll_action_t action;

    action = oma_gatt_poll_action(OMA_GATT_OK);
    CHECK(!action.schedule_notification && !action.receive_expired &&
          !action.ack_timeout, "OK has no action");

    action = oma_gatt_poll_action(OMA_GATT_MORE);
    CHECK(action.schedule_notification && !action.receive_expired &&
          !action.ack_timeout, "retry schedules notification");

    action = oma_gatt_poll_action(OMA_GATT_ACK_TIMEOUT);
    CHECK(action.schedule_notification && !action.receive_expired &&
          action.ack_timeout, "terminal ACK timeout advances queue");

    action = oma_gatt_poll_action(OMA_GATT_EXPIRED);
    CHECK(!action.schedule_notification && action.receive_expired &&
          !action.ack_timeout, "receive expiry is reported");

    puts("PASS oma GATT poll dispatcher");
    return 0;
}
