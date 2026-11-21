// Shared widgets (see widgets.h).

#include <stdio.h>
#include <string.h>

#include "app_state.h"
#include "notation.h"
#include "synth.h"
#include "gui_internal.h"
#include "theme.h"
#include "uiutil.h"
#include "widgets.h"

// --------------------------------------------------------------------------- status bar

// Clearly apart on the small icon (the panel shows teal and grey about equally bright):
// joined teal, joining sun (blinking, status_bar_update), off barely there
lv_color_t wifi_color(void)
{
    switch (g_state.wifi_state) {
    case WIFI_STATE_UP: return COL_TEAL;
    case WIFI_STATE_CONNECTING: return COL_SUN;
    case WIFI_STATE_SKIPPED: return COL_CORAL;    // off by itself (the power dipped under the radio)
    case WIFI_STATE_DISABLED: return COL_LINE;    // switched off
    default: return COL_LINE;
    }
}

static void wifi_clicked(lv_event_t *e)
{
    dialog_wifi();                        // how it is, and the way to its settings
}

void status_bar_create(status_bar_t *sb, lv_obj_t *parent, const char *left, lv_color_t left_color, const char *title)
{
    memset(sb, 0, sizeof(*sb));
    sb->shown_lives = -2;
    sb->bar = theme_box(parent);
    lv_obj_set_size(sb->bar, 320, STATUS_H);
    lv_obj_set_style_bg_color(sb->bar, COL_BAR, 0);
    lv_obj_set_style_bg_opa(sb->bar, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(sb->bar, 6, 0);
    lv_obj_set_flex_flow(sb->bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(sb->bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(sb->bar, 6, 0);

    sb->left = theme_label(sb->bar, FONT_12, left_color, left);
    sb->title = theme_label(sb->bar, FONT_12, COL_TEXT, title);
    lv_label_set_long_mode(sb->title, LV_LABEL_LONG_DOT);
    lv_obj_set_flex_grow(sb->title, 1);
    sb->info = theme_label(sb->bar, FONT_12, COL_DIM, "");
    lv_obj_add_flag(sb->info, LV_OBJ_FLAG_HIDDEN);
    sb->kbd = theme_label(sb->bar, FONT_12, COL_DIM, "");
    lv_obj_add_flag(sb->kbd, LV_OBJ_FLAG_HIDDEN);

    sb->lives = theme_box(sb->bar);
    lv_obj_set_size(sb->lives, LV_SIZE_CONTENT, 16);
    lv_obj_set_flex_flow(sb->lives, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(sb->lives, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(sb->lives, 2, 0);
    for (int i = 0; i < STATUS_MAX_LIVES; i++) {
        sb->life[i] = theme_label(sb->lives, FONT_12, COL_RED, PYT_SYMBOL_HEART);
        lv_obj_add_flag(sb->life[i], LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_add_flag(sb->lives, LV_OBJ_FLAG_HIDDEN);

    sb->wifi = theme_label(sb->bar, FONT_12, wifi_color(), LV_SYMBOL_WIFI);
    lv_obj_add_flag(sb->wifi, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(sb->wifi, 8);
    lv_obj_add_event_cb(sb->wifi, wifi_clicked, LV_EVENT_CLICKED, NULL);
    sb->vol = theme_label(sb->bar, FONT_12, COL_TEXT, "");
    // As wide as the widest value, right-aligned: the bar's other items don't move
    // when the number changes (Montserrat's digits are not all the same width)
    lv_point_t size;
    lv_text_get_size(&size, LV_SYMBOL_VOLUME_MAX " 100%", FONT_12, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    lv_obj_set_width(sb->vol, size.x + 2);
    lv_obj_set_style_text_align(sb->vol, LV_TEXT_ALIGN_RIGHT, 0);
    status_bar_update(sb);
}

static void instrument_clicked(lv_event_t *e)
{
    dialog_instrument();
}

void status_bar_focusable(lv_obj_t *item)
{
    lv_obj_add_flag(item, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(item, 12);
    lv_obj_set_style_outline_color(item, COL_SUN, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(item, 2, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_pad(item, 2, LV_STATE_FOCUSED);
    lv_obj_set_style_radius(item, 4, 0);
    lv_group_t *g = lv_group_get_default();
    if (g) lv_group_add_obj(g, item);
}

void status_bar_make_buttons(status_bar_t *sb)
{
    // The bar is thin and at the edge, where touch is least exact: the items' tap areas
    // reach below it (a child is hit only inside its parent, unless that lets it out)
    lv_obj_add_flag(sb->bar, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    status_bar_focusable(sb->kbd);
    lv_obj_add_event_cb(sb->kbd, instrument_clicked, LV_EVENT_CLICKED, NULL);
    status_bar_focusable(sb->wifi);
}

lv_obj_t *status_bar_add_icon(status_bar_t *sb, const char *symbol, lv_color_t color, lv_event_cb_t cb)
{
    lv_obj_t *l = theme_label(sb->bar, FONT_12, color, symbol);
    lv_obj_add_flag(l, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(l, 8);
    if (cb) lv_obj_add_event_cb(l, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_move_to_index(l, lv_obj_get_index(sb->wifi));
    return l;
}

void status_bar_set_info(status_bar_t *sb, const char *text)
{
    if (!sb->bar) return;
    theme_set_text(sb->info, text);
    if (text[0]) lv_obj_remove_flag(sb->info, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(sb->info, LV_OBJ_FLAG_HIDDEN);
}

void status_bar_show_keyboard(status_bar_t *sb, bool show)
{
    if (!sb->bar) return;
    if (show) lv_obj_remove_flag(sb->kbd, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(sb->kbd, LV_OBJ_FLAG_HIDDEN);
    status_bar_update(sb);
}

void status_bar_set_lives(status_bar_t *sb, int lives, int max)
{
    if (max > STATUS_MAX_LIVES) max = STATUS_MAX_LIVES;
    if (!sb->bar || (lives == sb->shown_lives && max == sb->max_lives)) return;
    sb->shown_lives = lives;
    sb->max_lives = max;
    if (lives < 0) {
        lv_obj_add_flag(sb->lives, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_remove_flag(sb->lives, LV_OBJ_FLAG_HIDDEN);
    for (int i = 0; i < STATUS_MAX_LIVES; i++) {
        lv_obj_t *h = sb->life[i];
        if (i >= max) {
            lv_obj_add_flag(h, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(h, LV_OBJ_FLAG_HIDDEN);
        bool whole = i < lives;
        theme_set_text(h, whole ? PYT_SYMBOL_HEART : PYT_SYMBOL_HEART_BROKEN);
        theme_set_text_color(h, whole ? COL_RED : COL_MUTE);
        lv_obj_set_style_text_opa(h, LV_OPA_COVER, 0);
    }
}

void status_bar_blink_last(status_bar_t *sb, bool on)
{
    if (!sb->bar || sb->shown_lives != 1) return;
    lv_obj_set_style_text_opa(sb->life[0], on ? LV_OPA_COVER : LV_OPA_20, 0);
}

void status_bar_update(status_bar_t *sb)
{
    if (!sb->bar) return;
    char buf[48];
    snprintf(buf, sizeof(buf), LV_SYMBOL_VOLUME_MAX " %d%%", g_state.volume_pct);
    theme_set_text(sb->vol, buf);
    theme_set_text_color(sb->wifi, wifi_color());
    bool blink = g_state.wifi_state == WIFI_STATE_CONNECTING && (lv_tick_get() / 500) % 2;
    lv_obj_set_style_text_opa(sb->wifi, blink ? LV_OPA_30 : LV_OPA_COVER, 0);
    if (!lv_obj_has_flag(sb->kbd, LV_OBJ_FLAG_HIDDEN)) {
        bool on = g_state.usb_state == USB_STATE_CONNECTED;
        snprintf(buf, sizeof(buf), LV_SYMBOL_KEYBOARD "  %s", on ? theme_patch_name(g_state.instrument) : tr(S_NO_KEYS));
        theme_set_text(sb->kbd, buf);
        theme_set_text_color(sb->kbd, on ? COL_DIM : COL_RED);
    }
}

// --------------------------------------------------------------------------- header

lv_obj_t *header_create(lv_obj_t *parent, const char *title, lv_event_cb_t back_cb, lv_obj_t **back_out)
{
    lv_obj_t *hdr = theme_box(parent);
    lv_obj_set_size(hdr, 320, HEADER_H);
    lv_obj_set_style_bg_color(hdr, COL_BAR, 0);
    lv_obj_set_style_bg_opa(hdr, LV_OPA_COVER, 0);
    lv_obj_t *back = theme_button(hdr, COL_SURFACE2);
    lv_obj_set_size(back, 26, 22);
    lv_obj_set_pos(back, 4, 3);
    lv_obj_set_style_radius(back, 6, 0);
    lv_obj_set_ext_click_area(back, 6);
    lv_obj_center(theme_label(back, FONT_14, COL_TEXT, LV_SYMBOL_LEFT));
    lv_obj_add_event_cb(back, back_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *t = theme_label(hdr, FONT_16, COL_TEXT, title);
    lv_obj_align(t, LV_ALIGN_LEFT_MID, 38, 0);
    if (back_out) *back_out = back;
    return hdr;
}

// --------------------------------------------------------------------------- bottom bar

void bottom_bar_create(bottom_bar_t *bb, lv_obj_t *parent)
{
    memset(bb, 0, sizeof(*bb));
    bb->bar = theme_rect(parent, 0, BOTTOM_Y, 320, 240 - BOTTOM_Y, COL_BAR, 0);
    lv_obj_t *row = theme_box(bb->bar);
    lv_obj_set_pos(row, 6, 0);
    // Room for three counters in the longer languages; the right label is short
    lv_obj_set_size(row, 250, 240 - BOTTOM_Y);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 7, 0);
    for (int i = 0; i < 3; i++) bb->l[i] = theme_label(row, FONT_12, COL_TEXT, "");
    bb->right = theme_label(bb->bar, FONT_10, COL_DIM, "");
    lv_obj_align(bb->right, LV_ALIGN_RIGHT_MID, -6, 0);
}

// --------------------------------------------------------------------------- key strip

#define KEY_PITCH   11
#define KEY_X0      1
#define WHITE_W     10
#define WHITE_H     40
#define BLACK_W     7
#define BLACK_H     24

static const uint8_t s_white_pc[7] = {0, 2, 4, 5, 7, 9, 11};
static uint8_t s_keyboard_low = UU_KEYBOARD_LO;      // the keyboard's lowest key, as last seen

static lv_color_t key_color(const keystrip_t *ks, int note, bool black, key_state_t st)
{
    switch (st) {
    case KEY_WRONG: return COL_RED;
    case KEY_HELD: return COL_TEAL;
    case KEY_WARN: return COL_SUN;
    case KEY_NEXT: return ks->note_colors && !black ? theme_note_color(note) : COL_SKY;
    case KEY_NEXT_LEFT: return COL_SUN;   // (amber: the left hand; the right one sky blue)
    case KEY_OTHER: return COL_LILAC;
    case KEY_SOON: return black ? lv_color_mix(COL_SKY, COL_KEY_BLACK, 120) : lv_color_mix(COL_SKY, COL_KEY_WHITE, 80);
    case KEY_SOON_LEFT: return black ? lv_color_mix(COL_SUN, COL_KEY_BLACK, 120) : lv_color_mix(COL_SUN, COL_KEY_WHITE, 80);
    default:
        if (black) return ks->dim ? COL_KEY_BLACK_OFF : COL_KEY_BLACK;
        return ks->dim ? COL_KEY_WHITE_OFF : COL_KEY_WHITE;
    }
}

void keystrip_create(keystrip_t *ks, lv_obj_t *parent)
{
    memset(ks, 0, sizeof(*ks));
    ks->box = theme_rect(parent, 0, STRIP_Y, 320, STRIP_H, COL_BAR, 0);
    for (int i = 0; i < KEYSTRIP_WHITES; i++) {
        lv_obj_t *k = theme_rect(ks->box, KEY_X0 + i * KEY_PITCH, 2, WHITE_W, WHITE_H, COL_KEY_WHITE, 2);
        // Only the bottom corners are round: a square patch covers the top ones
        theme_rect(k, 0, 0, WHITE_W, 4, COL_KEY_WHITE, 0);
        ks->white[i] = k;
    }
    for (int i = 0; i < KEYSTRIP_WHITES - 1; i++) {
        int pos = i % 7;
        if (pos == 2 || pos == 6) continue;          // no black key after E and B
        ks->black[i] = theme_rect(ks->box, KEY_X0 + (i + 1) * KEY_PITCH - 4, 2, BLACK_W, BLACK_H, COL_KEY_BLACK, 2);
    }
    // Key names on the strip, not in the keys: a solfège name ("Ми") is a bit wider
    // than a key and may reach over its neighbours instead of being cut off
    for (int i = 0; i < KEYSTRIP_WHITES; i++) {
        lv_obj_t *l = theme_label(ks->box, FONT_10, COL_BG, "");
        lv_obj_set_width(l, KEY_PITCH + 8);
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(l, KEY_X0 + i * KEY_PITCH + WHITE_W / 2 - (KEY_PITCH + 8) / 2, 2 + WHITE_H - 3 - FONT_10->line_height);
        ks->white_label[i] = l;
    }
    ks->mid_c = theme_rect(ks->box, 0, 2 + WHITE_H - 3 - 2 - 4, 4, 4, COL_MID_C, LV_RADIUS_CIRCLE);
    for (int i = 0; i < 2; i++) {
        // Over the white keys' lower half, below the black keys (their colours stay visible)
        lv_obj_t *e = theme_rect(ks->box, i ? 320 - 1 - 46 : 1, 2 + BLACK_H + 1, 46, 15, COL_RED, 7);
        lv_obj_set_style_border_color(e, COL_BAR, 0);
        lv_obj_set_style_border_width(e, 1, 0);
        ks->edge_label[i] = theme_label(e, FONT_10, COL_BG, "");
        lv_obj_center(ks->edge_label[i]);
        lv_obj_add_flag(e, LV_OBJ_FLAG_HIDDEN);
        ks->edge[i] = e;
    }
    keystrip_set_low(ks, s_keyboard_low);
}

bool keystrip_saw_key(keystrip_t *ks, uint8_t pitch)
{
    int was = ks->box ? ks->low : s_keyboard_low;
    int low = uu_keyboard_follow(was, pitch);
    s_keyboard_low = (uint8_t)low;
    if (ks->box && low != ks->low) keystrip_set_low(ks, (uint8_t)low);
    return low != was;
}

static void set_patch_color(lv_obj_t *k, lv_color_t c)
{
    theme_set_color(k, c);
    lv_obj_t *patch = lv_obj_get_child(k, 0);
    theme_set_color(patch, c);
}

void keystrip_set_low(keystrip_t *ks, uint8_t low)
{
    ks->low = (uint8_t)(low - low % 12);
    memset(ks->shown, 0, sizeof(ks->shown));
    memset(ks->edge_shown, 0xFF, sizeof(ks->edge_shown));     // repaint the edge chips too
    static const uint8_t none[128] = {0};
    // Repaint every key in the default state, then the middle C dot
    for (int i = 0; i < KEYSTRIP_WHITES; i++) {
        int note = ks->low + 12 * (i / 7) + s_white_pc[i % 7];
        set_patch_color(ks->white[i], key_color(ks, note, false, KEY_DEFAULT));
        theme_set_text(ks->white_label[i], "");
        if (ks->black[i]) theme_set_color(ks->black[i], key_color(ks, note + 1, true, KEY_DEFAULT));
    }
    keystrip_update(ks, none);
}

void keystrip_set_dim(keystrip_t *ks, bool dim)
{
    if (ks->dim == dim) return;
    ks->dim = dim;
    keystrip_set_low(ks, ks->low);
}

void keystrip_update(keystrip_t *ks, const uint8_t state[128])
{
    if (!ks->box) return;
    bool mid_c_visible = false;
    for (int i = 0; i < KEYSTRIP_WHITES; i++) {
        int note = ks->low + 12 * (i / 7) + s_white_pc[i % 7];
        if (note > 127) break;
        key_state_t st = (key_state_t)state[note];
        if (note == 60) {
            mid_c_visible = st == KEY_DEFAULT;
            if (mid_c_visible) lv_obj_set_x(ks->mid_c, KEY_X0 + i * KEY_PITCH + (WHITE_W - 4) / 2);
        }
        if (ks->shown[note] != st + 1) {
            ks->shown[note] = (uint8_t)(st + 1);
            set_patch_color(ks->white[i], key_color(ks, note, false, st));
            theme_set_text(ks->white_label[i], st == KEY_DEFAULT || st == KEY_SOON || st == KEY_SOON_LEFT ? "" : theme_note_letter(note));
        }
        if (ks->black[i] && note + 1 < 128) {
            key_state_t sb = (key_state_t)state[note + 1];
            if (ks->shown[note + 1] != sb + 1) {
                ks->shown[note + 1] = (uint8_t)(sb + 1);
                theme_set_color(ks->black[i], key_color(ks, note + 1, true, sb));
            }
        }
    }
    if (mid_c_visible) lv_obj_remove_flag(ks->mid_c, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(ks->mid_c, LV_OBJ_FLAG_HIDDEN);

    // Keys off the strip: the most telling one on each side (wrong, then held, then next)
    static const uint8_t rank[] = {[KEY_WRONG] = 4, [KEY_HELD] = 3, [KEY_WARN] = 3, [KEY_NEXT] = 2, [KEY_OTHER] = 0,
                                   [KEY_SOON] = 0, [KEY_NEXT_LEFT] = 2, [KEY_SOON_LEFT] = 0};
    int best[2] = {-1, -1}, best_rank[2] = {0, 0};
    for (int p = 0; p < 128; p++) {
        int side = p < ks->low ? 0 : p >= ks->low + KEYSTRIP_KEYS ? 1 : -1;
        if (side < 0 || state[p] >= sizeof(rank)) continue;
        int rk = rank[state[p]];
        // Nearest to the strip wins among equals
        if (rk > best_rank[side] || (rk == best_rank[side] && rk > 0 && side == 0)) {
            best_rank[side] = rk;
            best[side] = p;
        }
    }
    for (int i = 0; i < 2; i++) {
        uint8_t shown = best[i] < 0 ? 0 : (uint8_t)(best[i] + 1);
        uint8_t est = shown ? state[best[i]] : 0;
        if (ks->edge_shown[i] == shown && ks->edge_state[i] == est) continue;
        ks->edge_shown[i] = shown;
        ks->edge_state[i] = est;
        if (!shown) {
            lv_obj_add_flag(ks->edge[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        int p = best[i];
        char name[24], buf[36];
        theme_note_name((uint8_t)p, ks->key_fifths, true, true, name, sizeof(name));
        snprintf(buf, sizeof(buf), i ? "%s " LV_SYMBOL_RIGHT : LV_SYMBOL_LEFT " %s", name);
        theme_set_text(ks->edge_label[i], buf);
        key_state_t st = (key_state_t)state[p];
        theme_set_color(ks->edge[i], st == KEY_WRONG ? COL_RED : st == KEY_HELD ? COL_TEAL : st == KEY_WARN || st == KEY_NEXT_LEFT ? COL_SUN : COL_SKY);
        lv_obj_remove_flag(ks->edge[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(ks->edge[i]);
    }
}

// --------------------------------------------------------------------------- mascot

lv_obj_t *mascot_create(lv_obj_t *parent, int x, int y, int s)
{
    lv_obj_t *m = theme_box(parent);
    lv_obj_set_pos(m, x, y);
    lv_obj_set_size(m, s, s);
    #define P(v) ((v) * s / 100)
    theme_rect(m, P(22), P(80), P(20), P(20), COL_MASCOT_FEET, P(8));
    theme_rect(m, P(58), P(80), P(20), P(20), COL_MASCOT_FEET, P(8));
    theme_rect(m, 0, 0, s, P(88), COL_TEAL, LV_RADIUS_CIRCLE);
    for (int i = 0; i < 2; i++) {
        lv_obj_t *eye = theme_rect(m, P(20 + i * 36), P(24), P(24), P(28), COL_TEXT, LV_RADIUS_CIRCLE);
        theme_rect(eye, P(24) * 34 / 100, P(28) * 34 / 100, P(24) * 52 / 100 + 1, P(24) * 52 / 100 + 1, COL_BG,
                   LV_RADIUS_CIRCLE);
        theme_rect(m, P(10 + i * 66), P(54), P(14), P(10) > 2 ? P(10) : 2, COL_CHEEK, LV_RADIUS_CIRCLE);
    }
    // Smile: the lower half of an ellipse (children are clipped to their parent)
    lv_obj_t *mouth = theme_box(m);
    lv_obj_set_pos(mouth, P(40), P(58));
    lv_obj_set_size(mouth, P(20), P(10) > 2 ? P(10) : 2);
    theme_rect(mouth, 0, -(P(10) > 2 ? P(10) : 2), P(20), 2 * (P(10) > 2 ? P(10) : 2), COL_BG, LV_RADIUS_CIRCLE);
    #undef P
    return m;
}

// --------------------------------------------------------------------------- medals, chips, tiles

lv_obj_t *medals_create(lv_obj_t *parent, int n)
{
    lv_obj_t *box = theme_box(parent);
    lv_obj_set_size(box, 3 * 8 + 2 * 4, 8);
    for (int i = 0; i < 3; i++) theme_rect(box, i * 12, 0, 8, 8, i < n ? COL_SUN : COL_LINE, LV_RADIUS_CIRCLE);
    return box;
}

lv_obj_t *beetle_icon_create(lv_obj_t *parent, int x, int y, lv_color_t c)
{
    // Body, head, two antennae (facing left, like the beetles on the staff)
    lv_obj_t *box = theme_box(parent);
    lv_obj_set_pos(box, x, y);
    lv_obj_set_size(box, 18, 13);
    theme_rect(box, 6, 1, 12, 10, c, LV_RADIUS_CIRCLE);
    theme_rect(box, 2, 3, 6, 6, c, LV_RADIUS_CIRCLE);
    theme_rect(box, 0, 0, 2, 4, c, 1);
    theme_rect(box, 0, 9, 2, 4, c, 1);
    return box;
}

lv_obj_t *chip_create(lv_obj_t *parent, const char *text, const lv_font_t *font, lv_color_t bg, lv_color_t fg, int h)
{
    lv_obj_t *c = theme_box(parent);
    lv_obj_set_size(c, LV_SIZE_CONTENT, h);
    lv_obj_set_style_bg_color(c, bg, 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(c, h / 2, 0);
    lv_obj_set_style_pad_hor(c, h / 2 > 6 ? h / 2 : 6, 0);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    theme_label(c, font, fg, text);
    lv_obj_set_style_min_width(c, h, 0);
    return c;
}

lv_obj_t *stat_tile(lv_obj_t *parent, int x, int y, int w, int h, const char *value, const char *caption,
                    lv_obj_t **value_label)
{
    lv_obj_t *t = theme_rect(parent, x, y, w, h, COL_SURFACE, 8);
    lv_obj_t *v = theme_label(t, FONT_20, COL_TEXT, value);
    lv_obj_set_pos(v, 8, 4);
    lv_obj_t *c = theme_label(t, FONT_12, COL_DIM, caption);
    lv_obj_align(c, LV_ALIGN_BOTTOM_LEFT, 8, -4);
    if (value_label) *value_label = v;
    return t;
}
