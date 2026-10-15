// Beetles: a note-reading trainer. A beetle sits on the staff where a note would be;
// the child presses its key to catch it (components/beetles has the rules). Three
// states on one screen: the level list, a round of 20 beetles, and its result.
//
// Keys: the piano answers; Stop (back) leaves a round for the list, the list for Home;
// in the list and the result next/prev/select move and choose.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "esp_random.h"

#include "app_state.h"
#include "beetles.h"
#include "glyphs.h"
#include "library.h"
#include "notation.h"
#include "synth.h"
#include "gui_internal.h"
#include "theme.h"
#include "views.h"
#include "widgets.h"

#define GAP          10                 // staff line distance: bigger than the score view's
#define CAUGHT_MS    600                // the caught beetle shows where it sat
#define SHAKE_MS     350
#define VIEW_Y       STATUS_H
#define VIEW_H       (STRIP_Y - STATUS_H)

typedef enum { ST_LEVELS, ST_PLAY, ST_RESULT } state_t;

static state_t s_state;
static bt_round_t s_round;
static int s_level;
static uint32_t s_start_ms, s_caught_ms, s_wrong_ms;
static bt_note_t s_caught;               // shown for a moment after a catch
static bt_answer_t s_verdict;            // ... in the colour of how it went (lengths)
static int s_ticks;                      // metronome beats played for the held key
static bool s_down[128], s_wrong_key[128];
static lv_obj_t *s_scr, *s_view, *s_panel;
static status_bar_t s_bar;
static keystrip_t s_keys;
static bottom_bar_t s_bottom;
static bool s_kbd_was_on;

static void show_levels(void);
static void start_round(int level);

// --------------------------------------------------------------------------- drawing

static void line(lv_layer_t *layer, int x1, int y1, int x2, int y2, lv_color_t c, int w)
{
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.color = c;
    d.width = w;
    d.p1.x = x1;
    d.p1.y = y1;
    d.p2.x = x2;
    d.p2.y = y2;
    lv_draw_line(layer, &d);
}

// The music glyphs are made for a 6 px staff: scaled up to this one
static void glyph(lv_layer_t *layer, const lv_image_dsc_t *g, int x, int y, lv_color_t c)
{
    lv_draw_image_dsc_t d;
    lv_draw_image_dsc_init(&d);
    d.src = g;
    d.recolor = c;
    d.recolor_opa = LV_OPA_COVER;
    d.scale_x = d.scale_y = 256 * GAP / 6;
    d.pivot.x = 0;
    d.pivot.y = 0;
    lv_area_t a = {x, y, x + g->header.w - 1, y + g->header.h - 1};
    lv_draw_image(layer, &d, &a);
}

