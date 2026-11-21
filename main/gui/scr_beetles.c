// Beetles: a note-reading trainer. A beetle sits on the staff where a note would be;
// the child presses its key to catch it (components/beetles has the rules). Four
// states on one screen: the level ladder, a round of 20 beetles, its pause card, and
// the result.
//
// Keys: the piano answers. Stop (back) pauses a round (Stop again: the levels), leaves
// the result and the levels; Play pauses and goes on; the arrows and the centre key
// move and choose in the lists and cards.

#include <limits.h>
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
#include "uiutil.h"
#include "views.h"
#include "widgets.h"

// The note card: one staff, only as wide as the clef and the note need, its line
// distance as big as the level's highest and lowest notes (ledger lines too) allow
// (layout_card). Length levels keep the small one: their beats go under it
#define GAP          s_gap
#define GAP_MIN      10
#define GAP_MAX      20
#define CAUGHT_MS    600                // the caught beetle shows where it sat
#define SHAKE_MS     350
#define VIEW_Y       STATUS_H
#define VIEW_H       (STRIP_Y - STATUS_H)
#define BEAT_R       13                 // length levels: the beat circles
#define BEAT_PITCH   34
#define COL_BEAT_RIM lv_color_hex(0xB9B19C)
#define COL_RING     lv_color_hex(0xA8E6D9)

typedef enum { ST_LEVELS, ST_PLAY, ST_PAUSE, ST_RESULT } state_t;

static state_t s_state;
static bt_round_t s_round;
static int s_level;
static uint32_t s_start_ms, s_caught_ms, s_wrong_ms, s_pause_ms;
static bt_note_t s_caught;               // shown for a moment after a catch
static bt_answer_t s_verdict;            // ... in the colour of how it went (lengths)
static uint32_t s_held_ms;               // ... and how long its key was held
static int s_ticks;                      // metronome beats played for the held key
static int s_octave_dir;                 // the right name in another octave: +1 go higher, -1 lower
static int s_note_no;                    // the note these belong to (s_round.asked)
static bool s_down[128], s_wrong_key[128], s_warn_key[128];
static lv_obj_t *s_scr, *s_view, *s_panel, *s_pause_why;
static status_bar_t s_bar;
static keystrip_t s_keys;
// A round from the levels starts with the leftmost white key: it tells the keyboard's
// OCTAVE shift (it doesn't report it), undone from then on (g_state.key_offset)
static bool s_gate;
static lv_obj_t *s_gate_chip;
static bottom_bar_t s_bottom;
// The sound's name for a moment when it changes during a round (tap on the bar's note
// icon, the keyboard's left/right arrows, its program buttons)
static lv_obj_t *s_instr_chip;
static uint32_t s_instr_chip_ms;
static int s_shown_instr;
static bool s_kbd_was_on;
static int s_gap = GAP_MIN;              // staff line distance this level
static int s_staff_top;                  // its top line (from the view's top)
static int s_staff_x0, s_staff_x1;       // its ends, the note's centre (from the view's left)
static int s_note_x;

static void show_levels(void);
static void start_round(int level, bool gate);
static void pause_round(const char *why);

static lv_color_t verdict_color(bt_answer_t v)
{
    return v == BT_SHORT ? COL_SUN : v == BT_LONG ? COL_CORAL : COL_TEAL;
}

// The note's name as the child knows it (letters or Do Re Mi), flats where written so
static void note_name(const bt_note_t *n, char *out, size_t len)
{
    theme_note_name(n->pitch, n->acc < 0 ? -1 : 0, false, false, out, len);
}

// "Next level: 90% first try, 3 s a note" (the text is a printf format)
static const char *pass_hint(void)
{
    static char buf[80];
    snprintf(buf, sizeof(buf), tr(S_BT_PASS_HINT));
    return buf;
}

static bool caught_now(uint32_t now)
{
    return s_caught_ms && now - s_caught_ms < CAUGHT_MS;
}

// The wrong beetle's shake: its offset now (0 when still)
static int shake_dx(uint32_t now)
{
    if (!s_wrong_ms || now - s_wrong_ms >= SHAKE_MS) return 0;
    return (int)(4 * sinf((float)(now - s_wrong_ms) / 30.0f));
}

// What the staff view shows, in numbers: it is drawn again only when they change.
// (Redrawing it every frame made the white paper flicker on the panel.)
#define VIEW_SIG 10
static uint32_t s_view_sig[VIEW_SIG];

static void view_sig(uint32_t now, uint32_t sig[VIEW_SIG])
{
    bool caught = caught_now(now);
    const bt_note_t *n = caught ? &s_caught : &s_round.cur;
    uint32_t held = 0, want = 0;
    bool holding = !caught && bt_hold(&s_round, now, &held, &want);
    uint32_t hold_state = 0;
    if (holding) {
        // The beats fill as it is held (a few steps a beat), the chip by the time held
        uint32_t tol = bt_len_tolerance(want);
        hold_state = 1 + held / 50 + (held + tol < want ? 0 : held > want + tol ? 2 : 1) * 1000000u;
    }
    sig[0] = (uint32_t)s_round.n_log | (uint32_t)caught << 8 | (uint32_t)s_verdict << 9 | (uint32_t)s_state << 12;
    sig[1] = (uint32_t)n->pitch | (uint32_t)(uint8_t)n->acc << 8 | (uint32_t)n->staff << 16 | (uint32_t)n->len << 24;
    sig[2] = (uint32_t)s_round.cur_wrong | (uint32_t)s_round.holding << 1 | (uint32_t)(s_octave_dir + 1) << 2;
    sig[3] = (uint32_t)(shake_dx(now) + 8);
    sig[4] = hold_state;
    sig[5] = caught ? s_held_ms : 0;
    sig[6] = (uint32_t)s_level;
    sig[7] = (uint32_t)s_round.asked;
    sig[8] = s_wrong_ms && now - s_wrong_ms < SHAKE_MS;   // (the marks go with the shake)
    sig[9] = 0;
}

static void view_refresh(uint32_t now)
{
    uint32_t sig[VIEW_SIG];
    view_sig(now, sig);
    if (memcmp(sig, s_view_sig, sizeof(sig)) == 0) return;
    memcpy(s_view_sig, sig, sizeof(sig));
    lv_obj_invalidate(s_view);
}

// The card's size and place for this level (the view is 320 wide, VIEW_H high)
static void layout_card(void)
{
    const bt_level_t *lv = bt_level(s_level);
    int lo = 0, hi = 8;                                  // the staff's own steps
    for (int p = lv->lo; p <= lv->hi; p++) {
        for (int staff = 0; staff < 2; staff++) {
            bool used = lv->clef == BT_CLEF_BOTH ? (staff ? p <= 60 : p >= 60) : staff == (lv->clef == BT_CLEF_BASS);
            if (!used) continue;
            notation_pos_t np = notation_place((uint8_t)p, staff ? STAFF_BASS : STAFF_TREBLE, 0, SONG_ACC_NONE);
            // a step either way: the beetle's own size, and the other spelling of a black key
            if (np.step - 1 < lo) lo = np.step - 1;
            if (np.step + 1 > hi) hi = np.step + 1;
        }
    }
    if (lv->lengths) {
        s_gap = GAP_MIN;
        s_staff_top = 30;
    } else {
        int band_top = lv->find ? 56 : 34, band_bot = VIEW_H - 6;    // under the chips
        int gap = 2 * (band_bot - band_top) / (hi - lo + 1);
        s_gap = gap < GAP_MIN ? GAP_MIN : gap > GAP_MAX ? GAP_MAX : gap;
        // the notes' whole span in the middle of the band
        s_staff_top = (band_top + band_bot) / 2 - (16 - hi - lo) * s_gap / 4;
    }
    int w = 11 * s_gap + 12;
    s_staff_x0 = 160 - w / 2;
    s_staff_x1 = 160 + w / 2;
    s_note_x = s_staff_x0 + 8 * s_gap + 6;
}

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

