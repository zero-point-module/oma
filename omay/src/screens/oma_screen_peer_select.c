#include "internal/oma_ui_internal.h"

#include <stdio.h>
#include <string.h>

#define VIEW_ROWS 3U

static struct {
    lv_obj_t *root;
    lv_obj_t *eyebrow;
    lv_obj_t *title;
    lv_obj_t *position;
    lv_obj_t *hero;
    lv_obj_t *hero_unknown;
    lv_obj_t *hero_id;
    lv_obj_t *hero_presence;
    lv_obj_t *rows[VIEW_ROWS];
    lv_obj_t *row_id[VIEW_ROWS];
    lv_obj_t *row_presence[VIEW_ROWS];
    lv_obj_t *focus[VIEW_ROWS];
    lv_obj_t *scroll_note;
    lv_obj_t *select_hint;
    lv_obj_t *cancel_hint;
    oma_ui_sigil_t sigil;
} selector;

static const char *presence_text(oma_ui_presence_t presence)
{
    switch(presence) {
        case OMA_UI_PRESENCE_ONLINE: return "ONLINE";
        case OMA_UI_PRESENCE_BUSY: return "BUSY";
        case OMA_UI_PRESENCE_OFFLINE:
        default: return "OFFLINE";
    }
}

static uint32_t presence_color(oma_ui_presence_t presence)
{
    switch(presence) {
        case OMA_UI_PRESENCE_ONLINE: return OMA_UI_COLOR_GREEN_HEX;
        case OMA_UI_PRESENCE_BUSY: return OMA_UI_COLOR_MID_HEX;
        case OMA_UI_PRESENCE_OFFLINE:
        default: return OMA_UI_COLOR_MUTED_HEX;
    }
}

static bool peer_collides(const oma_ui_model_t *model, uint8_t peer_index)
{
    uint8_t other;
    uint8_t count = model->peer_count > OMA_UI_MAX_PEERS ?
                    OMA_UI_MAX_PEERS : model->peer_count;
    for(other = 0U; other < count; ++other) {
        if(other != peer_index &&
           oma_ui_short_ids_collide(model->peers[peer_index].oma_id,
                                    model->peers[other].oma_id)) {
            return true;
        }
    }
    return false;
}

static uint8_t viewport_start(uint8_t selected, uint8_t count)
{
    if(count <= VIEW_ROWS || selected == 0U) {
        return 0U;
    }
    if(selected + 1U >= count) {
        return (uint8_t)(count - VIEW_ROWS);
    }
    return (uint8_t)(selected - 1U);
}