// A beetle the size of a note head: body, head with antennae, three legs a side. On
// length levels it is also the note's shape: hollow for half and whole notes, a stem
// (up below the middle line), a flag for an eighth, a dot for a dotted half.
static void beetle(lv_layer_t *layer, int cx, int cy, lv_color_t body, lv_color_t legs, uint8_t len, bool stem_up,
                   bool on_line)
{
    int bw = GAP + 8, bh = GAP + 2;
    for (int k = -1; k <= 1; k++) {
        int lx = cx + k * 5;
        line(layer, lx, cy - bh / 2, lx + k * 2 - 2, cy - bh / 2 - 4, legs, 2);
        line(layer, lx, cy + bh / 2, lx + k * 2 - 2, cy + bh / 2 + 4, legs, 2);
    }
    line(layer, cx - bw / 2 - 2, cy - 2, cx - bw / 2 - 8, cy - 7, legs, 1);   // antennae
    line(layer, cx - bw / 2 - 2, cy + 2, cx - bw / 2 - 8, cy + 7, legs, 1);
    view_fill(layer, cx - bw / 2 - 5, cy - 3, cx - bw / 2 + 1, cy + 3, legs, LV_RADIUS_CIRCLE);   // head
    bool hollow = len == BT_LEN_HALF || len == BT_LEN_DOTTED_HALF || len == BT_LEN_WHOLE;
    if (hollow) {
        view_fill(layer, cx - bw / 2, cy - bh / 2, cx + bw / 2, cy + bh / 2, COL_PAPER, LV_RADIUS_CIRCLE);
        view_frame(layer, cx - bw / 2, cy - bh / 2, cx + bw / 2, cy + bh / 2, body, 3, LV_RADIUS_CIRCLE);
    } else {
        view_fill(layer, cx - bw / 2, cy - bh / 2, cx + bw / 2, cy + bh / 2, body, LV_RADIUS_CIRCLE);
        line(layer, cx - bw / 2 + 4, cy, cx + bw / 2 - 2, cy, lv_color_mix(body, COL_PAPER, 160), 1);   // wing line
        view_fill(layer, cx + 1, cy - bh / 2 + 3, cx + 3, cy - bh / 2 + 5, COL_PAPER, 1);               // a shine
    }
    if (len && len != BT_LEN_WHOLE) {
        int sx = stem_up ? cx + bw / 2 - 1 : cx - bw / 2 + 1;
        int sy = stem_up ? cy - 7 * GAP / 2 : cy + 7 * GAP / 2;
        line(layer, sx, cy, sx, sy, body, 2);
        if (len == BT_LEN_EIGHTH) {
            line(layer, sx, sy, sx + 9, sy + (stem_up ? 12 : -12), body, 2);
            line(layer, sx + 9, sy + (stem_up ? 12 : -12), sx + 7, sy + (stem_up ? 20 : -20), body, 2);
        }
    }
    if (len == BT_LEN_DOTTED_HALF) {
        // The dot sits in a space: a note on a line has it in the space above
        int dy = on_line ? -GAP / 2 : 0;
        view_fill(layer, cx + bw / 2 + 5, cy + dy - 2, cx + bw / 2 + 9, cy + dy + 2, body, LV_RADIUS_CIRCLE);
    }
}

static void draw_note(lv_layer_t *layer, int ox, int top, const bt_note_t *n, int cx, lv_color_t body, lv_color_t legs)
{
    notation_pos_t p = notation_place(n->pitch, n->staff ? STAFF_BASS : STAFF_TREBLE, 0,
                                      n->acc ? n->acc : SONG_ACC_NONE);
    int cy = top + 4 * GAP - p.step * GAP / 2;
    for (int k = 1; k <= p.ledger_below; k++) {
        int y = top + 4 * GAP + k * GAP;
        line(layer, cx - GAP - 4, y, cx + GAP + 4, y, COL_INK, 1);
    }
    for (int k = 1; k <= p.ledger_above; k++) {
        int y = top - k * GAP;
        line(layer, cx - GAP - 4, y, cx + GAP + 4, y, COL_INK, 1);
    }
    const lv_image_dsc_t *acc = p.acc == ACC_SHARP ? &glyph_sharp : p.acc == ACC_FLAT ? &glyph_flat
                              : p.acc == ACC_NATURAL ? &glyph_natural : NULL;
    if (acc) {
        int aw = acc->header.w * GAP / 6, ah = acc->header.h * GAP / 6;
        int ay = p.acc == ACC_FLAT ? cy - ah + GAP / 2 + 2 : cy - ah / 2;
        glyph(layer, acc, cx - GAP - 8 - aw - 4, ay, legs);
    }
    (void)ox;
    beetle(layer, cx, cy, body, legs, n->len, p.step < 4, p.step % 2 == 0);
}