// The music glyphs: made for a 20 px staff, scaled down to this one (positions are
// worked out with the 6 px ones' sizes, the same shapes)
static void glyph(lv_layer_t *layer, const lv_image_dsc_t *g, int x, int y, lv_color_t c)
{
    g = g == &glyph_treble ? &glyph_treble_big : g == &glyph_bass ? &glyph_bass_big
      : g == &glyph_sharp ? &glyph_sharp_big : g == &glyph_flat ? &glyph_flat_big
      : g == &glyph_natural ? &glyph_natural_big : g;
    bool big = g == &glyph_treble_big || g == &glyph_bass_big || g == &glyph_sharp_big || g == &glyph_flat_big ||
               g == &glyph_natural_big;
    lv_draw_image_dsc_t d;
    lv_draw_image_dsc_init(&d);
    d.src = g;
    d.recolor = c;
    d.recolor_opa = LV_OPA_COVER;
    d.scale_x = d.scale_y = 256 * GAP / (big ? 20 : 6);
    d.pivot.x = 0;
    d.pivot.y = 0;
    lv_area_t a = {x, y, x + g->header.w - 1, y + g->header.h - 1};
    lv_draw_image(layer, &d, &a);
}

// A filled disc (width 0) or a ring
static void circle(lv_layer_t *layer, int cx, int cy, int r, lv_color_t c, int width)
{
    if (width) view_frame(layer, cx - r, cy - r, cx + r, cy + r, c, width, LV_RADIUS_CIRCLE);
    else view_fill(layer, cx - r, cy - r, cx + r, cy + r, c, LV_RADIUS_CIRCLE);
}

// A beetle the size of a note head: body, head with antennae, three legs a side. On
// length levels it is also the note's shape: hollow for half and whole notes, a stem
// (up below the middle line), a flag for an eighth, a dot for a dotted half.
static void beetle(lv_layer_t *layer, int cx, int cy, lv_color_t body, uint8_t len, bool stem_up, bool on_line)
{
    // (sized for a 10 px staff, grown with it)
    int bw = GAP + 8 * GAP / 10, bh = GAP + 2 * GAP / 10, u = GAP;
    for (int k = -1; k <= 1; k++) {
        int lx = cx + k * 5 * u / 10;
        line(layer, lx, cy - bh / 2, lx + k * 2 - 2, cy - bh / 2 - 4 * u / 10, COL_INK, 2);
        line(layer, lx, cy + bh / 2, lx + k * 2 - 2, cy + bh / 2 + 4 * u / 10, COL_INK, 2);
    }
    line(layer, cx - bw / 2 - 2, cy - 2, cx - bw / 2 - 8 * u / 10, cy - 7 * u / 10, COL_INK, u >= 16 ? 2 : 1);   // antennae
    line(layer, cx - bw / 2 - 2, cy + 2, cx - bw / 2 - 8 * u / 10, cy + 7 * u / 10, COL_INK, u >= 16 ? 2 : 1);
    view_fill(layer, cx - bw / 2 - 5 * u / 10, cy - 3 * u / 10, cx - bw / 2 + 1, cy + 3 * u / 10, COL_INK,
              LV_RADIUS_CIRCLE);                                                                  // head
    bool hollow = len == BT_LEN_HALF || len == BT_LEN_DOTTED_HALF || len == BT_LEN_WHOLE;
    if (hollow) {
        view_fill(layer, cx - bw / 2, cy - bh / 2, cx + bw / 2, cy + bh / 2, COL_PAPER, LV_RADIUS_CIRCLE);
        view_frame(layer, cx - bw / 2, cy - bh / 2, cx + bw / 2, cy + bh / 2, body, 3, LV_RADIUS_CIRCLE);
    } else {
        view_fill(layer, cx - bw / 2, cy - bh / 2, cx + bw / 2, cy + bh / 2, body, LV_RADIUS_CIRCLE);
        line(layer, cx - bw / 2 + 4, cy, cx + bw / 2 - 2, cy, COL_INK, 1);                    // the wings' seam
        int sp = 2 * u / 10;                                                                  // spots
        view_fill(layer, cx + 1, cy - bh / 2 + 2, cx + 1 + sp, cy - bh / 2 + 2 + sp, COL_INK, 1);
        view_fill(layer, cx + 3, cy + 2, cx + 3 + sp, cy + 2 + sp, COL_INK, 1);
    }
    if (len && len != BT_LEN_WHOLE) {
        int sx = stem_up ? cx + bw / 2 - 1 : cx - bw / 2 + 1;
        int sy = stem_up ? cy - 7 * GAP / 2 : cy + 7 * GAP / 2;
        line(layer, sx, cy, sx, sy, COL_INK, 2);
        if (len == BT_LEN_EIGHTH) {
            line(layer, sx, sy, sx + 9, sy + (stem_up ? 12 : -12), COL_INK, 2);
            line(layer, sx + 9, sy + (stem_up ? 12 : -12), sx + 7, sy + (stem_up ? 20 : -20), COL_INK, 2);
        }
    }
    if (len == BT_LEN_DOTTED_HALF) {
        // The dot sits in a space: a note on a line has it in the space above
        int dy = on_line ? -GAP / 2 : 0;
        view_fill(layer, cx + bw / 2 + 5, cy + dy - 2, cx + bw / 2 + 9, cy + dy + 2, COL_INK, LV_RADIUS_CIRCLE);
    }
}

// The note on the staff (ledger lines, accidental, the beetle); returns its y
static int draw_note(lv_layer_t *layer, int top, const bt_note_t *n, int cx, lv_color_t body)
{
    notation_pos_t p = notation_place(n->pitch, n->staff ? STAFF_BASS : STAFF_TREBLE, 0,
                                      n->acc ? n->acc : SONG_ACC_NONE);
    int cy = top + 4 * GAP - p.step * GAP / 2;
    for (int k = 1; k <= p.ledger_below; k++) {
        int y = top + 4 * GAP + k * GAP;
        line(layer, cx - GAP - 4, y, cx + GAP + 4, y, COL_INK, GAP >= 16 ? 2 : 1);
    }
    for (int k = 1; k <= p.ledger_above; k++) {
        int y = top - k * GAP;
        line(layer, cx - GAP - 4, y, cx + GAP + 4, y, COL_INK, GAP >= 16 ? 2 : 1);
    }
    const lv_image_dsc_t *acc = p.acc == ACC_SHARP ? &glyph_sharp : p.acc == ACC_FLAT ? &glyph_flat
                              : p.acc == ACC_NATURAL ? &glyph_natural : NULL;
    if (acc) {
        int aw = acc->header.w * GAP / 6, ah = acc->header.h * GAP / 6;
        int ay = p.acc == ACC_FLAT ? cy - ah + GAP / 2 + 2 : cy - ah / 2;
        glyph(layer, acc, cx - GAP - 8 - aw - 4, ay, COL_INK);
    }
    beetle(layer, cx, cy, body, n->len, p.step < 4, p.step % 2 == 0);
    return cy;
}