static void update_selector(const oma_ui_model_t *model)
{
    uint8_t row;
    uint8_t count = model->peer_count > OMA_UI_MAX_PEERS ?
                    OMA_UI_MAX_PEERS : model->peer_count;
    uint8_t selected = model->selected_peer < count ? model->selected_peer : 0U;
    uint8_t start = viewport_start(selected, count);
    char text[32];

    (void)snprintf(text, sizeof(text), "%u / %u", count == 0U ? 0U :
                   (unsigned)selected + 1U, (unsigned)count);
    oma_ui_label_set_text_if_changed(selector.position, text);

    if(count != 0U) {
        const oma_ui_peer_t *peer = &model->peers[selected];
        const lv_image_dsc_t *asset = oma_ui_asset_for_profile(peer->profile, 64U);
        (void)oma_ui_format_short_id(peer->oma_id, peer_collides(model, selected),
                                     text, sizeof(text));
        oma_ui_label_set_text_if_changed(selector.hero_id, text);
        oma_ui_label_set_text_if_changed(selector.hero_presence,
                                         presence_text(peer->presence));
        oma_ui_obj_set_text_color_if_changed(selector.hero_presence,
                                             presence_color(peer->presence));
        oma_ui_image_set_src_if_changed(selector.hero, asset);
        oma_ui_obj_set_hidden(selector.hero, asset == NULL);
        oma_ui_label_set_text_if_changed(selector.hero_unknown, "UNKNOWN\nOMA");
        oma_ui_obj_set_hidden(selector.hero_unknown, asset != NULL);
        oma_ui_obj_set_hidden(selector.hero_id, false);
        oma_ui_obj_set_hidden(selector.hero_presence, false);
        oma_ui_sigil_update(&selector.sigil, peer->oma_id);
    }
    else {
        oma_ui_obj_set_hidden(selector.hero, true);
        oma_ui_obj_set_hidden(selector.hero_unknown, false);
        oma_ui_label_set_text_if_changed(selector.hero_unknown, "NO PEERS");
        oma_ui_obj_set_hidden(selector.hero_id, true);
        oma_ui_obj_set_hidden(selector.hero_presence, true);
    }

    for(row = 0U; row < VIEW_ROWS; ++row) {
        uint8_t index = (uint8_t)(start + row);
        if(index < count) {
            const oma_ui_peer_t *peer = &model->peers[index];
            (void)oma_ui_format_short_id(peer->oma_id, peer_collides(model, index),
                                         text, sizeof(text));
            if(peer->profile == OMA_UI_PROFILE_UNKNOWN) {
                const size_t used = strlen(text);
                if(used + sizeof(" UNKNOWN") <= sizeof(text)) {
                    (void)memcpy(text + used, " UNKNOWN", sizeof(" UNKNOWN"));
                }
            }
            oma_ui_label_set_text_if_changed(selector.row_id[row], text);
            oma_ui_label_set_text_if_changed(selector.row_presence[row],
                                             presence_text(peer->presence));
            oma_ui_obj_set_text_color_if_changed(selector.row_presence[row],
                                                 presence_color(peer->presence));
            oma_ui_obj_set_hidden(selector.focus[row], index != selected);
            oma_ui_obj_set_hidden(selector.rows[row], false);
        }
        else {
            oma_ui_obj_set_hidden(selector.rows[row], true);
        }
    }
    oma_ui_obj_set_hidden(selector.scroll_note, count <= VIEW_ROWS);
    oma_ui_component_set_hint_available(
        selector.select_hint,
        model->omaway_connected &&
        !(count == 0U || model->selected_peer >= count ||
          model->peers[selected].presence == OMA_UI_PRESENCE_OFFLINE),
        "Greet");
}

