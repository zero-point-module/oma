#include "oma_ui.h"

#include "internal/oma_ui_internal.h"

#include <string.h>

typedef struct {
    bool initialized;
    lv_obj_t *root;
    lv_obj_t *header_id;
    oma_ui_intent_callback_t callback;
    void *callback_context;
    oma_ui_model_t model;
    bool model_valid;
    bool screen_active;
    oma_ui_scene_t active_scene;
    bool key_down[6];
} oma_ui_context_t;

static oma_ui_context_t ui;

static void leave_active_screen(void)
{
    if(!ui.screen_active) {
        return;
    }
    switch(ui.active_scene) {
        case OMA_UI_HOME_DISCONNECTED:
        case OMA_UI_HOME_CONNECTED:
            oma_screen_home_leave();
            break;
        case OMA_UI_PEER_SELECT:
            oma_screen_peer_select_leave();
            break;
        case OMA_UI_OUTGOING_PENDING:
            oma_screen_outgoing_leave();
            break;
        case OMA_UI_INCOMING_GREET:
            oma_screen_incoming_leave();
            break;
        case OMA_UI_RESULT_ACCEPTED:
        case OMA_UI_RESULT_REJECTED:
        case OMA_UI_RESULT_OTHER:
            oma_screen_result_leave();
            break;
        case OMA_UI_WORLD_MOOD_BOOST:
            oma_screen_world_event_leave();
            break;
        case OMA_UI_PROTOCOL_ERROR:
            oma_screen_error_leave();
            break;
        default:
            break;
    }
    ui.screen_active = false;
}

static bool enter_screen(oma_ui_scene_t scene, const oma_ui_model_t *model)
{
    switch(scene) {
        case OMA_UI_HOME_DISCONNECTED:
        case OMA_UI_HOME_CONNECTED:
            return oma_screen_home_enter(ui.root, model);
        case OMA_UI_PEER_SELECT:
            return oma_screen_peer_select_enter(ui.root, model);
        case OMA_UI_OUTGOING_PENDING:
            return oma_screen_outgoing_enter(ui.root, model);
        case OMA_UI_INCOMING_GREET:
            return oma_screen_incoming_enter(ui.root, model);
        case OMA_UI_RESULT_ACCEPTED:
        case OMA_UI_RESULT_REJECTED:
        case OMA_UI_RESULT_OTHER:
            return oma_screen_result_enter(ui.root, model);
        case OMA_UI_WORLD_MOOD_BOOST:
            return oma_screen_world_event_enter(ui.root, model);
        case OMA_UI_PROTOCOL_ERROR:
            return oma_screen_error_enter(ui.root, model);
        default:
            return false;
    }
}

static void update_screen(oma_ui_scene_t scene, const oma_ui_model_t *model)
{
    switch(scene) {
        case OMA_UI_HOME_DISCONNECTED:
        case OMA_UI_HOME_CONNECTED:
            oma_screen_home_update(model);
            break;
        case OMA_UI_PEER_SELECT:
            oma_screen_peer_select_update(model);
            break;
        case OMA_UI_OUTGOING_PENDING:
            oma_screen_outgoing_update(model);
            break;
        case OMA_UI_INCOMING_GREET:
            oma_screen_incoming_update(model);
            break;
        case OMA_UI_RESULT_ACCEPTED:
        case OMA_UI_RESULT_REJECTED:
        case OMA_UI_RESULT_OTHER:
            oma_screen_result_update(model);
            break;
        case OMA_UI_WORLD_MOOD_BOOST:
            oma_screen_world_event_update(model);
            break;
        case OMA_UI_PROTOCOL_ERROR:
            oma_screen_error_update(model);
            break;
        default:
            break;
    }
}