// One beat circle: a rim, filled like a pie for the part held, the beat's number
static void beat_circle(lv_layer_t *layer, int cx, int cy, float part, lv_color_t fill, const char *label)
{
    if (part >= 1.0f) {
        circle(layer, cx, cy, BEAT_R, fill, 0);
    } else if (part > 0.02f) {
        lv_draw_arc_dsc_t d;
        lv_draw_arc_dsc_init(&d);
        d.center.x = cx;
        d.center.y = cy;
        d.radius = BEAT_R;
        d.width = BEAT_R;
        d.start_angle = 270;
        d.end_angle = (270 + (int)(part * 360.0f)) % 360;
        d.color = fill;
        lv_draw_arc(layer, &d);
    }
    circle(layer, cx, cy, BEAT_R, COL_BEAT_RIM, 2);
    view_text(layer, label, cx - BEAT_R, cy - FONT_12->line_height / 2, 2 * BEAT_R, FONT_12, COL_INK,
              LV_TEXT_ALIGN_CENTER);
}

// Length levels: a circle a beat (an eighth: one "½"), filling while the key is held;
// after the note, in the colour of how it went, with a "+" when it was held too long
static void draw_beats(lv_layer_t *layer, int ox, int y, const bt_note_t *n, bool caught, uint32_t now)
{
    uint32_t held = 0, want = (uint32_t)n->len * BT_BEAT_MS / 2;
    bool holding = !caught && bt_hold(&s_round, now, &held, &want);
    if (caught) held = s_held_ms;
    int beats = n->len == BT_LEN_EIGHTH ? 1 : n->len / 2;
    uint32_t beat_ms = n->len == BT_LEN_EIGHTH ? BT_BEAT_MS / 2 : BT_BEAT_MS;
    bool over = (holding || caught) && held > want + bt_len_tolerance(want);
    int n_circles = beats + (over ? 1 : 0);
    int x0 = ox + s_note_x - (n_circles - 1) * BEAT_PITCH / 2;
    lv_color_t fill = caught ? verdict_color(s_verdict) : COL_TEAL;
    for (int b = 0; b < beats; b++) {
        float part = 0;
        if (holding || caught) part = ((float)held - (float)b * beat_ms) / (float)beat_ms;
        if (part < 0) part = 0;
        char num[12];
        if (n->len == BT_LEN_EIGHTH) strlcpy(num, "\xC2\xBD", sizeof(num));   // ½
        else snprintf(num, sizeof(num), "%d", b + 1);
        beat_circle(layer, x0 + b * BEAT_PITCH, y, part, fill, num);
    }
    if (over) {
        int x = x0 + beats * BEAT_PITCH;
        circle(layer, x, y, BEAT_R, COL_CORAL, 0);
        view_text(layer, "+", x - BEAT_R, y - FONT_14->line_height / 2, 2 * BEAT_R, FONT_14, COL_INK,
                  LV_TEXT_ALIGN_CENTER);
    }
}

static void draw_cb(lv_event_t *e)
{
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t a;
    lv_obj_get_coords(lv_event_get_target(e), &a);
    int ox = a.x1, oy = a.y1, w = lv_area_get_width(&a);
    uint32_t now = gui_now_ms();
    const bt_level_t *lv = bt_level(s_level);

    view_fill(layer, ox, oy, ox + w - 1, a.y2, COL_PAPER, 0);
    // The round so far: a thin line along the top
    if (s_round.n_log > 0) view_fill(layer, ox, oy, ox + w * s_round.n_log / BT_ROUND - 1, oy + 2, COL_LILAC, 0);
    bool caught = caught_now(now);
    const bt_note_t *n = caught ? &s_caught : &s_round.cur;
    // Length levels: the staff higher, the beats under it
    int top = oy + s_staff_top;
    int line_w = GAP >= 16 ? 2 : 1;
    for (int k = 0; k < 5; k++) {
        line(layer, ox + s_staff_x0, top + k * GAP, ox + s_staff_x1, top + k * GAP, COL_STAFF, line_w);
    }
    if (n->staff) glyph(layer, &glyph_bass, ox + s_staff_x0 + GAP * 2 / 10 + 6, top - GAP / 5, COL_INK);
    else glyph(layer, &glyph_treble, ox + s_staff_x0 + 6, top - 10 * GAP / 6 - 4 * GAP / 10, COL_INK);

    int cx = ox + s_note_x, mid = ox + w / 2, len_chip_y = oy + 124;
    // The chips go at the top (the card leaves room there), on length levels under the
    // staff when the beetle sits up there
    notation_pos_t np = notation_place(n->pitch, n->staff ? STAFF_BASS : STAFF_TREBLE, 0, n->acc ? n->acc : SONG_ACC_NONE);
    bool high = lv->lengths && top + 4 * GAP - np.step * GAP / 2 - 26 < oy + 30;
    int chip_y = !high ? oy + 6 : len_chip_y;
    char buf[64], name[16];
    if (caught) {
        lv_color_t c = verdict_color(s_verdict);
        int cy = draw_note(layer, top, n, cx, c);
        if (s_verdict == BT_RIGHT) {
            circle(layer, cx, cy, 24 * GAP / 10, COL_RING, 2);
            circle(layer, cx, cy, 16 * GAP / 10, COL_TEAL, 2);
            if (lv->find) {
                note_name(n, name, sizeof(name));
                char here[48];
                snprintf(here, sizeof(here), tr(S_BT_HERE_IS), name);
                snprintf(buf, sizeof(buf), LV_SYMBOL_OK " %s", here);
            } else {
                snprintf(buf, sizeof(buf), LV_SYMBOL_OK " %s", tr(S_BT_CAUGHT));
            }
            view_chip(layer, buf, mid, chip_y, 22, FONT_14, COL_TEAL, COL_INK);
        } else {
            view_chip(layer, tr(s_verdict == BT_SHORT ? S_BT_TOO_SHORT : S_TOO_LONG), mid, len_chip_y, 22, FONT_14, c,
                      COL_INK);
        }
    } else if (lv->find) {
        // Name only: the beetle shows up where it sits once it is caught
        note_name(n, name, sizeof(name));
        snprintf(buf, sizeof(buf), tr(S_BT_WHERE), name);
        view_chip(layer, buf, mid + 20, oy + 14, 36, FONT_20, s_round.cur_wrong ? COL_CORAL : COL_LILAC, COL_INK);
    } else {
        // Wrong key: it shakes for a moment and stays coral until it is found
        int dx = 0;
        dx = shake_dx(now);
        bool wrong = s_round.cur_wrong;
        int cy = draw_note(layer, top, n, cx + dx, wrong ? COL_CORAL : COL_LILAC);
        if (dx) {
            for (int k = 0; k < 2; k++) {                // motion marks either side
                int d = 26 * GAP / 10 + k * 4;
                line(layer, cx - d, cy - 4, cx - d, cy + 4, COL_CORAL, 2);
                line(layer, cx + d - 2, cy - 4, cx + d - 2, cy + 4, COL_CORAL, 2);
            }
        }
        if (s_octave_dir && !s_round.holding) {
            snprintf(buf, sizeof(buf), "%s %s", s_octave_dir > 0 ? LV_SYMBOL_UP : LV_SYMBOL_DOWN, tr(S_BT_OCTAVE));
            view_chip(layer, buf, mid, chip_y, 22, FONT_14, COL_SKY, COL_INK);
        } else if (wrong && !s_round.holding) {
            view_chip(layer, tr(S_BT_WRONG), mid, chip_y, 22, FONT_14, COL_CORAL, COL_INK);
        }
    }

    if (n->len && !lv->find) {
        draw_beats(layer, ox, oy + 98, n, caught, now);
        uint32_t held, want;
        if (!caught && bt_hold(&s_round, now, &held, &want)) {
            uint32_t tol = bt_len_tolerance(want);
            bool early = held + tol < want, late = held > want + tol;
            const char *t = tr(early ? S_KEEP_HOLDING : late ? S_TOO_LONG : S_LET_GO);
            view_chip(layer, t, mid, len_chip_y, 22, FONT_14, early ? COL_BG : late ? COL_CORAL : COL_TEAL,
                      early ? COL_TEXT : COL_INK);
        }
    }
}

