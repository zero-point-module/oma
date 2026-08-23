#include "internal/oma_ui_internal.h"

#include <string.h>

typedef struct {
    lv_obj_t *eyebrow;
    lv_obj_t *title;
    lv_obj_t *status;
    lv_obj_t *halo_outer;
    lv_obj_t *halo_inner;
    lv_obj_t *echo_outer;
    lv_obj_t *echo_inner;
    lv_obj_t *orbit;
    lv_obj_t *thread_left;
    lv_obj_t *thread_right;
    lv_obj_t *portrait;
    lv_obj_t *unknown;
    lv_obj_t *identity;
    lv_obj_t *primary;
    lv_obj_t *secondary;
    lv_obj_t *hint;
    oma_ui_sigil_t sigil;
    lv_point_precise_t thread_left_points[2];
    lv_point_precise_t thread_right_points[2];
} result_screen_t;

static result_screen_t screen;

static lv_obj_t *label_create(lv_obj_t *parent, const lv_font_t *font,
                              uint32_t color, const char *text)
{
    lv_obj_t *label = lv_label_create(parent);
    if(label != NULL) {
        lv_label_set_text(label, text);
        lv_obj_set_style_text_font(label, font, 0);
        lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
        lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
    }
    return label;
}

static lv_obj_t *ring_create(lv_obj_t *parent, int32_t x, int32_t y,
                             int32_t size, uint32_t color, lv_opa_t opacity)
{
    lv_obj_t *ring = lv_obj_create(parent);
    if(ring != NULL) {
        lv_obj_remove_style_all(ring);
        lv_obj_clear_flag(ring, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_pos(ring, x, y);
        lv_obj_set_size(ring, size, size);
        lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(ring, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(ring, 2, 0);
        lv_obj_set_style_border_color(ring, lv_color_hex(color), 0);
        lv_obj_set_style_border_opa(ring, opacity, 0);
    }
    return ring;
}

static lv_obj_t *thread_create(lv_obj_t *parent, lv_point_precise_t points[2],
                               int32_t x, int32_t y)
{
    lv_obj_t *line = lv_line_create(parent);
    if(line != NULL) {
        points[0] = (lv_point_precise_t){0, 0};
        points[1] = (lv_point_precise_t){30, 0};
        lv_line_set_points_mutable(line, points, 2U);
        lv_obj_set_pos(line, x, y);
        lv_obj_set_style_line_width(line, 1, 0);
        lv_obj_set_style_line_color(line,
                                    lv_color_hex(OMA_UI_COLOR_MUTED_HEX), 0);
    }
    return line;
}

static const char *result_title(const oma_ui_model_t *model)
{
    if(model->scene == OMA_UI_RESULT_ACCEPTED) return "GREET ACCEPTED";
    if(model->scene == OMA_UI_RESULT_REJECTED) return "GREET REJECTED";
    if(model->other_result == OMA_UI_RESULT_TIMEOUT) return "TIMEOUT";
    if(model->other_result == OMA_UI_RESULT_UNAVAILABLE) return "UNAVAILABLE";
    return "FAILED";
}

static const char *result_status(const oma_ui_model_t *model)
{
    if(model->scene == OMA_UI_RESULT_ACCEPTED) return "+5  +1";
    if(model->scene == OMA_UI_RESULT_REJECTED) return "NO CHANGE";
    if(model->other_result == OMA_UI_RESULT_TIMEOUT) return "TIMEOUT";
    if(model->other_result == OMA_UI_RESULT_UNAVAILABLE) return "UNAVAILABLE";
    return "FAILED";
}

static void set_sigil_hidden(bool hidden)
{
    unsigned index;
    oma_ui_obj_set_hidden(screen.sigil.line, hidden);
    for(index = 0U; index < 5U; ++index) {
        oma_ui_obj_set_hidden(screen.sigil.dots[index], hidden);
    }
}

static void update_participant(const oma_ui_model_t *model)
{
    const lv_image_dsc_t *asset = NULL;
    char id[24];

    if(model->interaction_peer_valid) {
        asset = oma_ui_asset_for_profile(model->interaction_peer.profile, 64U);
        (void)oma_ui_format_short_id(model->interaction_peer.oma_id,
                                     false, id, sizeof(id));
        oma_ui_label_set_text_if_changed(screen.identity, id);
        oma_ui_obj_set_hidden(screen.identity, false);
        oma_ui_sigil_update(&screen.sigil, model->interaction_peer.oma_id);
        set_sigil_hidden(model->scene != OMA_UI_RESULT_OTHER);
        if(asset != NULL) {
            oma_ui_image_set_src_if_changed(screen.portrait, asset);
            oma_ui_obj_set_hidden(screen.portrait, false);
            oma_ui_obj_set_hidden(screen.unknown, true);
        }
        else {
            oma_ui_obj_set_hidden(screen.portrait, true);
            oma_ui_obj_set_hidden(screen.unknown, false);
        }
    }
    else {
        oma_ui_image_set_src_if_changed(screen.portrait, NULL);
        oma_ui_obj_set_hidden(screen.portrait, true);
        oma_ui_obj_set_hidden(screen.unknown, false);
        oma_ui_label_set_text_if_changed(screen.identity, "");
        oma_ui_obj_set_hidden(screen.identity, true);
        set_sigil_hidden(true);
    }
}

bool oma_screen_result_enter(lv_obj_t *root, const oma_ui_model_t *model)
{
    if(root == NULL || model == NULL || screen.title != NULL) return false;

    screen.eyebrow = label_create(root, &lv_font_montserrat_10,
                                  OMA_UI_COLOR_MUTED_HEX, "NIGHT SIGNAL");
    screen.title = label_create(root, OMA_UI_FONT_DISPLAY,
                                OMA_UI_COLOR_TEXT_HEX, "");
    screen.status = label_create(root, &lv_font_montserrat_10,
                                 OMA_UI_COLOR_GREEN_HEX, "");
    screen.halo_outer = ring_create(root, 46, 58, 118,
                                    OMA_UI_COLOR_GOLD_HEX, LV_OPA_COVER);
    screen.halo_inner = ring_create(root, 57, 69, 96,
                                    OMA_UI_COLOR_GOLD_HEX, LV_OPA_40);
    screen.echo_outer = ring_create(root, 23, 55, 146,
                                    OMA_UI_COLOR_BRIGHT_HEX, LV_OPA_80);
    screen.echo_inner = ring_create(root, 39, 72, 112,
                                    OMA_UI_COLOR_MUTED_HEX, LV_OPA_60);
    screen.orbit = ring_create(root, 87, 58, 132,
                               OMA_UI_COLOR_MUTED_HEX, LV_OPA_60);
    screen.thread_left = thread_create(root, screen.thread_left_points, 151, 117);
    screen.thread_right = thread_create(root, screen.thread_right_points, 185, 117);
    screen.portrait = lv_image_create(root);
    screen.unknown = label_create(root, &lv_font_montserrat_12,
                                  OMA_UI_COLOR_BRIGHT_HEX, "UNKNOWN");
    screen.identity = label_create(root, &oma_ui_font_id,
                                   OMA_UI_COLOR_MUTED_HEX, "");
    screen.primary = label_create(root, &lv_font_montserrat_16,
                                  OMA_UI_COLOR_TEXT_HEX, "");
    screen.secondary = label_create(root, &lv_font_montserrat_10,
                                    OMA_UI_COLOR_MUTED_HEX, "");
    screen.hint = oma_ui_component_create_hint(root, "CANCEL / Dismiss",
                                                OMA_UI_COLOR_GOLD_HEX, true,
                                                OMA_UI_KEY_CANCEL);
    if(screen.eyebrow == NULL || screen.title == NULL || screen.status == NULL ||
       screen.halo_outer == NULL || screen.halo_inner == NULL ||
       screen.echo_outer == NULL || screen.echo_inner == NULL ||
       screen.orbit == NULL || screen.thread_left == NULL ||
       screen.thread_right == NULL || screen.portrait == NULL ||
       screen.unknown == NULL || screen.identity == NULL ||
       screen.primary == NULL || screen.secondary == NULL ||
       screen.hint == NULL ||
       !oma_ui_sigil_create(root, &screen.sigil, 139, 82,
                            OMA_UI_COLOR_MUTED_HEX)) {
        screen = (result_screen_t){0};
        lv_obj_clean(root);
        return false;
    }

    lv_obj_set_pos(screen.eyebrow, 13, 6);
    lv_obj_set_pos(screen.title, 13, 18);
    lv_obj_set_size(screen.title, 180, 24);
    lv_obj_set_pos(screen.status, 244, 43);
    lv_obj_set_width(screen.status, 63);
    lv_obj_set_style_text_align(screen.status, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(screen.portrait, 72, 75);
    lv_obj_set_pos(screen.unknown, 72, 106);
    lv_obj_set_width(screen.unknown, 64);
    lv_obj_set_style_text_align(screen.unknown, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(screen.identity, 72, 171);
    lv_obj_set_width(screen.identity, 112);
    lv_obj_set_style_text_align(screen.identity, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(screen.primary, 193, 82);
    lv_obj_set_width(screen.primary, 108);
    lv_obj_set_pos(screen.secondary, 193, 128);
    lv_obj_set_width(screen.secondary, 108);
    lv_obj_set_pos(screen.hint, 187, 210);
    lv_obj_set_size(screen.hint, 126, 26);
    oma_screen_result_update(model);
    return true;
}

void oma_screen_result_update(const oma_ui_model_t *model)
{
    bool accepted;
    bool rejected;
    if(model == NULL || screen.title == NULL) return;
    accepted = model->scene == OMA_UI_RESULT_ACCEPTED;
    rejected = model->scene == OMA_UI_RESULT_REJECTED;

    oma_ui_label_set_text_if_changed(screen.title, result_title(model));
    oma_ui_label_set_text_if_changed(screen.status, result_status(model));
    oma_ui_obj_set_text_color_if_changed(screen.status,
        accepted ? OMA_UI_COLOR_GREEN_HEX : OMA_UI_COLOR_MUTED_HEX);
    oma_ui_label_set_text_if_changed(screen.primary,
        accepted ? "MOOD +5\nFRIEND +1" :
        rejected ? "NO STATE\nCHANGE" : "");
    oma_ui_label_set_text_if_changed(screen.secondary,
        accepted ? "signal held" : rejected ? "the signal faded" :
                   "signal did not arrive");
    oma_ui_obj_set_hidden(screen.halo_outer, !accepted);
    oma_ui_obj_set_hidden(screen.halo_inner, !accepted);
    oma_ui_obj_set_hidden(screen.echo_outer, !rejected);
    oma_ui_obj_set_hidden(screen.echo_inner, !rejected);
    oma_ui_obj_set_hidden(screen.thread_left, !rejected);
    oma_ui_obj_set_hidden(screen.thread_right, !rejected);
    oma_ui_obj_set_hidden(screen.orbit, accepted || rejected);
    oma_ui_obj_set_hidden(screen.primary, !accepted && !rejected);
    lv_obj_set_pos(screen.portrait, rejected ? 232 : 72, rejected ? 76 : 75);
    lv_obj_set_pos(screen.unknown,
                   rejected ? 232 : accepted ? 72 : 105,
                   106);
    lv_obj_set_width(screen.unknown, accepted || rejected ? 64 : 96);
    lv_obj_set_pos(screen.identity, rejected ? 218 :
                   accepted ? 72 : 104, 171);
    if(accepted) {
        lv_obj_set_pos(screen.primary, 193, 82);
        lv_obj_set_width(screen.primary, 108);
        lv_obj_set_style_text_align(screen.primary, LV_TEXT_ALIGN_LEFT, 0);
        lv_obj_set_pos(screen.secondary, 193, 128);
        lv_obj_set_width(screen.secondary, 108);
        lv_obj_set_style_text_align(screen.secondary, LV_TEXT_ALIGN_LEFT, 0);
    }
    else if(rejected) {
        lv_obj_set_pos(screen.primary, 50, 94);
        lv_obj_set_width(screen.primary, 112);
        lv_obj_set_style_text_align(screen.primary, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(screen.secondary, 50, 145);
        lv_obj_set_width(screen.secondary, 112);
        lv_obj_set_style_text_align(screen.secondary, LV_TEXT_ALIGN_CENTER, 0);
    }
    update_participant(model);
}

void oma_screen_result_leave(void)
{
    screen = (result_screen_t){0};
}