bool oma_screen_peer_select_enter(lv_obj_t *root, const oma_ui_model_t *model)
{
    uint8_t row;
    if(root == NULL || model == NULL || selector.root != NULL) {
        return false;
    }
    selector.root = root;
    selector.eyebrow = lv_label_create(root);
    selector.title = lv_label_create(root);
    selector.position = lv_label_create(root);
    selector.hero = lv_image_create(root);
    selector.hero_unknown = lv_label_create(root);
    selector.hero_id = lv_label_create(root);
    selector.hero_presence = lv_label_create(root);
    selector.scroll_note = lv_label_create(root);
    selector.select_hint = oma_ui_component_create_hint(root, "SELECT Greet",
        OMA_UI_COLOR_GOLD_HEX, true, OMA_UI_KEY_SELECT);
    selector.cancel_hint = oma_ui_component_create_hint(root, "CANCEL Back",
        OMA_UI_COLOR_ROSE_HEX, false, OMA_UI_KEY_CANCEL);
    if(selector.eyebrow == NULL || selector.title == NULL ||
       selector.position == NULL || selector.hero == NULL ||
       selector.hero_unknown == NULL || selector.hero_id == NULL ||
       selector.hero_presence == NULL || selector.scroll_note == NULL ||
       selector.select_hint == NULL || selector.cancel_hint == NULL ||
       !oma_ui_sigil_create(root, &selector.sigil, 72, 100,
                            OMA_UI_COLOR_GOLD_HEX)) {
        oma_screen_peer_select_leave();
        return false;
    }
    lv_label_set_text(selector.eyebrow, "NIGHT SIGNAL");
    lv_label_set_text(selector.title, "Tune a signal");
    lv_label_set_text(selector.hero_unknown, "UNKNOWN\nOMA");
    lv_label_set_text(selector.scroll_note, "▲ UP  DOWN ▼");
    lv_obj_set_style_text_font(selector.eyebrow, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_font(selector.title, OMA_UI_FONT_DISPLAY, 0);
    lv_obj_set_style_text_font(selector.position, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_font(selector.hero_unknown, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_font(selector.hero_id, &oma_ui_font_id, 0);
    lv_obj_set_style_text_font(selector.hero_presence, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_font(selector.scroll_note, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(selector.eyebrow, lv_color_hex(OMA_UI_COLOR_MID_HEX), 0);
    lv_obj_set_style_text_color(selector.title, lv_color_hex(OMA_UI_COLOR_TEXT_HEX), 0);
    lv_obj_set_style_text_color(selector.position, lv_color_hex(OMA_UI_COLOR_GOLD_HEX), 0);
    lv_obj_set_style_text_color(selector.hero_unknown, lv_color_hex(OMA_UI_COLOR_MID_HEX), 0);
    lv_obj_set_style_text_color(selector.hero_id, lv_color_hex(OMA_UI_COLOR_GOLD_HEX), 0);
    lv_obj_set_style_text_color(selector.scroll_note, lv_color_hex(OMA_UI_COLOR_MID_HEX), 0);
    lv_obj_set_pos(selector.eyebrow, 12, 4);
    lv_obj_set_pos(selector.title, 12, 14);
    lv_obj_set_pos(selector.position, 276, 34);
    lv_obj_set_pos(selector.hero, 30, 59);
    lv_obj_set_pos(selector.hero_unknown, 32, 82);
    lv_obj_set_width(selector.hero_unknown, 60);
    lv_obj_set_style_text_align(selector.hero_unknown, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(selector.hero_id, 39, 164);
    lv_obj_set_pos(selector.hero_presence, 40, 177);
    lv_obj_set_pos(selector.scroll_note, 240, 181);
    lv_obj_set_size(selector.select_hint, 144, 26);
    lv_obj_set_pos(selector.select_hint, 8, 209);
    lv_obj_set_size(selector.cancel_hint, 144, 26);
    lv_obj_set_pos(selector.cancel_hint, 168, 209);

    for(row = 0U; row < VIEW_ROWS; ++row) {
        selector.rows[row] = lv_obj_create(root);
        if(selector.rows[row] == NULL) {
            oma_screen_peer_select_leave();
            return false;
        }
        lv_obj_remove_style_all(selector.rows[row]);
        lv_obj_clear_flag(selector.rows[row], LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_pos(selector.rows[row], 152, 61 + (int32_t)row * 40);
        lv_obj_set_size(selector.rows[row], 156, 36);
        selector.focus[row] = lv_obj_create(selector.rows[row]);
        selector.row_id[row] = lv_label_create(selector.rows[row]);
        selector.row_presence[row] = lv_label_create(selector.rows[row]);
        if(selector.focus[row] == NULL || selector.row_id[row] == NULL ||
           selector.row_presence[row] == NULL) {
            oma_screen_peer_select_leave();
            return false;
        }
        lv_obj_remove_style_all(selector.focus[row]);
        lv_obj_clear_flag(selector.focus[row], LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_pos(selector.focus[row], 0, 34);
        lv_obj_set_size(selector.focus[row], 96, 2);
        lv_obj_set_style_bg_color(selector.focus[row], lv_color_hex(OMA_UI_COLOR_GOLD_HEX), 0);
        lv_obj_set_style_bg_opa(selector.focus[row], LV_OPA_COVER, 0);
        lv_obj_set_pos(selector.row_id[row], 1, 2);
        lv_obj_set_pos(selector.row_presence[row], 1, 18);
        lv_obj_set_style_text_font(selector.row_id[row], &oma_ui_font_id, 0);
        lv_obj_set_style_text_font(selector.row_presence[row], &lv_font_montserrat_10, 0);
        lv_obj_set_style_text_color(selector.row_id[row], lv_color_hex(OMA_UI_COLOR_BRIGHT_HEX), 0);
    }
    update_selector(model);
    return true;
}

void oma_screen_peer_select_update(const oma_ui_model_t *model)
{
    if(selector.root != NULL && model != NULL) {
        update_selector(model);
    }
}

void oma_screen_peer_select_leave(void)
{
    (void)memset(&selector, 0, sizeof(selector));
}
