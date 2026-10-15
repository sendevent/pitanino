// Shared widgets (see widgets.h).

#include <stdio.h>
#include <string.h>

#include "app_state.h"
#include "theme.h"
#include "widgets.h"

#define BAR_H 20

// --------------------------------------------------------------------------- status bar

void status_bar_create(status_bar_t *sb, lv_obj_t *parent, const char *left, lv_color_t left_color, const char *title)
{
    memset(sb, 0, sizeof(*sb));
    sb->bar = theme_box(parent);
    lv_obj_set_size(sb->bar, LV_PCT(100), BAR_H);
    lv_obj_set_style_bg_color(sb->bar, COL_BAR, 0);
    lv_obj_set_style_bg_opa(sb->bar, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(sb->bar, 6, 0);
    lv_obj_set_flex_flow(sb->bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(sb->bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(sb->bar, 6, 0);

    sb->left = theme_label(sb->bar, FONT_S, left_color, left);
    sb->title = theme_label(sb->bar, FONT_S, COL_TEXT, title);
    lv_label_set_long_mode(sb->title, LV_LABEL_LONG_DOT);
    lv_obj_set_flex_grow(sb->title, 1);
    sb->info = theme_label(sb->bar, FONT_S, COL_DIM, "");
    sb->wifi = theme_label(sb->bar, FONT_S, COL_FAINT, LV_SYMBOL_WIFI);
    sb->vol = theme_label(sb->bar, FONT_S, COL_DIM, "");
}

void status_bar_set_info(status_bar_t *sb, const char *text)
{
    if (strcmp(lv_label_get_text(sb->info), text) != 0) lv_label_set_text(sb->info, text);
}

void status_bar_update(status_bar_t *sb)
{
    if (!sb->bar) return;
    char buf[24];
    snprintf(buf, sizeof(buf), LV_SYMBOL_VOLUME_MAX " %d%%", g_state.volume_pct);
    if (strcmp(lv_label_get_text(sb->vol), buf) != 0) lv_label_set_text(sb->vol, buf);

    lv_color_t wc = COL_FAINT;
    switch (g_state.wifi_state) {
    case WIFI_STATE_UP: wc = COL_TEAL; break;
    case WIFI_STATE_CONNECTING: wc = COL_DIM; break;
    case WIFI_STATE_SKIPPED: wc = COL_AMBER; break;
    default: break;
    }
    if (!lv_color_eq(lv_obj_get_style_text_color(sb->wifi, 0), wc)) lv_obj_set_style_text_color(sb->wifi, wc, 0);
}

// --------------------------------------------------------------------------- key strip

static bool is_black(int note)
{
    int pc = note % 12;
    return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}

static bool bit(const uint32_t m[4], int n)
{
    return n >= 0 && n < 128 && (m[n >> 5] >> (n & 31)) & 1;
}

void keystrip_create(keystrip_t *ks, lv_obj_t *parent, int x, int y, int w, int h, uint8_t low_note, int n_white)
{
    memset(ks, 0, sizeof(*ks));
    memset(ks->shown_state, 0xFF, sizeof(ks->shown_state));
    if (n_white > KEYSTRIP_MAX_WHITE) n_white = KEYSTRIP_MAX_WHITE;
    ks->low_note = (uint8_t)(low_note - low_note % 12);
    ks->n_white = n_white;
    // Whole-pixel key widths: centre the strip in the space given
    int ww = w / n_white;
    int used = ww * n_white;
    ks->box = theme_box(parent);
    lv_obj_set_pos(ks->box, x + (w - used) / 2, y);
    lv_obj_set_size(ks->box, used, h);

    int note = ks->low_note;
    for (int i = 0; i < n_white; i++) {
        while (is_black(note)) note++;
        if (note > 127) {                 // the strip ends at the top of MIDI's range
            ks->n_white = i;
            break;
        }
        lv_obj_t *k = theme_box(ks->box);
        lv_obj_set_pos(k, i * ww, 0);
        lv_obj_set_size(k, ww - 1, h);
        lv_obj_set_style_bg_opa(k, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(k, COL_KEY_WHITE, 0);
        lv_obj_set_style_radius(k, 2, 0);
        ks->white[i] = k;
        ks->white_note[i] = (uint8_t)note;
        note++;
    }
    // Black keys on top, between their white neighbours
    for (int i = 0; i < ks->n_white - 1; i++) {
        int n = ks->white_note[i] + 1;
        if (!is_black(n)) continue;
        lv_obj_t *k = theme_box(ks->box);
        int bw = ww * 6 / 10;
        lv_obj_set_pos(k, (i + 1) * ww - bw / 2 - 1, 0);
        lv_obj_set_size(k, bw, h * 6 / 10);
        lv_obj_set_style_bg_opa(k, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(k, COL_KEY_BLACK, 0);
        lv_obj_set_style_radius(k, 2, 0);
        ks->black[i] = k;
        ks->black_note[i] = (uint8_t)n;
    }
}

static void paint(keystrip_t *ks, lv_obj_t *k, int note, bool black, const uint32_t pressed[4], const uint32_t hints[4])
{
    if (note < 0 || note > 127) return;
    int st = (bit(pressed, note) ? 1 : 0) | (bit(hints, note) ? 2 : 0);
    uint32_t *word = &ks->shown_state[(note * 2) >> 5];
    int shift = (note * 2) & 31;
    if ((int)((*word >> shift) & 3) == st) return;
    *word = (*word & ~(3u << shift)) | ((uint32_t)st << shift);
    lv_color_t c = black ? COL_KEY_BLACK : COL_KEY_WHITE;
    if (st == 1) c = COL_AMBER;
    else if (st == 2) c = COL_BLUE;
    else if (st == 3) c = COL_TEAL;
    lv_obj_set_style_bg_color(k, c, 0);
}

void keystrip_update(keystrip_t *ks, const uint32_t pressed[4], const uint32_t hints[4])
{
    static const uint32_t none[4] = {0};
    if (!hints) hints = none;
    for (int i = 0; i < ks->n_white; i++) {
        paint(ks, ks->white[i], ks->white_note[i], false, pressed, hints);
        if (ks->black[i]) paint(ks, ks->black[i], ks->black_note[i], true, pressed, hints);
    }
}

// --------------------------------------------------------------------------- tiles

lv_obj_t *stat_tile(lv_obj_t *parent, const char *value, const char *caption, lv_obj_t **value_label)
{
    lv_obj_t *t = theme_box(parent);
    lv_obj_set_style_bg_color(t, COL_CARD, 0);
    lv_obj_set_style_bg_opa(t, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(t, 8, 0);
    lv_obj_set_style_pad_all(t, 5, 0);
    lv_obj_set_flex_flow(t, LV_FLEX_FLOW_COLUMN);
    lv_obj_t *v = theme_label(t, FONT_XL, COL_TEXT, value);
    theme_label(t, FONT_S, COL_DIM, caption);
    if (value_label) *value_label = v;
    return t;
}
