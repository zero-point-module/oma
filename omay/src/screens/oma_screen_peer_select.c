#include "internal/oma_ui_internal.h"

#include <stdio.h>
#include <string.h>

static struct {
    lv_obj_t *root;
    lv_obj_t *title;
    lv_obj_t *panel;
    lv_obj_t *rows[OMA_UI_MAX_PEERS];
    lv_obj_t *images[OMA_UI_MAX_PEERS];
    lv_obj_t *labels[OMA_UI_MAX_PEERS];
    lv_obj_t *focus[OMA_UI_MAX_PEERS][4];
    lv_obj_t *select_hint;
    lv_obj_t *cancel_hint;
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

static bool peer_collides(const oma_ui_model_t *model, uint8_t peer_index)
{
    uint8_t other;
    for(other = 0U; other < model->peer_count && other < OMA_UI_MAX_PEERS;
        ++other) {
        if(other != peer_index &&
           oma_ui_short_ids_collide(model->peers[peer_index].oma_id,
                                    model->peers[other].oma_id)) {
            return true;
        }
    }
    return false;
}

static void update_selector(const oma_ui_model_t *model)
{
    uint8_t index;
    uint8_t count = model->peer_count;
    if(count > OMA_UI_MAX_PEERS) {
        count = OMA_UI_MAX_PEERS;
    }
    for(index = 0U; index < OMA_UI_MAX_PEERS; ++index) {
        if(index < count) {
            char id[32];
            char text[64];
            const lv_image_dsc_t *asset;
            const bool selected = index == model->selected_peer;
            (void)oma_ui_format_short_id(model->peers[index].oma_id,
                                         peer_collides(model, index), id,
                                         sizeof(id));
            if(model->peers[index].profile == OMA_UI_PROFILE_UNKNOWN) {
                (void)snprintf(text, sizeof(text), "%s  UNKNOWN  %s", id,
                               presence_text(model->peers[index].presence));
            }
            else {
                (void)snprintf(text, sizeof(text), "%s  %s", id,
                               presence_text(model->peers[index].presence));
            }
            oma_ui_label_set_text_if_changed(selector.labels[index], text);
            asset = oma_ui_asset_for_profile(model->peers[index].profile, 16U);
            if(asset != NULL) {
                oma_ui_image_set_src_if_changed(selector.images[index], asset);
                oma_ui_obj_set_hidden(selector.images[index], false);
            }
            else {
                oma_ui_image_set_src_if_changed(selector.images[index], NULL);
                oma_ui_obj_set_hidden(selector.images[index], true);
            }
            {
                uint8_t edge;
                for(edge = 0U; edge < 4U; ++edge) {
                    oma_ui_obj_set_hidden(selector.focus[index][edge],
                                          !selected);
                }
            }
            oma_ui_obj_set_hidden(selector.rows[index], false);
        }
        else {
            oma_ui_label_set_text_if_changed(selector.labels[index], "");
            oma_ui_obj_set_hidden(selector.rows[index], true);
        }
    }
    if(count == 0U || model->selected_peer >= count ||
       model->peers[model->selected_peer].presence == OMA_UI_PRESENCE_OFFLINE) {
        oma_ui_obj_set_hidden(selector.select_hint, true);
    }
    else {
        oma_ui_obj_set_hidden(selector.select_hint, false);
    }
}

bool oma_screen_peer_select_enter(lv_obj_t *root,
                                  const oma_ui_model_t *model)
{
    uint8_t index;
    if(root == NULL || model == NULL || selector.root != NULL) {
        return false;
    }
    selector.root = root;
    selector.title = lv_label_create(root);
    selector.panel = lv_obj_create(root);
    selector.select_hint = oma_ui_component_create_hint(
        root, "SELECT  GREET", OMA_UI_COLOR_GOLD_HEX, true,
        OMA_UI_KEY_SELECT);
    selector.cancel_hint = oma_ui_component_create_hint(
        root, "CANCEL  BACK", OMA_UI_COLOR_ROSE_HEX, false,
        OMA_UI_KEY_CANCEL);
    if(selector.title == NULL || selector.panel == NULL ||
       selector.select_hint == NULL || selector.cancel_hint == NULL) {
        oma_screen_peer_select_leave();
        return false;
    }
    lv_label_set_text(selector.title, "CHOOSE A PEER");
    lv_obj_set_style_text_font(selector.title, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(selector.title,
                                lv_color_hex(OMA_UI_COLOR_BRIGHT_HEX), 0);
    lv_obj_set_pos(selector.title, 13, 10);
    lv_obj_remove_style_all(selector.panel);
    lv_obj_clear_flag(selector.panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(selector.panel, 13, 38);
    lv_obj_set_size(selector.panel, 294, 160);
    lv_obj_set_style_radius(selector.panel, 10, 0);
    lv_obj_set_style_bg_color(
        selector.panel, lv_color_hex(OMA_UI_COLOR_BUBBLE_INK_HEX), 0);
    lv_obj_set_style_bg_opa(selector.panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(
        selector.panel, lv_color_hex(OMA_UI_COLOR_MUTED_HEX), 0);
    lv_obj_set_style_border_width(selector.panel, 1, 0);
    lv_obj_set_style_shadow_color(
        selector.panel, lv_color_hex(OMA_UI_COLOR_FAINT_HEX), 0);
    lv_obj_set_style_shadow_width(selector.panel, 5, 0);
    lv_obj_set_style_shadow_offset_y(selector.panel, 3, 0);
    lv_obj_set_style_shadow_opa(selector.panel, LV_OPA_40, 0);
    lv_obj_set_size(selector.select_hint, 143, 22);
    lv_obj_set_pos(selector.select_hint, 8, 212);
    lv_obj_set_size(selector.cancel_hint, 143, 22);
    lv_obj_set_pos(selector.cancel_hint, 169, 212);

    for(index = 0U; index < OMA_UI_MAX_PEERS; ++index) {
        selector.rows[index] = lv_obj_create(selector.panel);
        if(selector.rows[index] == NULL) {
            oma_screen_peer_select_leave();
            return false;
        }
        lv_obj_remove_style_all(selector.rows[index]);
        lv_obj_clear_flag(selector.rows[index], LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_border_color(selector.rows[index],
                                      lv_color_hex(OMA_UI_COLOR_GOLD_HEX), 0);
        lv_obj_set_style_bg_color(selector.rows[index],
                                  lv_color_hex(OMA_UI_COLOR_FAINT_HEX), 0);
        lv_obj_set_size(selector.rows[index], 292, 19);
        lv_obj_set_pos(selector.rows[index], 1, (int32_t)index * 20);
        selector.images[index] = lv_image_create(selector.rows[index]);
        selector.labels[index] = lv_label_create(selector.rows[index]);
        if(selector.images[index] == NULL || selector.labels[index] == NULL) {
            oma_screen_peer_select_leave();
            return false;
        }
        lv_obj_set_pos(selector.images[index], 4, 1);
        lv_obj_set_pos(selector.labels[index], 25, 2);
        lv_obj_set_width(selector.labels[index], 263);
        lv_label_set_long_mode(selector.labels[index], LV_LABEL_LONG_CLIP);
        lv_obj_set_style_text_font(selector.labels[index],
                                   &oma_ui_font_id, 0);
        lv_obj_set_style_text_color(selector.labels[index],
                                    lv_color_hex(OMA_UI_COLOR_TEXT_HEX), 0);
        {
            uint8_t edge;
            for(edge = 0U; edge < 4U; ++edge) {
                selector.focus[index][edge] =
                    lv_obj_create(selector.rows[index]);
                if(selector.focus[index][edge] == NULL) {
                    oma_screen_peer_select_leave();
                    return false;
                }
                lv_obj_remove_style_all(selector.focus[index][edge]);
                lv_obj_clear_flag(selector.focus[index][edge],
                                  LV_OBJ_FLAG_SCROLLABLE);
                lv_obj_set_style_bg_color(
                    selector.focus[index][edge],
                    lv_color_hex(OMA_UI_COLOR_GOLD_HEX), 0);
                lv_obj_set_style_bg_opa(selector.focus[index][edge],
                                        LV_OPA_COVER, 0);
                oma_ui_obj_set_hidden(selector.focus[index][edge], true);
            }
            lv_obj_set_pos(selector.focus[index][0], 0, 0);
            lv_obj_set_size(selector.focus[index][0], 292, 2);
            lv_obj_set_pos(selector.focus[index][1], 0, 17);
            lv_obj_set_size(selector.focus[index][1], 292, 2);
            lv_obj_set_pos(selector.focus[index][2], 0, 0);
            lv_obj_set_size(selector.focus[index][2], 2, 19);
            lv_obj_set_pos(selector.focus[index][3], 290, 0);
            lv_obj_set_size(selector.focus[index][3], 2, 19);
        }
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