static void draw_cb(lv_event_t *e)
{
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t a;
    lv_obj_get_coords(lv_event_get_target(e), &a);
    int ox = a.x1, oy = a.y1, w = lv_area_get_width(&a), h = lv_area_get_height(&a);
    uint32_t now = gui_now_ms();
    const bt_level_t *lv = bt_level(s_level);

    view_fill(layer, ox, oy, ox + w - 1, oy + h - 1, COL_PAPER, 0);
    bool caught = s_caught_ms && now - s_caught_ms < CAUGHT_MS;
    const bt_note_t *n = caught ? &s_caught : &s_round.cur;
    int top = oy + h / 2 - 2 * GAP + 6;
    for (int k = 0; k < 5; k++) line(layer, ox + 8, top + k * GAP, ox + w - 9, top + k * GAP, COL_STAFF, 1);
    if (n->staff) glyph(layer, &glyph_bass, ox + 14, top - 2, COL_INK);
    else glyph(layer, &glyph_treble, ox + 12, top - 10 * GAP / 6 - 4, COL_INK);

    int cx = ox + w / 2 + 30;
    if (caught) {
        lv_color_t c = s_verdict == BT_SHORT ? COL_SUN : s_verdict == BT_LONG ? COL_CORAL : COL_TEAL;
        draw_note(layer, ox, top, n, cx, c, lv_color_mix(c, COL_INK, 140));
        if (s_verdict == BT_SHORT || s_verdict == BT_LONG) {
            view_chip(layer, tr(s_verdict == BT_SHORT ? S_BT_TOO_SHORT : S_TOO_LONG), ox + w / 2 + 20, oy + 8, 22, FONT_14,
                      c, COL_BG);
        }
    } else if (lv->find) {
        // Name only: the beetle shows up where it sits once it is caught
        char name[16], q[48];
        theme_note_name(n->pitch, n->acc < 0 ? -1 : 0, false, false, name, sizeof(name));
        snprintf(q, sizeof(q), tr(S_BT_WHERE), name);
        view_chip(layer, q, ox + w / 2 + 20, oy + 8, 28, FONT_20, COL_SURFACE2, COL_TEXT);
    } else {
        // Wrong key: it shakes for a moment
        int dx = 0;
        if (s_wrong_ms && now - s_wrong_ms < SHAKE_MS) dx = (int)(4 * sinf((float)(now - s_wrong_ms) / 30.0f));
        bool shaking = dx != 0;
        draw_note(layer, ox, top, n, cx + dx, shaking ? COL_CORAL : COL_INK, shaking ? COL_RED : COL_INK);
    }

    // Length levels: a circle per beat, filling while the key is held, and a word on
    // when to let go
    uint32_t held, want;
    const bt_note_t *ln = caught ? &s_caught : &s_round.cur;
    if (ln->len && !lv->find) {
        int beats = (ln->len + 1) / 2;                  // an eighth: half a circle's time
        int r = 7, gapx = 22, bx = ox + w / 2 + 30 - (beats - 1) * gapx / 2, by = oy + h - 14;
        bool holding = !caught && bt_hold(&s_round, now, &held, &want);
        for (int b = 0; b < beats; b++) {
            int x = bx + b * gapx;
            uint32_t beat_ms = ln->len == BT_LEN_EIGHTH ? BT_BEAT_MS / 2 : BT_BEAT_MS;
            bool full = holding && held >= (uint32_t)(b + 1) * beat_ms;
            bool now_b = holding && !full && held >= (uint32_t)b * beat_ms;
            view_frame(layer, x - r, by - r, x + r, by + r, COL_INK, 2, LV_RADIUS_CIRCLE);
            if (full || now_b) {
                view_fill(layer, x - r + 3, by - r + 3, x + r - 3, by + r - 3, full ? COL_TEAL : COL_SKY, LV_RADIUS_CIRCLE);
            }
        }
        if (holding) {
            uint32_t tol = bt_len_tolerance(want);
            bool early = held + tol < want, late = held > want + tol;
            const char *t = tr(early ? S_KEEP_HOLDING : late ? S_TOO_LONG : S_LET_GO);
            lv_color_t bg = early ? COL_SURFACE2 : late ? COL_CORAL : COL_TEAL;
            view_chip(layer, t, ox + w / 2 + 20, oy + 8, 22, FONT_14, bg, early ? COL_TEXT : COL_BG);
        }
    }
}

// --------------------------------------------------------------------------- the round