// --------------------------------------------------------------------------- the round

static void update_keys(uint32_t now)
{
    uint8_t st[128] = {0};
    if (s_gate && s_state != ST_LEVELS) {
        st[UU_KEYBOARD_LO] = KEY_NEXT;                  // the key that starts it
        keystrip_update(&s_keys, st);
        return;
    }
    // The key glows when the hint is due (fading with the levels; always after a wrong key)
    if (s_state == ST_PLAY && bt_hint_due(&s_round, now)) st[s_round.cur.pitch] = KEY_NEXT;
    for (int p = 0; p < 128; p++) {
        if (s_down[p]) st[p] = s_wrong_key[p] ? KEY_WRONG : s_warn_key[p] ? KEY_WARN : KEY_HELD;
    }
    keystrip_update(&s_keys, st);
}

// "G sits on line 2": where the caught note is written (name-only levels)
static void where_text(const bt_note_t *n, char *out, size_t len)
{
    notation_pos_t p = notation_place(n->pitch, n->staff ? STAFF_BASS : STAFF_TREBLE, 0,
                                      n->acc ? n->acc : SONG_ACC_NONE);
    char name[24];
    note_name(n, name, sizeof(name));
    if (p.step < 0) snprintf(out, len, tr(S_BT_BELOW), name);
    else if (p.step > 8) snprintf(out, len, tr(S_BT_ABOVE), name);
    else if (p.step % 2 == 0) snprintf(out, len, tr(S_BT_ON_LINE), name, p.step / 2 + 1);
    else snprintf(out, len, tr(S_BT_IN_SPACE), name, (p.step + 1) / 2);
}

// "Half note: 2 beats"
static const char *len_text(uint8_t len)
{
    int i = len == BT_LEN_EIGHTH ? 0 : len == BT_LEN_QUARTER ? 1 : len == BT_LEN_HALF ? 2
          : len == BT_LEN_DOTTED_HALF ? 3 : 4;
    return tr_part(S_BT_LEN_DESC, i);
}

static void update_bars(uint32_t now)
{
    char buf[64], name[16];               // (set only when changed: theme_set_text compares)
    snprintf(buf, sizeof(buf), "%d / %d", s_round.asked, BT_ROUND);
    status_bar_set_info(&s_bar, buf);
    snprintf(buf, sizeof(buf), tr(S_RIGHT_N), (unsigned long)s_round.right);
    theme_set_text(s_bottom.l[0], buf);
    theme_set_text_color(s_bottom.l[0], COL_TEAL);
    snprintf(buf, sizeof(buf), tr(S_STREAK_N), (unsigned long)s_round.streak);
    theme_set_text(s_bottom.l[1], buf);

    // What to do now, on the right
    const bt_level_t *lv = bt_level(s_level);
    const bt_note_t *n = &s_round.cur;
    if (s_gate) {
        buf[0] = '\0';                                 // (the chip asks for the first key)
    } else if (caught_now(now)) {
        if (s_caught.len && s_verdict != BT_RIGHT) strlcpy(buf, len_text(s_caught.len), sizeof(buf));
        else if (lv->find) where_text(&s_caught, buf, sizeof(buf));
        else strlcpy(buf, tr(S_BT_NEXT_BEETLE), sizeof(buf));
    } else if (s_octave_dir && !s_round.holding) {
        strlcpy(buf, tr(s_octave_dir > 0 ? S_BT_HIGHER : S_BT_LOWER), sizeof(buf));
    } else if (s_round.cur_wrong && !s_round.holding) {
        strlcpy(buf, tr(S_BT_TRY_AGAIN), sizeof(buf));
    } else if (lv->find) {
        note_name(n, name, sizeof(name));
        snprintf(buf, sizeof(buf), tr(S_BT_FIND_ON), name);
    } else if (n->len) {
        strlcpy(buf, len_text(n->len), sizeof(buf));
    } else {
        strlcpy(buf, tr(S_BT_CATCH), sizeof(buf));
    }
    theme_set_text(s_bottom.right, buf);
    theme_set_text_color(s_bottom.right, COL_LILAC);
}

// A button of the result and pause cards: lilac when focused; a disabled one is dim
// and left out of the focus order
static lv_obj_t *card_button(lv_obj_t *p, int x, int y, int w, const char *icon, const char *text, bool enabled,
                             lv_event_cb_t cb, int what)
{
    lv_obj_t *b = theme_button(p, COL_SURFACE2);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, 36);
    lv_obj_set_style_radius(b, 18, 0);
    lv_obj_set_style_bg_color(b, COL_LILAC, LV_STATE_FOCUSED);
    lv_obj_t *row = theme_box(b);
    lv_obj_set_size(row, w - 8, 36);
    lv_obj_center(row);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 6, 0);
    lv_color_t fg = enabled ? COL_TEXT : COL_MUTE;
    // The icon only when the text fits next to it (longer languages: just the text)
    int tw = view_text_width(text, FONT_14) + 2, iw = view_text_width(icon, FONT_14) + 6, room = w - 12;
    if (tw + iw <= room || !enabled) {
        theme_label(row, FONT_14, fg, icon);
        room -= iw;
    }
    lv_obj_t *l = theme_label(row, FONT_14, fg, text);
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    lv_obj_set_size(l, LV_MIN(room, tw), FONT_14->line_height);
    if (enabled) {
        lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, (void *)(intptr_t)what);
    } else {
        lv_obj_remove_flag(b, LV_OBJ_FLAG_CLICKABLE);
        lv_group_remove_obj(b);
    }
    return b;
}

// A card over the screen: surface, a lilac rim, its own focus group
static lv_obj_t *card(int x, int y, int w, int h)
{
    gui_modal_begin();
    lv_obj_t *p = theme_rect(s_scr, x, y, w, h, COL_SURFACE, 12);
    lv_obj_set_style_border_color(p, COL_LILAC, 0);
    lv_obj_set_style_border_width(p, 2, 0);
    lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);      // taps don't fall through
    s_panel = p;
    return p;
}

// The level list - or, for a lesson of the course, back to it
static void leave_round(void)
{
    if (g_gui.course_handoff == CO_HANDOFF_BEETLES) gui_show(SCR_COURSE);
    else show_levels();
}

static void result_clicked(lv_event_t *e)
{
    int what = (int)(intptr_t)lv_event_get_user_data(e);
    if (what == 0) start_round(s_level, false);         // (the keyboard's shift is known)
    else if (what == 1) start_round(s_level + 1, false);
    else leave_round();
}

