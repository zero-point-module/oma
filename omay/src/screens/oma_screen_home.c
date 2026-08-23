#include "internal/oma_ui_internal.h"

#include <stdio.h>
#include <string.h>

static struct {
    lv_obj_t *root;
    lv_obj_t *eyebrow;
    lv_obj_t *title;
    lv_obj_t *status;
    lv_obj_t *profile_image;
    lv_obj_t *unknown;
    lv_obj_t *mood;
    lv_obj_t *energy;
    lv_obj_t *friends;
    lv_obj_t *local_id;
    lv_obj_t *connection_note;
    lv_obj_t *hint;
    oma_ui_sigil_t sigil;
    oma_ui_weather_t weather;
} home;

static void style_label(lv_obj_t *label, const lv_font_t *font, uint32_t color)
{
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
}

static bool has_available_peer(const oma_ui_model_t *model)
{
    uint8_t index;
    uint8_t count = model->peer_count > OMA_UI_MAX_PEERS ?
                    OMA_UI_MAX_PEERS : model->peer_count;
    for(index = 0U; index < count; ++index) {
        if(model->peers[index].presence != OMA_UI_PRESENCE_OFFLINE) {
            return true;
        }
    }
    return false;
}

static void update_home(const oma_ui_model_t *model)
{
    char id[32];
    char value[32];
    const lv_image_dsc_t *asset;
    const bool connected = model->scene == OMA_UI_HOME_CONNECTED;

    oma_ui_label_set_text_if_changed(home.status, connected ? "LINKED" : "OFFLINE");
    oma_ui_obj_set_text_color_if_changed(home.status,
                                         connected ? OMA_UI_COLOR_GREEN_HEX :
                                                     OMA_UI_COLOR_MID_HEX);
    (void)snprintf(value, sizeof(value), OMA_UI_SYMBOL_MOOD " %u\nMOOD",
                   (unsigned)model->mood);
    oma_ui_label_set_text_if_changed(home.mood, value);
    (void)snprintf(value, sizeof(value), LV_SYMBOL_CHARGE " %u\nENERGY",
                   (unsigned)model->energy);
    oma_ui_label_set_text_if_changed(home.energy, value);
    (void)snprintf(value, sizeof(value), OMA_UI_SYMBOL_FRIENDS " %u\nFRIENDS",
                   (unsigned)model->friend_count);
    oma_ui_label_set_text_if_changed(home.friends, value);
    (void)oma_ui_format_short_id(model->local_oma_id, false, id, sizeof(id));
    oma_ui_label_set_text_if_changed(home.local_id, id);
    oma_ui_label_set_text_if_changed(home.connection_note,
                                     connected ? "your signal" : "Omaway offline");

    asset = oma_ui_asset_for_profile(model->local_profile, 128U);
    oma_ui_image_set_src_if_changed(home.profile_image, asset);
    oma_ui_obj_set_hidden(home.profile_image, asset == NULL);
    oma_ui_obj_set_hidden(home.unknown, asset != NULL);

    oma_ui_sigil_update(&home.sigil, model->local_oma_id);
    oma_ui_weather_update(&home.weather, model->mood, model->energy);
    oma_ui_obj_set_hidden(home.hint, !(connected && has_available_peer(model)));
}

bool oma_screen_home_enter(lv_obj_t *root, const oma_ui_model_t *model)
{
    if(root == NULL || model == NULL || home.root != NULL) {
        return false;
    }
    home.root = root;
    home.eyebrow = lv_label_create(root);
    home.title = lv_label_create(root);
    home.status = lv_label_create(root);
    home.profile_image = lv_image_create(root);
    home.unknown = lv_label_create(root);
    home.mood = lv_label_create(root);
    home.energy = lv_label_create(root);
    home.friends = lv_label_create(root);
    home.local_id = lv_label_create(root);
    home.connection_note = lv_label_create(root);
    home.hint = oma_ui_component_create_hint(root, "SELECT Peers",
                                             OMA_UI_COLOR_GOLD_HEX, true,
                                             OMA_UI_KEY_SELECT);
    if(home.eyebrow == NULL || home.title == NULL || home.status == NULL ||
       home.profile_image == NULL || home.unknown == NULL || home.mood == NULL ||
       home.energy == NULL || home.friends == NULL || home.local_id == NULL ||
       home.connection_note == NULL || home.hint == NULL ||
       !oma_ui_weather_create(root, &home.weather, 52, 87) ||
       !oma_ui_sigil_create(root, &home.sigil, 258, 42, OMA_UI_COLOR_GOLD_HEX)) {
        oma_screen_home_leave();
        return false;
    }

    lv_label_set_text(home.eyebrow, "NIGHT SIGNAL");
    lv_label_set_text(home.title, "Omay");
    lv_label_set_text(home.unknown, "UNKNOWN\nOMA");
    style_label(home.eyebrow, &lv_font_montserrat_10, OMA_UI_COLOR_MID_HEX);
    style_label(home.title, OMA_UI_FONT_DISPLAY, OMA_UI_COLOR_TEXT_HEX);
    style_label(home.status, &lv_font_montserrat_10, OMA_UI_COLOR_MID_HEX);
    style_label(home.unknown, &lv_font_montserrat_12, OMA_UI_COLOR_MID_HEX);
    style_label(home.mood, &oma_ui_font_stats, OMA_UI_COLOR_TEXT_HEX);
    style_label(home.energy, &oma_ui_font_stats, OMA_UI_COLOR_TEXT_HEX);
    style_label(home.friends, &oma_ui_font_stats, OMA_UI_COLOR_TEXT_HEX);
    style_label(home.local_id, &oma_ui_font_id, OMA_UI_COLOR_MID_HEX);
    style_label(home.connection_note, &lv_font_montserrat_10, OMA_UI_COLOR_MID_HEX);
    lv_obj_set_pos(home.eyebrow, 12, 4);
    lv_obj_set_pos(home.title, 12, 14);
    lv_obj_set_pos(home.status, 248, 8);
    lv_obj_set_width(home.status, 60);
    lv_obj_set_style_text_align(home.status, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(home.profile_image, 20, 55);
    lv_obj_set_pos(home.unknown, 38, 104);
    lv_obj_set_width(home.unknown, 92);
    lv_obj_set_style_text_align(home.unknown, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(home.mood, 170, 67);
    lv_obj_set_pos(home.energy, 218, 107);
    lv_obj_set_pos(home.friends, 168, 147);
    lv_obj_set_pos(home.local_id, 186, 181);
    lv_obj_set_pos(home.connection_note, 186, 195);
    lv_obj_set_size(home.hint, 112, 26);
    lv_obj_set_pos(home.hint, 200, 209);
    update_home(model);
    return true;
}

void oma_screen_home_update(const oma_ui_model_t *model)
{
    if(home.root != NULL && model != NULL) {
        update_home(model);
    }
}

void oma_screen_home_leave(void)
{
    (void)memset(&home, 0, sizeof(home));
}