static void update_keys(uint32_t now)
{
    uint8_t st[128] = {0};
    // The key glows when the hint is due (fading with the levels; always after a wrong key)
    if (s_state == ST_PLAY && bt_hint_due(&s_round, now)) st[s_round.cur.pitch] = KEY_NEXT;
    for (int p = 0; p < 128; p++) {
        if (s_down[p]) st[p] = s_wrong_key[p] ? KEY_WRONG : KEY_HELD;
    }
    keystrip_update(&s_keys, st);
}

static void update_bars(void)
{
    char buf[48];                          // (set only when changed: theme_set_text compares)
    snprintf(buf, sizeof(buf), "%d / %d", s_round.asked, BT_ROUND);
    status_bar_set_info(&s_bar, buf);
    snprintf(buf, sizeof(buf), tr(S_RIGHT_N), (unsigned long)s_round.right);
    theme_set_text(s_bottom.l[0], buf);
    theme_set_text_color(s_bottom.l[0], COL_TEAL);
    snprintf(buf, sizeof(buf), tr(S_STREAK_N), (unsigned long)s_round.streak);
    theme_set_text(s_bottom.l[1], buf);
}

static void result_clicked(lv_event_t *e)
{
    int what = (int)(intptr_t)lv_event_get_user_data(e);
    if (what == 0) start_round(s_level);
    else if (what == 1) start_round(s_level + 1);
    else show_levels();
}

static lv_obj_t *panel_button(lv_obj_t *p, int x, int w, const char *text, lv_color_t bg, lv_color_t fg, int what)
{
    lv_obj_t *b = theme_button(p, bg);
    lv_obj_set_pos(b, x, 150 - 40);
    lv_obj_set_size(b, w, 36);
    lv_obj_set_style_radius(b, 18, 0);
    lv_obj_t *l = theme_label(b, FONT_14, fg, text);
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    lv_obj_set_width(l, LV_MIN(w - 10, view_text_width(text, FONT_14) + 2));
    lv_obj_center(l);
    lv_obj_add_event_cb(b, result_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)what);
    return b;
}

