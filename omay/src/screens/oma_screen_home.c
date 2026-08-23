#include "internal/oma_ui_internal.h"

#include <stdio.h>
#include <string.h>

static struct {
    lv_obj_t *root;
    lv_obj_t *title;
    lv_obj_t *status;
    lv_obj_t *profile_image;
    lv_obj_t *unknown;
    lv_obj_t *stats_panel;
    lv_obj_t *local_id;
    lv_obj_t *stats;
    lv_obj_t *battery;
    lv_obj_t *hint;
} home;

static void set_label_style(lv_obj_t *label, const lv_font_t *font,
                            uint32_t color)
{
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
}

static bool has_available_peer(const oma_ui_model_t *model)
{
    uint8_t index;
    uint8_t count = model->peer_count;
    if(count > OMA_UI_MAX_PEERS) {
        count = OMA_UI_MAX_PEERS;
    }
    for(index = 0U; index < count; ++index) {
        if(model->peers[index].presence == OMA_UI_PRESENCE_ONLINE ||
           model->peers[index].presence == OMA_UI_PRESENCE_BUSY) {
            return true;
        }
    }
    return false;
}

static void update_home(const oma_ui_model_t *model)
{
    char id[32];
    char stats[64];
    char battery[24];
    const lv_image_dsc_t *asset;
    const bool connected = model->scene == OMA_UI_HOME_CONNECTED;

    oma_ui_label_set_text_if_changed(home.title, "OMAY");
    oma_ui_label_set_text_if_changed(
        home.status, connected ? "CONNECTED" : "DISCONNECTED");
    (void)oma_ui_format_short_id(model->local_oma_id, false, id, sizeof(id));
    oma_ui_label_set_text_if_changed(home.local_id, id);
    (void)snprintf(stats,
                   sizeof(stats),
                   OMA_UI_SYMBOL_MOOD " %u   " LV_SYMBOL_CHARGE " %u\n"
                   OMA_UI_SYMBOL_FRIENDS " %u",
                   (unsigned)model->mood,
                   (unsigned)model->energy,
                   (unsigned)model->friend_count);
    oma_ui_label_set_text_if_changed(home.stats, stats);

    asset = oma_ui_asset_for_profile(model->local_profile, 128U);
    if(asset != NULL) {
        oma_ui_image_set_src_if_changed(home.profile_image, asset);
        oma_ui_obj_set_hidden(home.profile_image, false);
        oma_ui_obj_set_hidden(home.unknown, true);
    }
    else {
        oma_ui_image_set_src_if_changed(home.profile_image, NULL);
        oma_ui_obj_set_hidden(home.profile_image, true);
        oma_ui_obj_set_hidden(home.unknown, false);
    }

    if(model->battery_valid) {
        (void)snprintf(battery, sizeof(battery), "BATTERY %u%%",
                       (unsigned)model->battery_percent);
        oma_ui_label_set_text_if_changed(home.battery, battery);
        oma_ui_obj_set_hidden(home.battery, false);
    }
    else {
        oma_ui_label_set_text_if_changed(home.battery, "");
        oma_ui_obj_set_hidden(home.battery, true);
    }

    if(connected && has_available_peer(model)) {
        oma_ui_obj_set_hidden(home.hint, false);
    }
    else {
        oma_ui_obj_set_hidden(home.hint, true);
    }
}

bool oma_screen_home_enter(lv_obj_t *root, const oma_ui_model_t *model)
{
    if(root == NULL || model == NULL || home.root != NULL) {
        return false;
    }
    home.root = root;
    home.title = lv_label_create(root);
    home.status = lv_label_create(root);
    home.profile_image = lv_image_create(root);
    home.unknown = lv_label_create(root);
    home.stats_panel = lv_obj_create(root);
    if(home.stats_panel == NULL) {
        oma_screen_home_leave();
        return false;
    }
    home.local_id = lv_label_create(home.stats_panel);
    home.stats = lv_label_create(home.stats_panel);
    home.battery = lv_label_create(home.stats_panel);
    home.hint = oma_ui_component_create_hint(root, "SELECT  CHOOSE PEER",
                                             OMA_UI_COLOR_GOLD_HEX, true,
                                             OMA_UI_KEY_SELECT);
    if(home.title == NULL || home.status == NULL || home.profile_image == NULL ||
       home.unknown == NULL || home.local_id == NULL || home.stats == NULL ||
       home.battery == NULL || home.hint == NULL) {
        oma_screen_home_leave();
        return false;
    }
    set_label_style(home.title, &lv_font_montserrat_16, OMA_UI_COLOR_BRIGHT_HEX);
    set_label_style(home.status, &lv_font_montserrat_12, OMA_UI_COLOR_GOLD_HEX);
    set_label_style(home.unknown, &lv_font_montserrat_12, OMA_UI_COLOR_MID_HEX);
    set_label_style(home.local_id, &oma_ui_font_id, OMA_UI_COLOR_TEXT_HEX);
    set_label_style(home.stats, &oma_ui_font_id, OMA_UI_COLOR_TEXT_HEX);
    set_label_style(home.battery, &lv_font_montserrat_10, OMA_UI_COLOR_MID_HEX);
    lv_obj_remove_style_all(home.stats_panel);
    lv_obj_clear_flag(home.stats_panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(home.stats_panel, 152, 130);
    lv_obj_set_pos(home.stats_panel, 155, 50);
    lv_obj_set_style_radius(home.stats_panel, 10, 0);
    lv_obj_set_style_bg_color(
        home.stats_panel, lv_color_hex(OMA_UI_COLOR_BUBBLE_INK_HEX), 0);
    lv_obj_set_style_bg_opa(home.stats_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(
        home.stats_panel, lv_color_hex(OMA_UI_COLOR_MUTED_HEX), 0);
    lv_obj_set_style_border_width(home.stats_panel, 1, 0);
    lv_obj_set_style_shadow_color(
        home.stats_panel, lv_color_hex(OMA_UI_COLOR_FAINT_HEX), 0);
    lv_obj_set_style_shadow_width(home.stats_panel, 5, 0);
    lv_obj_set_style_shadow_offset_y(home.stats_panel, 3, 0);
    lv_obj_set_style_shadow_opa(home.stats_panel, LV_OPA_40, 0);
    lv_label_set_text(home.unknown, "UNKNOWN");
    lv_obj_set_pos(home.title, 13, 10);
    lv_obj_set_pos(home.status, 177, 12);
    lv_obj_set_size(home.status, 130, 18);
    lv_obj_set_style_text_align(home.status, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(home.profile_image, 13, 40);
    lv_obj_set_pos(home.unknown, 13, 90);
    lv_obj_set_width(home.unknown, 128);
    lv_obj_set_style_text_align(home.unknown, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(home.local_id, 12, 10);
    lv_obj_set_pos(home.stats, 12, 34);
    lv_obj_set_pos(home.battery, 12, 84);
    lv_obj_set_size(home.hint, 180, 22);
    lv_obj_set_pos(home.hint, 8, 212);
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