static void finish_round(void)
{
    bt_result_t res = bt_result(&s_round);
    library_beetles_t *b = library_beetles();
    bool level_up = false;
    if (b->best[s_level] == 255 || res.pct > b->best[s_level]) b->best[s_level] = (uint8_t)res.pct;
    if (res.passed && s_level == b->unlocked) {
        // (after the last level: unlocked = the level count, all passed)
        b->unlocked = (uint8_t)(s_level + 1);
        level_up = s_level + 1 < bt_level_count();
    }
    library_beetles_save();
    if (g_gui.course_handoff == CO_HANDOFF_BEETLES) {
        g_gui.course_result = true;
        g_gui.course_passed |= res.passed;
        if (res.pct > g_gui.course_pct) g_gui.course_pct = (int16_t)res.pct;
    }
    // Into the history like a practice run (the week view, the web page's progress)
    history_rec_t rec = {.mode = HISTORY_MODE_BEETLES, .accuracy = (int16_t)res.pct,
                         .timing_ms = (int16_t)(res.median_ms > 32767 ? 32767 : res.median_ms), .duration_pct = -1,
                         .tempo_bpm = -1, .keys = (uint32_t)(s_round.asked + s_round.wrong_keys),
                         .elapsed_s = (gui_now_ms() - s_start_ms) / 1000, .best_streak = (uint32_t)s_round.best_streak,
                         .level = (int8_t)s_level};
    history_set_player(&rec, library_settings()->name);
    library_history_add(&rec);

    s_state = ST_RESULT;
    if (s_bottom.bar) lv_obj_add_flag(s_bottom.bar, LV_OBJ_FLAG_HIDDEN);   // (it would peek out below)
    lv_obj_t *p = card(6, VIEW_Y + 4, 308, 212);
    char buf[96], t[112];

    // Right the first time, round an arc
    lv_obj_t *arc = lv_arc_create(p);
    lv_obj_remove_style_all(arc);
    lv_obj_set_pos(arc, 8, 8);
    lv_obj_set_size(arc, 72, 72);
    lv_arc_set_bg_angles(arc, 0, 360);
    lv_arc_set_rotation(arc, 270);
    lv_arc_set_range(arc, 0, 100);
    lv_arc_set_value(arc, res.pct);
    lv_obj_set_style_arc_width(arc, 7, 0);
    lv_obj_set_style_arc_color(arc, COL_LINE, 0);
    lv_obj_set_style_arc_width(arc, 7, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, res.passed ? COL_TEAL : COL_SUN, LV_PART_INDICATOR);
    lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
    lv_group_remove_obj(arc);
    snprintf(buf, sizeof(buf), "%d%%", res.pct);
    lv_obj_align(theme_label(arc, FONT_20, COL_TEXT, buf), LV_ALIGN_CENTER, 0, -5);
    lv_obj_align(theme_label(arc, FONT_10, COL_DIM, tr(S_BT_FIRST_TRY)), LV_ALIGN_CENTER, 0, 13);

    // The verdict, the time a note, and what it opened (or what it takes)
    beetle_icon_create(p, 96, 14, COL_SUN);
    i18n_str_t title = res.passed ? S_BT_SUPER : res.pct >= 70 ? S_BT_NEARLY : S_BT_KEEP;
    lv_obj_t *tl = theme_label(p, FONT_20, COL_SUN, tr(title));
    lv_obj_set_pos(tl, 120, 8);
    lv_obj_set_width(tl, 176);
    lv_label_set_long_mode(tl, LV_LABEL_LONG_DOT);
    snprintf(buf, sizeof(buf), "%lu.%lu %s", (unsigned long)(res.median_ms / 1000),
             (unsigned long)(res.median_ms % 1000 / 100), tr(S_BT_PER_NOTE));
    lv_obj_set_pos(theme_label(p, FONT_14, COL_TEXT, buf), 96, 36);
    bool last = s_level + 1 >= bt_level_count();
    bool next_open = !last && s_level + 1 <= b->unlocked;
    if (level_up) {
        snprintf(buf, sizeof(buf), tr(S_BT_OPEN), s_level + 2, tr_part(S_BT_LEVEL_NAMES, s_level + 1));
        snprintf(t, sizeof(t), LV_SYMBOL_OK " %s", buf);
        lv_obj_t *c = theme_rect(p, 96, 58, LV_MIN(view_text_width(t, FONT_12) + 20, 200), 24, COL_LILAC, 12);
        lv_obj_t *cl = theme_label(c, FONT_12, COL_INK, t);
        lv_obj_set_width(cl, lv_obj_get_width(c) - 20);
        lv_label_set_long_mode(cl, LV_LABEL_LONG_DOT);
        lv_obj_center(cl);
    } else if (!next_open && !last) {
        snprintf(buf, sizeof(buf), tr(S_BT_NEED), s_level + 2);
        snprintf(t, sizeof(t), PYT_SYMBOL_LOCK "  %s", buf);
        lv_obj_t *nl = theme_label(p, FONT_12, COL_DIM, t);
        lv_obj_set_pos(nl, 96, 62);
        lv_obj_set_width(nl, 200);
        lv_label_set_long_mode(nl, LV_LABEL_LONG_DOT);
    } else {
        lv_obj_set_pos(medals_create(p, history_medals(res.pct)), 96, 66);
    }

    // Every beetle of the round in order: teal first time, sun slow, coral helped
    for (int i = 0; i < s_round.n_log; i++) {
        const bt_log_t *l = &s_round.log[i];
        lv_color_t c = l->outcome == BT_OUT_FAST ? COL_TEAL : l->outcome == BT_OUT_SLOW ? COL_SUN : COL_CORAL;
        lv_obj_t *chip = theme_rect(p, 8 + (i % 10) * 29, 92 + (i / 10) * 22, 26, 18, c, 5);
        char nm[24];
        theme_note_name(l->pitch, l->acc < 0 ? -1 : 0, false, true, nm, sizeof(nm));
        lv_obj_center(theme_label(chip, view_text_width(nm, FONT_12) > 22 ? FONT_10 : FONT_12, COL_INK, nm));
    }
    lv_color_t cols[3] = {COL_TEAL, COL_SUN, COL_CORAL};
    if (bt_level(s_level)->lengths) {
        // Lengths: right, too short, too long, and a bar of the three
        lv_obj_set_pos(theme_label(p, FONT_12, COL_DIM, tr(S_BT_LENGTH)), 8, 136);
        int parts[3] = {s_round.len_good, s_round.len_short, s_round.len_long};
        static const i18n_str_t names[3] = {S_RIGHT_N, S_SHORT_N, S_LONG_N};
        lv_obj_t *cnt = theme_box(p);
        lv_obj_set_size(cnt, 220, 16);
        lv_obj_align(cnt, LV_ALIGN_TOP_RIGHT, -8, 136);
        lv_obj_set_flex_flow(cnt, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(cnt, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(cnt, 8, 0);
        for (int k = 0; k < 3; k++) {
            snprintf(buf, sizeof(buf), tr(names[k]), (unsigned long)parts[k]);
            theme_label(cnt, FONT_12, cols[k], buf);
        }
        int total = parts[0] + parts[1] + parts[2], x = 8;
        const int bw = 288;
        theme_rect(p, 8, 154, bw, 6, COL_LINE, 3);
        for (int k = 0; k < 3 && total > 0; k++) {
            int pw = parts[k] * bw / total;
            if (k == 2 && parts[k]) pw = 8 + bw - x;    // (the rounding's last pixels)
            if (pw > 0) theme_rect(p, x, 154, pw, 6, cols[k], 0);
            x += pw;
        }
    } else {
        // The legend
        lv_obj_t *lg = theme_box(p);
        lv_obj_set_pos(lg, 8, 140);
        lv_obj_set_size(lg, 290, 16);
        lv_obj_set_flex_flow(lg, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(lg, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(lg, 4, 0);
        for (int k = 0; k < 3; k++) {
            theme_rect(lg, 0, 0, 7, 7, cols[k], LV_RADIUS_CIRCLE);
            lv_obj_t *lt = theme_label(lg, FONT_10, COL_DIM, tr_part(S_BT_LEGEND, k));
            lv_obj_set_style_margin_right(lt, 8, 0);
        }
    }

    // Again, Next level (locked: dim, not in the focus order; none after the last), Levels.
    // For the course: Again, and back to it
    lv_obj_t *again, *next = NULL;
    if (g_gui.course_handoff == CO_HANDOFF_BEETLES) {
        again = card_button(p, 8, 166, 140, LV_SYMBOL_REFRESH, tr(S_AGAIN), true, result_clicked, 0);
        char back[40];
        snprintf(back, sizeof(back), "%s", tr(S_CO_BACK_TO_COURSE));
        next = card_button(p, 154, 166, 146, LV_SYMBOL_NEXT, back, true, result_clicked, 2);
        lv_group_focus_obj(g_gui.course_passed ? next : again);
        return;
    }
    if (last) {
        again = card_button(p, 8, 166, 140, LV_SYMBOL_REFRESH, tr(S_AGAIN), true, result_clicked, 0);
        card_button(p, 154, 166, 146, LV_SYMBOL_LIST, tr(S_BT_LEVELS), true, result_clicked, 2);
    } else {
        again = card_button(p, 8, 166, 82, LV_SYMBOL_REFRESH, tr(S_AGAIN), true, result_clicked, 0);
        next = card_button(p, 96, 166, 116, next_open ? LV_SYMBOL_NEXT : PYT_SYMBOL_LOCK, tr(S_BT_NEXT_LEVEL),
                           next_open, result_clicked, 1);
        card_button(p, 218, 166, 82, LV_SYMBOL_LIST, tr(S_BT_LEVELS), true, result_clicked, 2);
    }
    lv_group_focus_obj(level_up && next_open ? next : again);
}

// A note finished: shown for a moment in the colour of how it went
static void note_done(bt_answer_t verdict, uint32_t now, uint32_t held)
{
    s_caught = s_round.answered;
    s_caught_ms = now ? now : 1;
    s_verdict = verdict;
    s_held_ms = held;
    if (verdict == BT_RIGHT && (library_game() & LIBRARY_GAME_SOUNDS)) synth_sfx(SFX_CATCH);
}

static void gate_open(void)
{
    s_gate = false;
    if (s_gate_chip) lv_obj_add_flag(s_gate_chip, LV_OBJ_FLAG_HIDDEN);
    uint32_t now = gui_now_ms();
    s_start_ms = now;                                   // the round starts now
    bt_resume(&s_round, now);
    lv_obj_invalidate(s_view);
}

static void midi(uint8_t status, uint8_t d1, uint8_t d2, uint32_t t)
{
    uint8_t type = status & 0xF0;
    d1 &= 0x7F;
    if (type == 0x80 || (type == 0x90 && d2 == 0)) {
        s_down[d1] = false;
        s_wrong_key[d1] = s_warn_key[d1] = false;
        // Length levels: letting go of the held key judges its length
        if (s_state == ST_PLAY) {
            uint32_t now = gui_now_ms(), held = now - s_round.press_ms;
            bt_answer_t v = bt_release(&s_round, d1, now);
            if (v == BT_RIGHT || v == BT_SHORT || v == BT_LONG) note_done(v, now, held);
        }
        return;
    }
    if (type != 0x90) return;
    s_down[d1] = true;
    if (s_gate && s_state == ST_PLAY) {
        s_down[d1] = false;
        int off = uu_start_offset(d1 - g_state.key_offset);
        if (off == INT_MIN) {
            theme_set_color(s_gate_chip, COL_CORAL);    // another key: that one, please
            return;
        }
        g_state.key_offset = off;
        gate_open();
        return;
    }
    // Shifted meanwhile (a key beyond the keyboard as it was): the next keys follow
    if (s_state == ST_PLAY) g_state.key_offset = uu_offset_follow(g_state.key_offset, d1);
    s_wrong_key[d1] = s_warn_key[d1] = false;
    if (s_state != ST_PLAY || s_caught_ms) return;      // the caught beetle's moment: wait
    uint32_t now = gui_now_ms();
    uint8_t want = s_round.cur.pitch;
    bt_answer_t a = bt_answer(&s_round, d1, now);
    if (a == BT_RIGHT) {
        note_done(BT_RIGHT, now, 0);
    } else if (a == BT_HOLD) {
        s_ticks = 0;                                    // the metronome starts with the key
        s_octave_dir = 0;
    } else if (a == BT_OCTAVE) {
        // The right name: an arrow to the right octave, the key in sun
        s_warn_key[d1] = true;
        s_octave_dir = want > d1 ? 1 : -1;
    } else if (!s_round.holding) {
        // (a neighbour brushed while holding a note counts for nothing: no feedback)
        s_wrong_key[d1] = true;
        s_wrong_ms = now ? now : 1;
        s_octave_dir = 0;
    }
    lv_obj_invalidate(s_view);
}

static void bar_clicked(lv_event_t *e)
{
    pause_round(NULL);
}

static void instrument_step(int d)
{
    int n = synth_patch_count();
    gui_set_instrument((g_state.instrument + n + d) % n);
}

static void instr_clicked(lv_event_t *e)
{
    instrument_step(1);
}

static void instr_chip_frame(uint32_t now)
{
    if (!s_instr_chip) return;
    if (g_state.instrument != s_shown_instr) {
        s_shown_instr = g_state.instrument;
        char t[48];
        snprintf(t, sizeof(t), LV_SYMBOL_AUDIO "  %s", theme_patch_name(s_shown_instr));
        theme_set_text(lv_obj_get_child(s_instr_chip, 0), t);
        lv_obj_set_width(s_instr_chip, view_text_width(t, FONT_12) + 24);
        lv_obj_align(s_instr_chip, LV_ALIGN_TOP_MID, 0, STRIP_Y - 26);
        lv_obj_remove_flag(s_instr_chip, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(s_instr_chip);
        s_instr_chip_ms = now;
    } else if (!lv_obj_has_flag(s_instr_chip, LV_OBJ_FLAG_HIDDEN) && (int32_t)(now - s_instr_chip_ms) > 1200) {
        lv_obj_add_flag(s_instr_chip, LV_OBJ_FLAG_HIDDEN);
    }
}

static void build_play(void)
{
    lv_obj_clean(s_scr);
    s_panel = s_pause_why = NULL;
    char title[64];
    snprintf(title, sizeof(title), tr(S_BT_LEVEL), s_level + 1);
    strlcat(title, " \xC2\xB7 ", sizeof(title));      // " · "
    strlcat(title, tr_part(S_BT_LEVEL_NAMES, s_level), sizeof(title));
    status_bar_create(&s_bar, s_scr, theme_mode_caps(4), theme_mode_color(4), title);
    // A tap on the bar, or its pause icon, pauses (touch alone can leave a round); the
    // Wi-Fi icon too (its dialog would cover a running round)
    lv_obj_remove_flag(s_bar.wifi, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(s_bar.bar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_bar.bar, bar_clicked, LV_EVENT_CLICKED, NULL);
    status_bar_add_icon(&s_bar, LV_SYMBOL_PAUSE, COL_TEXT, bar_clicked);
    status_bar_add_icon(&s_bar, LV_SYMBOL_AUDIO, COL_TEXT, instr_clicked);
    s_shown_instr = g_state.instrument;
    s_view = theme_box(s_scr);
    lv_obj_set_pos(s_view, 0, VIEW_Y);
    s_kbd_was_on = g_state.usb_state == USB_STATE_CONNECTED;
    lv_obj_set_size(s_view, 320, VIEW_H);
    lv_obj_add_event_cb(s_view, draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    keystrip_create(&s_keys, s_scr);
    keystrip_set_low(&s_keys, UU_KEYBOARD_LO);         // the keyboard with its shift undone
    bottom_bar_create(&s_bottom, s_scr);
    s_instr_chip = theme_rect(s_scr, 100, STRIP_Y - 26, 120, 22, COL_SURFACE2, 11);
    lv_obj_center(theme_label(s_instr_chip, FONT_12, COL_TEXT, ""));
    lv_obj_add_flag(s_instr_chip, LV_OBJ_FLAG_HIDDEN);
    s_gate_chip = NULL;
    if (s_gate) {
        s_gate_chip = chip_create(s_scr, tr(S_PRESS_LEFTMOST), FONT_14, COL_SKY, COL_BG, 24);
        lv_obj_align(s_gate_chip, LV_ALIGN_TOP_MID, 0, STRIP_Y - 30);
    }
}

static void start_round(int level, bool gate)
{
    gui_modal_end();
    s_level = level;
    s_gate = gate;
    s_state = ST_PLAY;
    memset(s_down, 0, sizeof(s_down));
    memset(s_wrong_key, 0, sizeof(s_wrong_key));
    memset(s_warn_key, 0, sizeof(s_warn_key));
    s_caught_ms = s_wrong_ms = 0;
    s_octave_dir = 0;
    s_start_ms = gui_now_ms();
    bt_start(&s_round, level, esp_random(), library_beetles()->mastery, s_start_ms);
    layout_card();
    s_note_no = s_round.asked;
    build_play();
}

// --------------------------------------------------------------------------- pause

static void resume_round(void)
{
    if (s_state != ST_PAUSE) return;
    uint32_t now = gui_now_ms();
    s_start_ms += now - s_pause_ms;                     // the pause isn't playing time
    if (s_panel) lv_obj_delete(s_panel);
    s_panel = s_pause_why = NULL;
    gui_modal_end();
    s_state = ST_PLAY;
    // The note starts again (a held length is let go: its time means nothing now); a
    // caught one's moment is over
    if (s_caught_ms) s_caught_ms = 1;
    else bt_resume(&s_round, now);
    s_wrong_ms = 0;
    lv_obj_invalidate(s_view);
}

static void pause_clicked(lv_event_t *e)
{
    int what = (int)(intptr_t)lv_event_get_user_data(e);
    if (what == 0) resume_round();
    else if (what == 2) start_round(s_level, s_gate);   // (the shift is known, unless still waiting)
    else if (what == 3) {
        g_gui.settings_return = SCR_BEETLES;            // (this round isn't kept)
        gui_show(SCR_SETTINGS);
    } else leave_round();
}

// why: what to do about it (the keyboard unplugged or shifted), or NULL
static void pause_round(const char *why)
{
    // (the last beetle's moment: the round is over, its result comes in a moment)
    if (s_state != ST_PLAY || bt_done(&s_round)) return;
    s_state = ST_PAUSE;
    s_pause_ms = gui_now_ms();
    lv_obj_t *p = card(30, 30, 260, 190);
    lv_obj_align(theme_label(p, FONT_20, COL_TEXT, tr(S_PAUSED)), LV_ALIGN_TOP_MID, 0, 8);
    s_pause_why = theme_label(p, FONT_12, COL_CORAL, why ? why : "");
    lv_obj_align(s_pause_why, LV_ALIGN_TOP_MID, 0, 36);
    // Resume (wide, focused); under it Restart (this level again) and Levels
    lv_obj_t *res = card_button(p, 10, 58, 236, LV_SYMBOL_PLAY, tr(S_BT_RESUME), true, pause_clicked, 0);
    card_button(p, 10, 100, 115, LV_SYMBOL_REFRESH, tr(S_RESTART), true, pause_clicked, 2);
    i18n_str_t out = g_gui.course_handoff == CO_HANDOFF_BEETLES ? S_CO_BACK_TO_COURSE : S_BT_LEVELS;
    card_button(p, 131, 100, 115, LV_SYMBOL_LIST, tr(out), true, pause_clicked, 1);
    card_button(p, 10, 142, 236, LV_SYMBOL_SETTINGS, tr(S_SETTINGS), true, pause_clicked, 3);
    if (!why) {                                         // (else it says what to do)
        theme_set_text(s_pause_why, tr(S_PLAY_TWICE_RESTART));
        theme_set_text_color(s_pause_why, COL_DIM);
        lv_obj_align(s_pause_why, LV_ALIGN_TOP_MID, 0, 36);
    }
    lv_group_focus_obj(res);
}

// --------------------------------------------------------------------------- level ladder

static void level_clicked(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (i > library_beetles()->unlocked) {
        gui_toast(pass_hint());
        return;
    }
    start_round(i, true);
}

static void back_clicked(lv_event_t *e)
{
    gui_show(SCR_HOME);
}

// Passed: the next level is open (all passed: unlocked is the level count)
static bool level_passed(const library_beetles_t *b, int i)
{
    return i < b->unlocked;
}

static void show_levels(void)
{
    gui_modal_end();
    s_state = ST_LEVELS;
    s_view = s_panel = s_pause_why = s_instr_chip = NULL;
    memset(&s_keys, 0, sizeof(s_keys));
    s_bar.bar = NULL;
    lv_obj_clean(s_scr);
    const library_beetles_t *b = library_beetles();
    int count = bt_level_count(), newest = LV_MIN(b->unlocked, count - 1), passed = 0;
    for (int i = 0; i < count; i++) passed += level_passed(b, i);

    lv_obj_t *hdr = header_create(s_scr, tr(S_MODE_BEETLES), back_clicked, NULL);
    char buf[96];
    snprintf(buf, sizeof(buf), tr(S_BT_N_CAUGHT), passed, count);
    lv_obj_align(theme_label(hdr, FONT_12, COL_DIM, buf), LV_ALIGN_RIGHT_MID, -8, 0);

    // The ladder: a node a level along a path (lilac as far as passed), a beetle on
    // the newest open one
    lv_obj_t *lad = theme_rect(s_scr, 0, HEADER_H, 320, 36, COL_BG, 0);
    const int ny = 22;                                  // the nodes' centre
    theme_rect(lad, 16, ny - 1, (count - 1) * 24, 2, COL_LINE, 0);
    if (passed > 1) theme_rect(lad, 16, ny - 1, (passed - 1) * 24, 2, COL_LILAC, 0);
    for (int i = 0; i < count; i++) {
        int cx = 16 + i * 24;
        bool ok = level_passed(b, i), open = i <= newest;
        lv_obj_t *d = theme_rect(lad, cx - 9, ny - 9, 18, 18, ok ? COL_LILAC : COL_BG, LV_RADIUS_CIRCLE);
        if (!ok) {
            lv_obj_set_style_border_color(d, open ? COL_SUN : COL_LINE, 0);
            lv_obj_set_style_border_width(d, 2, 0);
        }
        char num[12];
        snprintf(num, sizeof(num), "%d", i + 1);
        lv_obj_center(theme_label(d, FONT_10, ok ? COL_BG : open ? COL_TEXT : COL_MUTE, num));
    }
    beetle_icon_create(lad, 16 + newest * 24 - 9, 0, COL_LILAC);

    // The levels, one a row, scrolling: the focused one always in view
    lv_obj_t *focus = NULL;
    lv_obj_t *list = theme_box(s_scr);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(list, 0, HEADER_H + 36);
    lv_obj_set_size(list, 320, 212 - HEADER_H - 36);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_left(list, 8, 0);
    lv_obj_set_style_pad_top(list, 2, 0);
    lv_obj_set_style_pad_bottom(list, 4, 0);
    lv_obj_set_style_pad_row(list, 4, 0);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_style_width(list, 3, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(list, COL_SCROLL, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(list, LV_OPA_COVER, LV_PART_SCROLLBAR);
    for (int i = 0; i < count; i++) {
        bool ok = level_passed(b, i), open = i <= newest;
        lv_obj_t *row = theme_button(list, COL_SURFACE);
        lv_obj_set_size(row, 300, 32);
        lv_obj_add_flag(row, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
        lv_obj_set_style_radius(row, 8, 0);
        lv_obj_set_style_outline_pad(row, 1, LV_STATE_FOCUSED);
        // The number: lilac when passed, a lilac ring when open, a lock when not yet
        lv_obj_t *d = theme_rect(row, 6, 4, 24, 24, ok ? COL_LILAC : open ? COL_SURFACE : COL_SURFACE2,
                                 LV_RADIUS_CIRCLE);
        if (!ok && open) {
            lv_obj_set_style_border_color(d, COL_LILAC, 0);
            lv_obj_set_style_border_width(d, 2, 0);
        }
        char num[12];
        snprintf(num, sizeof(num), "%d", i + 1);
        lv_obj_center(theme_label(d, FONT_12, ok ? COL_BG : open ? COL_LILAC : COL_MUTE, open ? num : PYT_SYMBOL_LOCK));
        const char *name = tr_part(S_BT_LEVEL_NAMES, i);
        lv_obj_t *nm = theme_label(row, view_text_width(name, FONT_14) > 196 ? FONT_12 : FONT_14,
                                   open ? COL_TEXT : COL_MUTE, name);
        lv_obj_set_pos(nm, 38, 0);
        lv_obj_set_width(nm, 196);
        lv_label_set_long_mode(nm, LV_LABEL_LONG_DOT);
        lv_obj_t *sub = theme_label(row, FONT_10, open ? COL_DIM : COL_MUTE, tr_part(S_BT_LEVEL_SUBS, i));
        lv_obj_set_pos(sub, 38, 18);
        lv_obj_set_width(sub, 196);
        lv_label_set_long_mode(sub, LV_LABEL_LONG_DOT);
        if (b->best[i] != 255) {
            char pct[8];
            snprintf(pct, sizeof(pct), "%d%%", b->best[i]);
            lv_obj_align(theme_label(row, FONT_12, COL_TEAL, pct), LV_ALIGN_TOP_RIGHT, -8, 1);
            lv_obj_t *md = medals_create(row, history_medals(b->best[i]));
            lv_obj_align(md, LV_ALIGN_BOTTOM_RIGHT, -8, -5);
        } else if (open) {
            char pl[24];
            snprintf(pl, sizeof(pl), LV_SYMBOL_PLAY " %s", tr(S_BT_PLAY));
            lv_obj_align(chip_create(row, pl, FONT_12, COL_SUN, COL_INK, 20), LV_ALIGN_RIGHT_MID, -6, 0);
        }
        lv_obj_add_event_cb(row, level_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        if (i == newest) focus = row;
    }

    // The rule for the next level
    lv_obj_t *ft = theme_rect(s_scr, 0, 212, 320, 28, COL_BAR, 0);
    snprintf(buf, sizeof(buf), LV_SYMBOL_OK "  %s", pass_hint());
    lv_obj_align(theme_label(ft, FONT_12, COL_DIM, buf), LV_ALIGN_LEFT_MID, 10, 0);
    if (focus) {
        lv_group_focus_obj(focus);
        lv_obj_update_layout(list);
        lv_obj_scroll_to_view(focus, LV_ANIM_OFF);
    }
}

// --------------------------------------------------------------------------- screen

static void create(lv_obj_t *scr)
{
    s_scr = scr;
    // A lesson of the course sent us: straight into its level (open or not: the lesson
    // taught what it needs)
    if (g_gui.course_handoff == CO_HANDOFF_BEETLES) start_round(g_gui.course_level, true);
    else show_levels();
}

static void frame(uint32_t now)
{
    if (s_state == ST_LEVELS) return;
    if (s_bar.bar) status_bar_update(&s_bar);
    instr_chip_frame(now);
    if (s_state == ST_PLAY) {
        bool caught = caught_now(now);
        if (bt_done(&s_round) && !caught) {
            finish_round();
            return;
        }
        if (s_caught_ms && !caught) {
            // The caught beetle's moment is over: the next one appears now, its time
            // counts from here
            s_caught_ms = 0;
            bt_shown(&s_round, now);
        }
        if (s_round.asked != s_note_no) {
            // A new note: the last one's advice goes
            s_note_no = s_round.asked;
            s_octave_dir = 0;
            memset(s_warn_key, 0, sizeof(s_warn_key));
            memset(s_wrong_key, 0, sizeof(s_wrong_key));
        }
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
        uint32_t press = s_round.press_ms;
        if (bt_tick(&s_round, now) == BT_LONG) note_done(BT_LONG, now, now - press);
        // The keyboard taken away mid-round: paused (the "plug in" notice comes over it)
        bool kbd_on = g_state.usb_state == USB_STATE_CONNECTED;
        if (s_kbd_was_on && !kbd_on) pause_round(tr(S_KBD_AWAY));
        s_kbd_was_on = kbd_on;
        update_bars(now);
        // Moving parts (the caught beetle's moment, the shake, the beats): only on a change
        view_refresh(now);
    } else if (s_state == ST_PAUSE) {
        s_kbd_was_on = g_state.usb_state == USB_STATE_CONNECTED;
        if (s_pause_why && s_kbd_was_on && strcmp(lv_label_get_text(s_pause_why), tr(S_KBD_AWAY)) == 0) {
            theme_set_text(s_pause_why, "");                // plugged in again
        }
    }
    if (s_keys.box) update_keys(now);
}

static bool key(uint32_t k)
{
    if (s_gate && s_state == ST_PLAY && (k == LV_KEY_ENTER || k == GUI_KEY_PLAY)) {
        gate_open();                                    // (no key to show: the shift stays)
        return true;
    }
    if (k == GUI_KEY_PLAY && (s_state == ST_PLAY || s_state == ST_PAUSE)) {
        // Twice quickly: this level again (the first press paused it a moment)
        static uint32_t last;
        uint32_t now = gui_now_ms();
        bool twice = last && now - last < 400;
        last = twice ? 0 : now;
        if (twice) {
            start_round(s_level, s_gate);
            return true;
        }
    }
    if (k == GUI_KEY_PLAY) {                            // the keyboard's Play: pause / go on
        if (s_state == ST_PLAY) pause_round(NULL);
        else if (s_state == ST_PAUSE) resume_round();
        else return false;                              // (no round: it confirms, gui.c)
        return true;
    }
    if (s_state == ST_PLAY && (k == LV_KEY_LEFT || k == LV_KEY_RIGHT)) {
        instrument_step(k == LV_KEY_RIGHT ? 1 : -1);    // (as while playing a song)
        return true;
    }
    if (s_state == ST_PLAY && (k == LV_KEY_ESC || k == LV_KEY_ENTER)) {
        pause_round(NULL);                             // (as while playing a song)
        return true;
    }
    if (s_state == ST_PAUSE && (k == LV_KEY_LEFT || k == LV_KEY_UP)) {
        lv_group_focus_prev(lv_group_get_default());   // (left: between the buttons, not "back")
        return true;
    }
    if (k != LV_KEY_ESC) return false;
    if (s_state == ST_LEVELS) gui_show(SCR_HOME);
    else leave_round();                                 // Stop again in the pause, or the result
    return true;
}

static void leave(void)
{
    g_state.key_offset = 0;                             // elsewhere the keyboard is as it is
    s_gate = false;
    s_gate_chip = NULL;
    s_bar.bar = NULL;
    s_scr = s_view = s_panel = s_pause_why = s_instr_chip = NULL;
    memset(&s_keys, 0, sizeof(s_keys));
}

const gui_screen_t scr_beetles = {.create = create, .frame = frame, .midi = midi, .key = key, .leave = leave};