static void finish_round(void)
{
    bt_result_t res = bt_result(&s_round);
    library_beetles_t *b = library_beetles();
    bool level_up = false;
    if (b->best[s_level] == 255 || res.pct > b->best[s_level]) b->best[s_level] = (uint8_t)res.pct;
    if (res.passed && s_level == b->unlocked && s_level + 1 < bt_level_count()) {
        b->unlocked = (uint8_t)(s_level + 1);
        level_up = true;
    }
    library_beetles_save();
    // Into the history like a practice run (the week view, the web page's progress)
    history_rec_t rec = {.mode = HISTORY_MODE_BEETLES, .accuracy = (int16_t)res.pct,
                         .timing_ms = (int16_t)(res.avg_ms > 32767 ? 32767 : res.avg_ms), .duration_pct = -1,
                         .tempo_bpm = -1, .keys = (uint32_t)(s_round.asked + s_round.wrong_keys),
                         .elapsed_s = (gui_now_ms() - s_start_ms) / 1000, .best_streak = (uint32_t)s_round.best_streak,
                         .level = (int8_t)s_level};
    history_set_player(&rec, library_settings()->name);
    library_history_add(&rec);
    if (level_up && (library_game() & LIBRARY_GAME_SOUNDS)) synth_sfx(SFX_CATCH);

    s_state = ST_RESULT;
    gui_modal_begin();
    lv_obj_t *p = theme_rect(s_scr, 10, VIEW_Y + 4, 300, 154, COL_SURFACE2, 14);
    lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
    s_panel = p;
    char buf[64];
    snprintf(buf, sizeof(buf), "%d%%", res.pct);
    lv_obj_set_pos(theme_label(p, FONT_28, res.passed ? COL_TEAL : COL_TEXT, buf), 14, 8);
    lv_obj_set_pos(theme_label(p, FONT_12, COL_DIM, tr(S_BT_FIRST_TRY)), 14, 40);
    snprintf(buf, sizeof(buf), "%lu.%lu %s", (unsigned long)(res.avg_ms / 1000), (unsigned long)(res.avg_ms % 1000 / 100),
             tr(S_BT_PER_NOTE));
    lv_obj_t *tl = theme_label(p, FONT_16, COL_TEXT, buf);
    lv_obj_align(tl, LV_ALIGN_TOP_RIGHT, -14, 12);
    lv_obj_t *msg = theme_label(p, FONT_12, level_up ? COL_SUN : COL_DIM, level_up ? tr(S_BT_LEVEL_UP) : tr(S_BT_PASS_HINT));
    lv_obj_set_pos(msg, 104, 34);
    lv_obj_set_width(msg, 182);                // two lines if needed (Russian)
    lv_obj_set_style_text_align(msg, LV_TEXT_ALIGN_RIGHT, 0);
    lv_label_set_long_mode(msg, LV_LABEL_LONG_WRAP);
    if (bt_level(s_level)->lengths) {
        snprintf(buf, sizeof(buf), tr(S_BT_LENGTHS), s_round.len_good, s_round.len_short, s_round.len_long);
        lv_obj_set_pos(theme_label(p, FONT_10, COL_DIM, buf), 14, 90);
    }
    // The notes of this round: green known, amber sometimes, red not yet
    int shown = 0;
    for (int i = 0; i < s_round.n_pool && shown < 14; i++) {
        const bt_note_stat_t *st = &s_round.stat[i];
        if (!st->asked) continue;
        lv_color_t c = st->first_try == st->asked ? COL_TEAL : st->first_try > 0 ? COL_SUN : COL_CORAL;
        lv_obj_t *chip = theme_rect(p, 14 + shown * 20, 64, 18, 22, c, 6);
        lv_obj_center(theme_label(chip, FONT_10, COL_BG, theme_note_letter(st->pitch)));
        shown++;
    }
    lv_obj_t *again = panel_button(p, 10, 90, tr(S_AGAIN), COL_TEAL, COL_BG, 0);
    bool next_open = s_level + 1 < bt_level_count() && s_level + 1 <= b->unlocked;
    if (next_open) panel_button(p, 106, 96, tr(S_BT_NEXT_LEVEL), COL_SKY, COL_BG, 1);
    panel_button(p, 208, 82, tr(S_BT_LEVELS), COL_SURFACE, COL_TEXT, 2);
    lv_group_focus_obj(level_up && next_open ? lv_obj_get_child(p, -2) : again);
}

// A note finished: shown for a moment in the colour of how it went
static void note_done(bt_answer_t verdict, uint32_t now)
{
    s_caught = s_round.answered;
    s_caught_ms = now ? now : 1;
    s_verdict = verdict;
    if (verdict == BT_RIGHT && (library_game() & LIBRARY_GAME_SOUNDS)) synth_sfx(SFX_CATCH);
}

static void midi(uint8_t status, uint8_t d1, uint8_t d2, uint32_t t)
{
    uint8_t type = status & 0xF0;
    d1 &= 0x7F;
    if (type == 0x80 || (type == 0x90 && d2 == 0)) {
        s_down[d1] = false;
        s_wrong_key[d1] = false;
        // Length levels: letting go of the held key judges its length
        if (s_state == ST_PLAY) {
            uint32_t now = gui_now_ms();
            bt_answer_t v = bt_release(&s_round, d1, now);
            if (v == BT_RIGHT || v == BT_SHORT || v == BT_LONG) note_done(v, now);
        }
        return;
    }
    if (type != 0x90) return;
    s_down[d1] = true;
    s_wrong_key[d1] = false;
    if (s_state != ST_PLAY || s_caught_ms) return;      // the caught beetle's moment: wait
    uint32_t now = gui_now_ms();
    bt_answer_t a = bt_answer(&s_round, d1, now);
    if (a == BT_RIGHT) {
        note_done(BT_RIGHT, now);
    } else if (a == BT_HOLD) {
        s_ticks = 0;                                    // the metronome starts with the key
    } else if (a == BT_OCTAVE) {
        gui_toast(tr(S_BT_OCTAVE));
    } else if (!s_round.holding) {
        // (a neighbour brushed while holding a note counts for nothing: no feedback)
        s_wrong_key[d1] = true;
        s_wrong_ms = now ? now : 1;
    }
    lv_obj_invalidate(s_view);
}