static bool update_header_id(const oma_ui_model_t *model)
{
    char id[24];

    if(model->scene == OMA_UI_HOME_DISCONNECTED ||
       model->scene == OMA_UI_HOME_CONNECTED) {
        return true;
    }
    if(ui.header_id == NULL) {
        ui.header_id = lv_label_create(ui.root);
        if(ui.header_id == NULL) {
            return false;
        }
        lv_obj_set_pos(ui.header_id, 197, 10);
        lv_obj_set_size(ui.header_id, 110, 16);
        lv_label_set_long_mode(ui.header_id, LV_LABEL_LONG_CLIP);
        lv_obj_set_style_text_align(ui.header_id, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_style_text_font(ui.header_id, &oma_ui_font_id, 0);
        lv_obj_set_style_text_color(
            ui.header_id, lv_color_hex(OMA_UI_COLOR_BRIGHT_HEX), 0);
    }
    if(!oma_ui_format_short_id(model->local_oma_id,
                               false,
                               id,
                               sizeof(id))) {
        return false;
    }
    if(strcmp(lv_label_get_text(ui.header_id), id) != 0) {
        lv_label_set_text(ui.header_id, id);
    }
    return true;
}

bool oma_ui_init(oma_ui_intent_callback_t callback, void *context)
{
    if(ui.initialized || callback == NULL || lv_display_get_default() == NULL) {
        return false;
    }

    ui.root = lv_obj_create(NULL);
    if(ui.root == NULL) {
        return false;
    }

    oma_ui_theme_apply_root(ui.root, false);

    ui.callback = callback;
    ui.callback_context = context;
    ui.initialized = true;
    lv_screen_load(ui.root);
    return true;
}

static bool profile_is_valid(oma_ui_profile_t profile)
{
    return profile >= OMA_UI_PROFILE_UNKNOWN &&
           profile <= OMA_UI_PROFILE_SAPO;
}

static bool presence_is_valid(oma_ui_presence_t presence)
{
    return presence >= OMA_UI_PRESENCE_OFFLINE &&
           presence <= OMA_UI_PRESENCE_BUSY;
}

bool oma_ui_sanitize_model(const oma_ui_model_t *source,
                           oma_ui_model_t *sanitized)
{
    uint8_t index;

    if(source == NULL || sanitized == NULL) {
        return false;
    }

    *sanitized = *source;
    if(sanitized->scene < OMA_UI_HOME_DISCONNECTED ||
       sanitized->scene > OMA_UI_PROTOCOL_ERROR) {
        sanitized->scene = OMA_UI_HOME_DISCONNECTED;
    }
    if(!profile_is_valid(sanitized->local_profile)) {
        sanitized->local_profile = OMA_UI_PROFILE_UNKNOWN;
    }
    if(sanitized->mood > 100U) {
        sanitized->mood = 100U;
    }
    if(sanitized->energy > 100U) {
        sanitized->energy = 100U;
    }
    if(!sanitized->battery_valid) {
        sanitized->battery_percent = 0U;
    }
    else if(sanitized->battery_percent > 100U) {
        sanitized->battery_percent = 100U;
    }
    if(sanitized->peer_count > OMA_UI_MAX_PEERS) {
        sanitized->peer_count = OMA_UI_MAX_PEERS;
    }
    if(sanitized->peer_count == 0U) {
        sanitized->selected_peer = 0U;
    }
    else if(sanitized->selected_peer >= sanitized->peer_count) {
        sanitized->selected_peer = sanitized->peer_count - 1U;
    }
    for(index = 0U; index < sanitized->peer_count; ++index) {
        if(!presence_is_valid(sanitized->peers[index].presence)) {
            sanitized->peers[index].presence = OMA_UI_PRESENCE_OFFLINE;
        }
        if(!profile_is_valid(sanitized->peers[index].profile)) {
            sanitized->peers[index].profile = OMA_UI_PROFILE_UNKNOWN;
        }
    }
    if(!sanitized->interaction_peer_valid) {
        sanitized->interaction_peer = (oma_ui_peer_t){0};
    }
    else {
        if(!presence_is_valid(sanitized->interaction_peer.presence)) {
            sanitized->interaction_peer.presence = OMA_UI_PRESENCE_OFFLINE;
        }
        if(!profile_is_valid(sanitized->interaction_peer.profile)) {
            sanitized->interaction_peer.profile = OMA_UI_PROFILE_UNKNOWN;
        }
    }
    if(sanitized->remaining_seconds > OMA_UI_MAX_COUNTDOWN_SECONDS) {
        sanitized->remaining_seconds = OMA_UI_MAX_COUNTDOWN_SECONDS;
    }
    if(sanitized->other_result < OMA_UI_RESULT_TIMEOUT ||
       sanitized->other_result > OMA_UI_RESULT_FAILED) {
        sanitized->other_result = OMA_UI_RESULT_FAILED;
    }
    return true;
}

static bool peers_equal(const oma_ui_peer_t *first, const oma_ui_peer_t *second)
{
    return first->presence == second->presence &&
           first->profile == second->profile &&
           memcmp(first->oma_id, second->oma_id, OMA_UI_OMA_ID_BYTES) == 0;
}

bool oma_ui_models_equal(const oma_ui_model_t *first,
                         const oma_ui_model_t *second)
{
    uint8_t index;

    if(first == NULL || second == NULL) {
        return false;
    }
    if(first->scene != second->scene ||
       first->local_profile != second->local_profile ||
       memcmp(first->local_oma_id,
              second->local_oma_id,
              OMA_UI_OMA_ID_BYTES) != 0 ||
       first->mood != second->mood || first->energy != second->energy ||
       first->friend_count != second->friend_count ||
       first->battery_valid != second->battery_valid ||
       first->battery_percent != second->battery_percent ||
       first->omaway_connected != second->omaway_connected ||
       first->peer_count != second->peer_count ||
       first->selected_peer != second->selected_peer ||
       first->interaction_peer_valid != second->interaction_peer_valid ||
       first->remaining_seconds != second->remaining_seconds ||
       first->other_result != second->other_result ||
       first->protocol_error_code != second->protocol_error_code ||
       first->world_sequence_gap != second->world_sequence_gap) {
        return false;
    }
    for(index = 0U; index < first->peer_count; ++index) {
        if(!peers_equal(&first->peers[index], &second->peers[index])) {
            return false;
        }
    }
    if(first->interaction_peer_valid &&
       !peers_equal(&first->interaction_peer, &second->interaction_peer)) {
        return false;
    }
    return true;
}

static bool scene_requires_reentry(const oma_ui_model_t *previous,
                                   const oma_ui_model_t *next)
{
    if(previous->scene != next->scene) {
        return true;
    }
    if(next->scene == OMA_UI_OUTGOING_PENDING ||
       next->scene == OMA_UI_INCOMING_GREET) {
        if(previous->interaction_peer_valid != next->interaction_peer_valid) {
            return true;
        }
        if(next->interaction_peer_valid &&
           !peers_equal(&previous->interaction_peer,
                        &next->interaction_peer)) {
            return true;
        }
    }
    if(next->scene == OMA_UI_WORLD_MOOD_BOOST &&
       previous->local_profile != next->local_profile) {
        return true;
    }
    return false;
}

void oma_ui_render(const oma_ui_model_t *model)
{
    oma_ui_model_t sanitized;
    bool changing_scene;

    if(!ui.initialized || ui.root == NULL ||
       !oma_ui_sanitize_model(model, &sanitized)) {
        return;
    }
    if(ui.model_valid && oma_ui_models_equal(&ui.model, &sanitized)) {
        return;
    }

    changing_scene = !ui.screen_active || !ui.model_valid ||
                     scene_requires_reentry(&ui.model, &sanitized);
    if(changing_scene) {
        leave_active_screen();
        lv_obj_clean(ui.root);
        ui.header_id = NULL;
        oma_ui_theme_apply_root(ui.root,
                                sanitized.scene == OMA_UI_PROTOCOL_ERROR);
        if(!oma_ui_theme_add_stars(
               ui.root, sanitized.scene == OMA_UI_PROTOCOL_ERROR)) {
            ui.model_valid = false;
            return;
        }
        if(sanitized.scene == OMA_UI_HOME_DISCONNECTED) {
            lv_obj_set_style_bg_color(ui.root,
                                      lv_color_hex(OMA_UI_COLOR_NIGHT_HEX),
                                      0);
        }
        if(!enter_screen(sanitized.scene, &sanitized)) {
            lv_obj_clean(ui.root);
            ui.header_id = NULL;
            ui.model_valid = false;
            return;
        }
        ui.active_scene = sanitized.scene;
        ui.screen_active = true;
        if(!update_header_id(&sanitized)) {
            leave_active_screen();
            lv_obj_clean(ui.root);
            ui.header_id = NULL;
            ui.model_valid = false;
            return;
        }
    }
    else {
        update_screen(sanitized.scene, &sanitized);
        if(!update_header_id(&sanitized)) {
            return;
        }
    }

    ui.model = sanitized;
    ui.model_valid = true;
}

static bool has_available_peer(void)
{
    uint8_t index;
    uint8_t peer_count = ui.model.peer_count;

    if(peer_count > OMA_UI_MAX_PEERS) {
        peer_count = OMA_UI_MAX_PEERS;
    }
    for(index = 0U; index < peer_count; ++index) {
        if(ui.model.peers[index].presence == OMA_UI_PRESENCE_ONLINE ||
           ui.model.peers[index].presence == OMA_UI_PRESENCE_BUSY) {
            return true;
        }
    }
    return false;
}

static bool selected_peer_available(void)
{
    const uint8_t index = ui.model.selected_peer;
    oma_ui_presence_t presence;

    if(index >= ui.model.peer_count || index >= OMA_UI_MAX_PEERS) {
        return false;
    }
    presence = ui.model.peers[index].presence;
    return presence == OMA_UI_PRESENCE_ONLINE ||
           presence == OMA_UI_PRESENCE_BUSY;
}

static void emit_intent(oma_ui_intent_t intent)
{
    ui.callback(intent, ui.callback_context);
}

void oma_ui_handle_key(oma_ui_key_t key, bool pressed)
{
    if(!ui.initialized || key < OMA_UI_KEY_UP || key > OMA_UI_KEY_CANCEL) {
        return;
    }

    oma_ui_component_set_key_pressed(ui.root, key, pressed);
    if(!pressed) {
        ui.key_down[key] = false;
        return;
    }
    if(ui.key_down[key]) {
        return;
    }
    ui.key_down[key] = true;
    if(!ui.model_valid) {
        return;
    }

    switch(ui.model.scene) {
        case OMA_UI_HOME_CONNECTED:
            if(key == OMA_UI_KEY_SELECT && ui.model.omaway_connected &&
               has_available_peer()) {
                emit_intent(OMA_UI_INTENT_OPEN_PEER_SELECT);
            }
            break;
        case OMA_UI_PEER_SELECT:
            if(key == OMA_UI_KEY_CANCEL) {
                emit_intent(OMA_UI_INTENT_DISMISS);
            }
            else if(ui.model.omaway_connected && ui.model.peer_count > 0U) {
                if(key == OMA_UI_KEY_UP || key == OMA_UI_KEY_LEFT) {
                    emit_intent(OMA_UI_INTENT_PREVIOUS_PEER);
                }
                else if(key == OMA_UI_KEY_DOWN || key == OMA_UI_KEY_RIGHT) {
                    emit_intent(OMA_UI_INTENT_NEXT_PEER);
                }
                else if(key == OMA_UI_KEY_SELECT &&
                        selected_peer_available()) {
                    emit_intent(OMA_UI_INTENT_SEND_GREET);
                }
            }
            break;
        case OMA_UI_INCOMING_GREET:
            if(ui.model.omaway_connected && ui.model.interaction_peer_valid &&
               key == OMA_UI_KEY_SELECT) {
                emit_intent(OMA_UI_INTENT_ACCEPT_GREET);
            }
            else if(ui.model.omaway_connected &&
                    ui.model.interaction_peer_valid &&
                    key == OMA_UI_KEY_CANCEL) {
                emit_intent(OMA_UI_INTENT_REJECT_GREET);
            }
            break;
        case OMA_UI_RESULT_ACCEPTED:
        case OMA_UI_RESULT_REJECTED:
        case OMA_UI_RESULT_OTHER:
            if(key == OMA_UI_KEY_SELECT || key == OMA_UI_KEY_CANCEL) {
                emit_intent(OMA_UI_INTENT_DISMISS);
            }
            break;
        case OMA_UI_WORLD_MOOD_BOOST:
        case OMA_UI_PROTOCOL_ERROR:
            if(key == OMA_UI_KEY_CANCEL) {
                emit_intent(OMA_UI_INTENT_DISMISS);
            }
            break;
        case OMA_UI_HOME_DISCONNECTED:
        case OMA_UI_OUTGOING_PENDING:
        default:
            break;
    }
}

void oma_ui_deinit(void)
{
    if(!ui.initialized) {
        return;
    }

    leave_active_screen();
    if(ui.root != NULL) {
        lv_obj_delete(ui.root);
    }
    ui = (oma_ui_context_t){0};
}
