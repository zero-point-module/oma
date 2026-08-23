#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lvgl.h"
#include "oma_ui.h"
#include "internal/oma_ui_internal.h"

static unsigned intent_count;
static oma_ui_intent_t last_intent;

static void capture_intent(oma_ui_intent_t intent, void *context)
{
    (void)context;
    ++intent_count;
    last_intent = intent;
}

static void reset_intents(void)
{
    intent_count = 0U;
    last_intent = OMA_UI_INTENT_DISMISS;
}

static lv_obj_t *find_key_hint(lv_obj_t *object, oma_ui_key_t key)
{
    const void *marker = oma_ui_key_marker(key);
    uint32_t index;

    if(!lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN) &&
       lv_obj_get_user_data(object) == marker) {
        return object;
    }
    for(index = 0U; index < lv_obj_get_child_count(object); ++index) {
        lv_obj_t *found = find_key_hint(
            lv_obj_get_child(object, (int32_t)index), key);
        if(found != NULL) {
            return found;
        }
    }
    return NULL;
}

static int expect_tactile_intent(oma_ui_key_t key,
                                 const char *hint_text,
                                 oma_ui_intent_t expected)
{
    lv_obj_t *hint = find_key_hint(lv_screen_active(), key);
    int failed = 0;

    reset_intents();
    if(hint == NULL) {
        fprintf(stderr, "missing tactile hint: %s\n", hint_text);
        return 1;
    }
    oma_ui_handle_key(key, true);
    if(lv_obj_get_style_translate_y(hint, LV_PART_MAIN) != 2 ||
       lv_obj_get_style_shadow_width(hint, LV_PART_MAIN) != 0) {
        fprintf(stderr, "hint did not depress: %s\n", hint_text);
        failed = 1;
    }
    oma_ui_handle_key(key, true);
    oma_ui_handle_key(key, false);
    if(lv_obj_get_style_translate_y(hint, LV_PART_MAIN) != 0 ||
       lv_obj_get_style_shadow_width(hint, LV_PART_MAIN) != 2 ||
       intent_count != 1U || last_intent != expected) {
        fprintf(stderr, "hint release or intent failed: %s\n", hint_text);
        failed = 1;
    }
    return failed;
}

static int expect_intent(oma_ui_key_t key, oma_ui_intent_t expected)
{
    reset_intents();
    oma_ui_handle_key(key, true);
    oma_ui_handle_key(key, true);
    oma_ui_handle_key(key, false);
    if(intent_count != 1U || last_intent != expected) {
        fprintf(stderr,
                "expected one intent %d for key %d, got count=%u last=%d\n",
                (int)expected,
                (int)key,
                intent_count,
                (int)last_intent);
        return 1;
    }
    return 0;
}

static int expect_no_intent(oma_ui_key_t key)
{
    reset_intents();
    oma_ui_handle_key(key, true);
    oma_ui_handle_key(key, false);
    if(intent_count != 0U) {
        fprintf(stderr,
                "expected no intent for key %d, got count=%u last=%d\n",
                (int)key,
                intent_count,
                (int)last_intent);
        return 1;
    }
    return 0;
}

int main(void)
{
    lv_display_t *display;
    oma_ui_model_t model = {0};
    int failed = 0;

    lv_init();
    display = lv_display_create(320, 240);
    if(display == NULL || !oma_ui_init(capture_intent, NULL)) {
        fprintf(stderr, "test setup failed\n");
        return EXIT_FAILURE;
    }

    model.scene = OMA_UI_HOME_CONNECTED;
    model.omaway_connected = true;
    oma_ui_render(&model);
    failed |= expect_no_intent(OMA_UI_KEY_SELECT);

    model.peer_count = 1U;
    model.peers[0].presence = OMA_UI_PRESENCE_ONLINE;
    model.omaway_connected = false;
    oma_ui_render(&model);
    failed |= expect_no_intent(OMA_UI_KEY_SELECT);
    model.omaway_connected = true;
    oma_ui_render(&model);
    failed |= expect_tactile_intent(OMA_UI_KEY_SELECT,
                                    "SELECT  CHOOSE PEER",
                                    OMA_UI_INTENT_OPEN_PEER_SELECT);

    model.scene = OMA_UI_PEER_SELECT;
    model.omaway_connected = false;
    oma_ui_render(&model);
    failed |= expect_no_intent(OMA_UI_KEY_DOWN);
    failed |= expect_no_intent(OMA_UI_KEY_SELECT);
    failed |= expect_intent(OMA_UI_KEY_CANCEL, OMA_UI_INTENT_DISMISS);
    model.omaway_connected = true;
    oma_ui_render(&model);
    failed |= expect_intent(OMA_UI_KEY_DOWN, OMA_UI_INTENT_NEXT_PEER);
    failed |= expect_intent(OMA_UI_KEY_RIGHT, OMA_UI_INTENT_NEXT_PEER);
    failed |= expect_intent(OMA_UI_KEY_UP, OMA_UI_INTENT_PREVIOUS_PEER);
    failed |= expect_intent(OMA_UI_KEY_LEFT, OMA_UI_INTENT_PREVIOUS_PEER);
    failed |= expect_intent(OMA_UI_KEY_SELECT, OMA_UI_INTENT_SEND_GREET);
    failed |= expect_tactile_intent(OMA_UI_KEY_CANCEL,
                                    "CANCEL  BACK",
                                    OMA_UI_INTENT_DISMISS);
    model.peers[0].presence = OMA_UI_PRESENCE_OFFLINE;
    oma_ui_render(&model);
    failed |= expect_no_intent(OMA_UI_KEY_SELECT);
    model.peers[0].presence = OMA_UI_PRESENCE_ONLINE;
    oma_ui_render(&model);

    model.scene = OMA_UI_INCOMING_GREET;
    model.interaction_peer_valid = false;
    oma_ui_render(&model);
    failed |= expect_no_intent(OMA_UI_KEY_SELECT);
    failed |= expect_no_intent(OMA_UI_KEY_CANCEL);
    model.interaction_peer_valid = true;
    model.omaway_connected = false;
    oma_ui_render(&model);
    failed |= expect_no_intent(OMA_UI_KEY_SELECT);
    failed |= expect_no_intent(OMA_UI_KEY_CANCEL);
    model.omaway_connected = true;
    oma_ui_render(&model);
    failed |= expect_tactile_intent(OMA_UI_KEY_SELECT,
                                    "SELECT / ACCEPT",
                                    OMA_UI_INTENT_ACCEPT_GREET);
    failed |= expect_intent(OMA_UI_KEY_CANCEL, OMA_UI_INTENT_REJECT_GREET);

    model.scene = OMA_UI_RESULT_ACCEPTED;
    oma_ui_render(&model);
    failed |= expect_intent(OMA_UI_KEY_SELECT, OMA_UI_INTENT_DISMISS);
    failed |= expect_tactile_intent(OMA_UI_KEY_CANCEL,
                                    "CANCEL / DISMISS",
                                    OMA_UI_INTENT_DISMISS);

    model.scene = OMA_UI_PROTOCOL_ERROR;
    oma_ui_render(&model);
    failed |= expect_no_intent(OMA_UI_KEY_SELECT);
    failed |= expect_tactile_intent(OMA_UI_KEY_CANCEL,
                                    "CANCEL / DISMISS",
                                    OMA_UI_INTENT_DISMISS);

    model.scene = OMA_UI_OUTGOING_PENDING;
    oma_ui_render(&model);
    failed |= expect_no_intent(OMA_UI_KEY_CANCEL);

    oma_ui_deinit();
    lv_display_delete(display);
    lv_deinit();
    return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