static void build_play(void)
{
    lv_obj_clean(s_scr);
    s_panel = NULL;
    char title[64];
    snprintf(title, sizeof(title), tr(S_BT_LEVEL), s_level + 1);
    strlcat(title, " - ", sizeof(title));
    strlcat(title, tr_part(S_BT_LEVEL_NAMES, s_level), sizeof(title));
    status_bar_create(&s_bar, s_scr, theme_mode_caps(4), theme_mode_color(4), title);
    s_view = theme_box(s_scr);
    lv_obj_set_pos(s_view, 0, VIEW_Y);
    s_kbd_was_on = g_state.usb_state == USB_STATE_CONNECTED;
    lv_obj_set_size(s_view, 320, VIEW_H);
    lv_obj_add_event_cb(s_view, draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    const bt_level_t *lv = bt_level(s_level);
    keystrip_create(&s_keys, s_scr, keystrip_fit(lv->lo, lv->hi));
    bottom_bar_create(&s_bottom, s_scr);
    theme_set_text(s_bottom.right, tr(bt_level(s_level)->lengths ? S_BT_HOLD_IT : S_BT_CATCH));
}

static void start_round(int level)
{
    gui_modal_end();
    s_level = level;
    s_state = ST_PLAY;
    memset(s_down, 0, sizeof(s_down));
    memset(s_wrong_key, 0, sizeof(s_wrong_key));
    s_caught_ms = s_wrong_ms = 0;
    s_start_ms = gui_now_ms();
    bt_start(&s_round, level, esp_random(), library_beetles()->mastery, s_start_ms);
    build_play();
}

// --------------------------------------------------------------------------- level list

static void level_clicked(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (i > library_beetles()->unlocked) {
        gui_toast(tr(S_BT_PASS_HINT));
        return;
    }
    start_round(i);
}

static void back_clicked(lv_event_t *e)
{
    gui_show(SCR_HOME);
}

static void show_levels(void)
{
    gui_modal_end();
    s_state = ST_LEVELS;
    s_view = s_panel = NULL;
    memset(&s_keys, 0, sizeof(s_keys));
    s_bar.bar = NULL;
    lv_obj_clean(s_scr);
    header_create(s_scr, tr(S_MODE_BEETLES), back_clicked, NULL);
    const library_beetles_t *b = library_beetles();
    lv_obj_t *focus = NULL;
    // Two columns, scrolling: the focused level is always in view
    lv_obj_t *list = theme_box(s_scr);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(list, 0, HEADER_H + 2);
    lv_obj_set_size(list, 320, 240 - HEADER_H - 2 - 20);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_left(list, 8, 0);
    lv_obj_set_style_pad_top(list, 4, 0);
    lv_obj_set_style_pad_bottom(list, 4, 0);
    lv_obj_set_style_pad_column(list, 8, 0);
    lv_obj_set_style_pad_row(list, 4, 0);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_style_width(list, 3, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(list, COL_SCROLL, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(list, LV_OPA_COVER, LV_PART_SCROLLBAR);
    for (int i = 0; i < bt_level_count(); i++) {
        bool open = i <= b->unlocked;
        lv_obj_t *btn = theme_button(list, open ? COL_SURFACE : COL_BAR);
        lv_obj_set_size(btn, 148, 32);
        lv_obj_add_flag(btn, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
        lv_obj_set_style_radius(btn, 8, 0);
        char num[8];
        snprintf(num, sizeof(num), "%d", i + 1);
        lv_obj_t *d = theme_rect(btn, 6, 5, 22, 22, open ? theme_mode_color(4) : COL_LINE, LV_RADIUS_CIRCLE);
        lv_obj_center(theme_label(d, FONT_12, COL_BG, open ? num : PYT_SYMBOL_LOCK));
        const char *name = tr_part(S_BT_LEVEL_NAMES, i);
        lv_obj_t *nm = theme_label(btn, view_text_width(name, FONT_12) > 108 ? FONT_10 : FONT_12,
                                   open ? COL_TEXT : COL_MUTE, name);
        lv_obj_set_pos(nm, 34, 2);
        lv_obj_set_width(nm, 108);
        lv_label_set_long_mode(nm, LV_LABEL_LONG_DOT);
        if (b->best[i] != 255) {
            char pct[8];
            snprintf(pct, sizeof(pct), "%d%%", b->best[i]);
            lv_obj_set_pos(theme_label(btn, FONT_10, COL_TEAL, pct), 34, 16);
            lv_obj_t *md = medals_create(btn, history_medals(b->best[i]));
            lv_obj_align(md, LV_ALIGN_BOTTOM_RIGHT, -6, -4);
        }
        lv_obj_add_event_cb(btn, level_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        if (i == LV_MIN(b->unlocked, bt_level_count() - 1)) focus = btn;   // the newest open level
    }
    lv_obj_t *hint = theme_label(s_scr, FONT_12, COL_DIM, tr(S_BT_PASS_HINT));
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -3);
    if (focus) lv_group_focus_obj(focus);
}

// --------------------------------------------------------------------------- screen

static void create(lv_obj_t *scr)
{
    s_scr = scr;
    show_levels();
}

static void frame(uint32_t now)
{
    if (s_state == ST_LEVELS) return;
    if (s_bar.bar) status_bar_update(&s_bar);
    bool caught = s_caught_ms && now - s_caught_ms < CAUGHT_MS;
    if (s_state == ST_PLAY && bt_done(&s_round) && !caught) {
        finish_round();
        return;
    }
    if (s_state == ST_PLAY && s_caught_ms && !caught) {
        // The caught beetle's moment is over: the next one appears now, its time counts
        // from here
        s_caught_ms = 0;
        bt_shown(&s_round, now);
    }
    if (s_state == ST_PLAY) {
        // Holding a length: a tick on every beat, and a key held on and on is judged
        uint32_t held, want;
        if (bt_hold(&s_round, now, &held, &want)) {
            uint32_t beat = s_round.cur.len == BT_LEN_EIGHTH ? BT_BEAT_MS / 2 : BT_BEAT_MS;
            // The metronome is part of learning lengths: it ticks whatever the game
            // sounds setting; not after the note's time is over
            int beats = (int)(held / beat);
            if (beats > s_ticks && held <= want + bt_len_tolerance(want)) {
                s_ticks = beats;
                synth_sfx(SFX_TICK);
            }
        }
        bt_answer_t v = bt_tick(&s_round, now);
        if (v == BT_LONG) note_done(v, now);
        // The keyboard taken away mid-round: back to the levels (nothing kept); the
        // round's times would be meaningless after the "plug in" notice
        bool kbd_on = g_state.usb_state == USB_STATE_CONNECTED;
        if (s_kbd_was_on && !kbd_on) {
            show_levels();
            return;
        }
        s_kbd_was_on = kbd_on;
        update_bars();
        // Moving parts: the caught beetle's moment, the shake, the hint's time
        lv_obj_invalidate(s_view);
    }
    if (s_keys.box) update_keys(now);
}

static bool key(uint32_t k)
{
    if (k != LV_KEY_ESC) return false;
    if (s_state == ST_LEVELS) gui_show(SCR_HOME);
    else show_levels();                                 // a round left (nothing kept) or done
    return true;
}

static void leave(void)
{
    s_bar.bar = NULL;
    s_scr = s_view = s_panel = NULL;
    memset(&s_keys, 0, sizeof(s_keys));
}

const gui_screen_t scr_beetles = {.create = create, .frame = frame, .midi = midi, .key = key, .leave = leave};
