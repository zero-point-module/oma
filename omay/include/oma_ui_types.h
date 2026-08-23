#ifndef OMA_UI_TYPES_H
#define OMA_UI_TYPES_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    OMA_UI_HOME_DISCONNECTED = 0,
    OMA_UI_HOME_CONNECTED,
    OMA_UI_PEER_SELECT,
    OMA_UI_OUTGOING_PENDING,
    OMA_UI_INCOMING_GREET,
    OMA_UI_RESULT_ACCEPTED,
    OMA_UI_RESULT_REJECTED,
    OMA_UI_RESULT_OTHER,
    OMA_UI_WORLD_MOOD_BOOST,
    OMA_UI_PROTOCOL_ERROR
} oma_ui_scene_t;

typedef enum {
    OMA_UI_PRESENCE_OFFLINE = 0,
    OMA_UI_PRESENCE_ONLINE,
    OMA_UI_PRESENCE_BUSY
} oma_ui_presence_t;

typedef enum {
    OMA_UI_RESULT_TIMEOUT = 0,
    OMA_UI_RESULT_UNAVAILABLE,
    OMA_UI_RESULT_FAILED
} oma_ui_other_result_t;

typedef enum {
    OMA_UI_KEY_UP = 0,
    OMA_UI_KEY_DOWN,
    OMA_UI_KEY_LEFT,
    OMA_UI_KEY_RIGHT,
    OMA_UI_KEY_SELECT,
    OMA_UI_KEY_CANCEL
} oma_ui_key_t;

typedef enum {
    OMA_UI_INTENT_OPEN_PEER_SELECT = 0,
    OMA_UI_INTENT_PREVIOUS_PEER,
    OMA_UI_INTENT_NEXT_PEER,
    OMA_UI_INTENT_SEND_GREET,
    OMA_UI_INTENT_ACCEPT_GREET,
    OMA_UI_INTENT_REJECT_GREET,
    OMA_UI_INTENT_DISMISS
} oma_ui_intent_t;

typedef enum {
    OMA_UI_PROFILE_UNKNOWN = 0,
    OMA_UI_PROFILE_BUNNY,
    OMA_UI_PROFILE_CARPINCHO,
    OMA_UI_PROFILE_DWARF,
    OMA_UI_PROFILE_SAPO
} oma_ui_profile_t;

#define OMA_UI_MAX_PEERS 8U
#define OMA_UI_OMA_ID_BYTES 16U
#define OMA_UI_MAX_COUNTDOWN_SECONDS 15U

typedef struct {
    uint8_t oma_id[OMA_UI_OMA_ID_BYTES];
    oma_ui_presence_t presence;
    oma_ui_profile_t profile;
} oma_ui_peer_t;

typedef struct {
    oma_ui_scene_t scene;
    oma_ui_profile_t local_profile;
    uint8_t local_oma_id[OMA_UI_OMA_ID_BYTES];
    uint8_t mood;
    uint8_t energy;
    uint16_t friend_count;
    bool battery_valid;
    uint8_t battery_percent;
    bool omaway_connected;
    uint8_t peer_count;
    uint8_t selected_peer;
    oma_ui_peer_t peers[OMA_UI_MAX_PEERS];
    bool interaction_peer_valid;
    oma_ui_peer_t interaction_peer;
    uint8_t remaining_seconds;
    oma_ui_other_result_t other_result;
    uint16_t protocol_error_code;
    bool world_sequence_gap;
} oma_ui_model_t;

#ifdef __cplusplus
}
#endif

#endif
