// Score view (Follow mode): one or two staves on paper, scrolling past a fixed play
// line.
//
// Notes are spaced by time (a quarter = QUARTER_PX), not engraved like printed
// music: that keeps the distance to the play line honest while it scrolls. Colours
// follow the practice engine: next notes blue, played green, missed red, the other
// hand lilac. A chip above the play line names the next notes.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "misc/lv_area_private.h"    // lv_area_intersect (clip for the band)

#include "notation.h"
#include "glyphs.h"
#include "theme.h"
#include "views.h"
#include "uiutil.h"

#define GAP          6                      // px between staff lines
#define QUARTER_PX   24
#define PLAYHEAD_X   108                    // from the view's left edge: room to see played notes
#define BAND_W       20
#define HEAD_W       9
#define HEAD_H       7
#define PROGRESS_H   3
#define CHIP_H       16
#define SCORE_MARGIN 16                     // cache: room left of the first note (accidentals)
#define SCORE_MAX_W  10000                  // cache: longer songs (> 3 MB) are drawn directly
#define SCORE_MAX_NOTES 3000                // cache: denser ones too (slow to build)
#define SLICE_W      320                    // cache: built in slices this wide

typedef struct {
    view_common_t common;
    bool two_staves;
    int top[2];                             // y of the top line of each staff (view coords)
    uint8_t *acc;                           // accidental to print per note (bar-aware), worked out once
    notation_stem_t *stems;                 // stem direction, length and beams per note
    int content_x;                          // notes are clipped left of this (after clef, key, time)
    lv_draw_buf_t *score, *head;            // cache: the song in plain ink, the clef area (PSRAM)
    uint32_t reach_ticks;                   // longest a note (or its beam) reaches to the right
} staff_ctx_t;

// --------------------------------------------------------------------------- shared

int64_t view_px(int64_t tick, int px_per_beat)
{
    return uu_tick_px(tick, px_per_beat);
}

uint32_t view_first_note(const song_t *s, int64_t tick)
{
    return uu_first_note(s, tick);
}

uint32_t view_longest_note(const song_t *s)
{
    return uu_longest_note(s);
}

void view_update(lv_obj_t *view)
{
    view_common_t *c = view ? lv_obj_get_user_data(view) : NULL;
    if (!c) return;
    const practice_t *r = c->run;
    if (c->px_per_beat > 0 && r) {
        // While a key is held its bar's verdict changes with time (roll)
        bool held = false;
        for (int p = 0; c->held_varies && p < 128 && !held; p++) held = r->held_note[p] != 0;
        uint32_t sig[8] = {
            (uint32_t)(int32_t)view_px(practice_position(r), c->px_per_beat),
            r->stats.hit, r->stats.missed + (r->stats.wrong << 16), r->stats.keys, r->stats.dur_checked,
            r->first_pending, (uint32_t)c->no_hints | (uint32_t)(uintptr_t)c->legend << 1,
            held ? r->now_ms / 50 + 1 : 0,
        };
        if (memcmp(sig, c->sig, sizeof(sig)) == 0) return;
        memcpy(c->sig, sig, sizeof(sig));
    }
    lv_obj_invalidate(view);
}

void view_set_legend(lv_obj_t *view, const char *legend)
{
    view_common_t *c = view ? lv_obj_get_user_data(view) : NULL;
    if (c) c->legend = legend;
    if (view) lv_obj_invalidate(view);
}

void view_set_hints(lv_obj_t *view, bool on)
{
    view_common_t *c = view ? lv_obj_get_user_data(view) : NULL;
    if (c) c->no_hints = !on;
    if (view) lv_obj_invalidate(view);
}

int view_next_notes(const practice_t *run, uint32_t *idx, int max)
{
    const song_t *s = run->song;
    if (!s) return 0;
    // The earliest start among notes still to play, and every note there
    uint32_t i = run->first_pending;
    while (i < s->n_notes && run->notes[i].state != NOTE_PENDING) i++;
    if (i >= s->n_notes) return 0;
    uint32_t start = s->notes[i].start;
    int n = 0;
    for (; i < s->n_notes && s->notes[i].start == start && n < max; i++) {
        if (run->notes[i].state == NOTE_PENDING) idx[n++] = i;
    }
    return n;
}

int view_after_notes(const practice_t *run, uint32_t *idx, int max)
{
    const song_t *s = run->song;
    if (!s) return 0;
    // The pending notes at the first start after the next notes' start
    uint32_t i = run->first_pending;
    while (i < s->n_notes && run->notes[i].state != NOTE_PENDING) i++;
    if (i >= s->n_notes) return 0;
    uint32_t next = s->notes[i].start;
    while (i < s->n_notes && (s->notes[i].start == next || run->notes[i].state != NOTE_PENDING)) i++;
    if (i >= s->n_notes) return 0;
    uint32_t start = s->notes[i].start;
    int n = 0;
    for (; i < s->n_notes && s->notes[i].start == start && n < max; i++) {
        if (run->notes[i].state == NOTE_PENDING) idx[n++] = i;
    }
    return n;
}

void view_fill(lv_layer_t *layer, int x1, int y1, int x2, int y2, lv_color_t c, int radius)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = c;
    d.bg_opa = LV_OPA_COVER;
    d.radius = radius;
    lv_area_t a = {x1, y1, x2, y2};
    lv_draw_rect(layer, &d, &a);
}

void view_frame(lv_layer_t *layer, int x1, int y1, int x2, int y2, lv_color_t c, int width, int radius)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_opa = LV_OPA_TRANSP;
    d.border_color = c;
    d.border_width = width;
    d.border_opa = LV_OPA_COVER;
    d.radius = radius;
    lv_area_t a = {x1, y1, x2, y2};
    lv_draw_rect(layer, &d, &a);
}

void view_text(lv_layer_t *layer, const char *t, int x, int y, int w, const lv_font_t *font, lv_color_t c,
               lv_text_align_t align)
{
    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.text = t;
    d.text_local = 1;   // t may live on the caller's stack
    d.font = font;
    d.color = c;
    d.align = align;
    d.flag = LV_TEXT_FLAG_EXPAND;   // one line: a name a bit wider than its box must not wrap
    lv_area_t a = {x, y, x + w - 1, y + font->line_height};
    lv_draw_label(layer, &d, &a);
}

int view_text_width(const char *t, const lv_font_t *font)
{
    lv_point_t size;
    lv_text_get_size(&size, t, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return size.x;
}

// Pill with centred text (e.g. "play E")
void view_chip(lv_layer_t *layer, const char *t, int cx, int y, int h, const lv_font_t *font, lv_color_t bg,
               lv_color_t fg)
{
    int w = view_text_width(t, font) + h;
    view_fill(layer, cx - w / 2, y, cx - w / 2 + w - 1, y + h - 1, bg, h / 2);
    view_text(layer, t, cx - w / 2, y + (h - font->line_height) / 2, w, font, fg, LV_TEXT_ALIGN_CENTER);
}

// "● left hand: auto" at the bottom right
void view_legend(lv_layer_t *layer, const char *t, int right, int y, lv_color_t text_color)
{
    int w = view_text_width(t, FONT_12);
    view_text(layer, t, right - w, y, w + 2, FONT_12, text_color, LV_TEXT_ALIGN_LEFT);
    view_fill(layer, right - w - 14, y + 3, right - w - 6, y + 11, COL_LILAC, LV_RADIUS_CIRCLE);
}

// The names of the next notes of one hand (all: hand 0), " A C" (each name once)
static void hand_names(const practice_t *run, const uint32_t *idx, int n, int hand, char *out, size_t len)
{
    out[0] = '\0';
    for (int k = 0; k < n; k++) {
        const song_note_t *nt = &run->song->notes[idx[k]];
        if (hand && (nt->staff == STAFF_BASS ? 2 : 1) != hand) continue;
        char nm[24], word[28];
        theme_note_name(nt->pitch, run->song->key_fifths, false, false, nm, sizeof(nm));
        snprintf(word, sizeof(word), " %s", nm);
        // The same name in two octaves is said once
        const char *f = strstr(out, word);
        if (f && (f[strlen(word)] == ' ' || f[strlen(word)] == '\0')) continue;
        if (strlen(out) + strlen(word) >= len) break;   // whole names only (UTF-8 must not be cut)
        strlcat(out, word, len);
    }
}

// "play E" / "play C E G": the next notes' names; both hands at once: "left A, right C"
// (the keys show the hands too: amber left, sky blue right)
void view_next_names(const practice_t *run, char *out, size_t len)
{
    uint32_t idx[6];
    int n = view_next_notes(run, idx, 6);
    out[0] = '\0';
    if (!n) return;
    char left[48], right[48];
    hand_names(run, idx, n, 2, left, sizeof(left));
    hand_names(run, idx, n, 1, right, sizeof(right));
    if (left[0] && right[0]) {
        snprintf(out, len, tr(S_PLAY_HANDS), left + 1, right + 1);
        return;
    }
    char all[64];
    hand_names(run, idx, n, 0, all, sizeof(all));
    snprintf(out, len, "%s%s", tr(S_PLAY), all);
}

// --------------------------------------------------------------------------- drawing helpers

static void line(lv_layer_t *layer, int x1, int y1, int x2, int y2, lv_color_t c, int width)
{
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.color = c;
    d.width = width;
    d.p1.x = x1;
    d.p1.y = y1;
    d.p2.x = x2;
    d.p2.y = y2;
    lv_draw_line(layer, &d);
}

static void glyph(lv_layer_t *layer, const lv_image_dsc_t *g, int x, int y, lv_color_t c)
{
    lv_draw_image_dsc_t d;
    lv_draw_image_dsc_init(&d);
    d.src = g;
    d.recolor = c;
    d.recolor_opa = LV_OPA_COVER;
    lv_area_t a = {x, y, x + g->header.w - 1, y + g->header.h - 1};
    lv_draw_image(layer, &d, &a);
}

// y of a staff position (half-spaces above the bottom line)
static int step_y(const staff_ctx_t *c, int staff, int step)
{
    return c->top[staff] + 4 * GAP - step * GAP / 2;
}

static lv_color_t note_color(const practice_t *run, uint32_t i, bool next)
{
    switch (run->notes[i].state) {
    case NOTE_HELD:
    case NOTE_DONE: return COL_INK_DONE;
    case NOTE_MISSED: return COL_INK_MISS;
    case NOTE_SKIPPED: return COL_INK_OTHER;
    default: return next ? COL_INK_NEXT : COL_INK;
    }
}

// From whole pixels of both (as view_update's signature counts the scroll), so the
// picture moves exactly when the signature changes
static int64_t tick_px(int64_t t)
{
    return view_px(t, QUARTER_PX);
}

static int note_x(int32_t pos, uint32_t tick)
{
    return PLAYHEAD_X + (int)(tick_px(tick) - tick_px(pos));
}

static void draw_note(lv_layer_t *layer, const staff_ctx_t *c, int ox, int oy, uint32_t i, int x, lv_color_t col,
                      int32_t pos, lv_color_t beam_col)
{
    const song_note_t *n = &c->common.song->notes[i];
    const notation_stem_t *sm = &c->stems[i];
    int staff = sm->staff;
    notation_pos_t p = notation_place(n->pitch, staff ? STAFF_BASS : STAFF_TREBLE, c->common.song->key_fifths,
                                      n->accidental);
    p.acc = c->acc ? c->acc[i] : p.acc;
    notation_len_t len = notation_length(n->dur);
    int y = oy + step_y(c, staff, p.step);

    // Ledger lines
    for (int k = 1; k <= p.ledger_below; k++) {
        int ly = oy + step_y(c, staff, -2 * k);
        line(layer, ox + x - 3, ly, ox + x + HEAD_W + 2, ly, COL_INK, 1);
    }
    for (int k = 1; k <= p.ledger_above; k++) {
        int ly = oy + step_y(c, staff, 8 + 2 * k);
        line(layer, ox + x - 3, ly, ox + x + HEAD_W + 2, ly, COL_INK, 1);
    }

    // Head: filled for quarter and shorter, hollow for half and whole
    int hx = ox + x, hy = y - HEAD_H / 2;
    if (len.value >= VALUE_QUARTER) {
        view_fill(layer, hx, hy, hx + HEAD_W - 1, hy + HEAD_H - 1, col, LV_RADIUS_CIRCLE);
    } else {
        view_frame(layer, hx, hy, hx + HEAD_W - 1, hy + HEAD_H - 1, col, 2, LV_RADIUS_CIRCLE);
    }
    if (len.dotted) view_fill(layer, hx + HEAD_W + 2, y - 3, hx + HEAD_W + 4, y - 1, col, 1);

    // Accidental to the left of the head
    const lv_image_dsc_t *acc = p.acc == ACC_SHARP ? &glyph_sharp : p.acc == ACC_FLAT ? &glyph_flat :
                                p.acc == ACC_NATURAL ? &glyph_natural : p.acc == ACC_DOUBLE_SHARP ? &glyph_double_sharp :
                                p.acc == ACC_DOUBLE_FLAT ? &glyph_double_flat : NULL;
    if (acc) {
        bool flat_shape = p.acc == ACC_FLAT || p.acc == ACC_DOUBLE_FLAT;
        int ay = flat_shape ? y - acc->header.h + 4 : y - acc->header.h / 2;
        glyph(layer, acc, hx - acc->header.w, ay, col);
    }

    // Stem, then a beam to the next note of the group or flags
    if (len.value == VALUE_WHOLE) return;
    int sx = sm->up ? hx + HEAD_W - 1 : hx;
    int sy2 = oy + step_y(c, staff, sm->end_step);
    line(layer, sx, y, sx, sy2, col, 1);
    if (sm->beamed) {
        if (sm->beam_next != NOTATION_NO_BEAM) {
            int nx = ox + note_x(pos, c->common.song->notes[sm->beam_next].start);
            int nsx = sm->up ? nx + HEAD_W - 1 : nx;
            int by = sm->up ? sy2 : sy2 - 2;
            view_fill(layer, sx, by, nsx, by + 2, beam_col, 0);
            // Sixteenths: a second beam
            if (len.value == VALUE_SIXTEENTH &&
                notation_length(c->common.song->notes[sm->beam_next].dur).value == VALUE_SIXTEENTH) {
                int by2 = sm->up ? by + 5 : by - 5;
                view_fill(layer, sx, by2, nsx, by2 + 2, beam_col, 0);
            }
        }
        return;
    }
    int flags = len.value == VALUE_EIGHTH ? 1 : len.value == VALUE_SIXTEENTH ? 2 : 0;
    for (int f = 0; f < flags; f++) {
        int fy = sm->up ? sy2 + f * 5 : sy2 - f * 5;
        line(layer, sx, fy, sx + 6, fy + (sm->up ? 7 : -7), col, 2);
    }
}

// --------------------------------------------------------------------------- picture parts

static void staff_lines(lv_layer_t *layer, const staff_ctx_t *c, int x1, int x2, int oy)
{
    for (int st = 0; st < (c->two_staves ? 2 : 1); st++) {
        for (int k = 0; k < 5; k++) {
            int y = oy + c->top[st] + k * GAP;
            line(layer, x1, y, x2, y, COL_STAFF, 1);
        }
    }
}

// Bar lines whose x (view coords, for position pos) lies in [x_lo, x_hi]
static void bar_lines(lv_layer_t *layer, const staff_ctx_t *c, int ox, int oy, int32_t pos, int x_lo, int x_hi)
{
    const song_t *s = c->common.song;
    int nstaves = c->two_staves ? 2 : 1;
    int sys_y1 = oy + c->top[0], sys_y2 = oy + c->top[nstaves - 1] + 4 * GAP;
    // From the first bar line (after a pickup, if any), then the double line at the end
    for (uint32_t k = s->bar_offset ? 1 : 0;; k++) {
        uint32_t t = song_bar_start(s, k);
        if (t >= s->length) break;
        int x = note_x(pos, t) - 4;
        if (x > x_hi) break;
        if (x >= x_lo) line(layer, ox + x, sys_y1, ox + x, sys_y2, COL_INK, 1);
    }
    int xe = note_x(pos, s->length) - 4;
    if (xe >= x_lo && xe <= x_hi) line(layer, ox + xe, sys_y1, ox + xe, sys_y2, COL_INK, 3);
}

typedef enum {
    NOTES_ALL,           // every note in [x_lo, x_hi], in its colour
    NOTES_COLOURED,      // only notes whose look differs from plain ink (the cache has those)
} notes_filter_t;

static void notes(lv_layer_t *layer, const staff_ctx_t *c, int ox, int oy, int32_t pos, int x_lo, int x_hi,
                  notes_filter_t filter)
{
    const song_t *s = c->common.song;
    const practice_t *run = c->common.run;
    uint32_t next[16];
    int n_next = c->common.no_hints || !run ? 0 : view_next_notes(run, next, 16);
    // The first note that can reach into the range (binary search: notes are sorted)
    int64_t t_lo = (int64_t)pos + ((int64_t)(x_lo - PLAYHEAD_X) - 16) * SONG_PPQ / QUARTER_PX - c->reach_ticks;
    uint32_t lo = 0, hi = s->n_notes;
    while (lo < hi && t_lo > 0) {
        uint32_t mid = lo + (hi - lo) / 2;
        if ((int64_t)s->notes[mid].start < t_lo) lo = mid + 1;
        else hi = mid;
    }
    for (uint32_t i = lo; i < s->n_notes; i++) {
        int x = note_x(pos, s->notes[i].start);
        if (x > x_hi) break;
        // A beam reaches to the next note: a note left of the range may still cross it
        int reach = x + HEAD_W + 8;
        if (c->stems[i].beam_next != NOTATION_NO_BEAM) reach = note_x(pos, s->notes[c->stems[i].beam_next].start) + HEAD_W;
        if (reach < x_lo) continue;
        lv_color_t col = COL_INK, beam_col = COL_INK;
        if (run) {
            bool is_next = false;
            for (int k = 0; k < n_next; k++) is_next |= next[k] == i;
            col = note_color(run, i, is_next);
            beam_col = col;
            if (c->stems[i].beam_next != NOTATION_NO_BEAM && run->notes[c->stems[i].beam_next].state == NOTE_PENDING) {
                beam_col = COL_INK;             // a beam to a note still to play stays ink
            }
        }
        if (filter == NOTES_COLOURED && lv_color_eq(col, COL_INK) && lv_color_eq(beam_col, COL_INK)) continue;
        draw_note(layer, c, ox, oy, i, x, col, pos, beam_col);
    }
}

// Clef, key and time signature at the left; passing notes slide under it
static void header(lv_layer_t *layer, const staff_ctx_t *c, int ox, int oy, int h)
{
    const song_t *s = c->common.song;
    int nstaves = c->two_staves ? 2 : 1;
    int sys_y1 = oy + c->top[0], sys_y2 = oy + c->top[nstaves - 1] + 4 * GAP;
    view_fill(layer, ox, oy + PROGRESS_H, ox + c->content_x - 4, oy + h - 1, COL_PAPER, 0);
    line(layer, ox + 6, sys_y1, ox + 6, sys_y2, COL_INK, 1);
    staff_lines(layer, c, ox + 6, ox + c->content_x - 4, oy);
    for (int st = 0; st < nstaves; st++) {
        bool bass = c->two_staves && st == 1;
        if (bass) glyph(layer, &glyph_bass, ox + 9, oy + c->top[st] - 1, COL_INK);
        else glyph(layer, &glyph_treble, ox + 8, oy + c->top[st] - 10, COL_INK);
        // Key signature
        int8_t steps[7];
        int nk = notation_key_signature(s->key_fifths, bass ? STAFF_BASS : STAFF_TREBLE, steps);
        const lv_image_dsc_t *kg = s->key_fifths > 0 ? &glyph_sharp : &glyph_flat;
        int shown = nk < 3 ? nk : 3;              // room for 3; more keys are rare for beginners
        const int key_x = 29, key_step = 6;
        for (int k = 0; k < shown; k++) {
            int y = oy + step_y(c, st, steps[k]);
            glyph(layer, kg, ox + key_x + k * key_step, s->key_fifths > 0 ? y - kg->header.h / 2 : y - kg->header.h + 4,
                  COL_INK);
        }
        // Time signature
        char num[4], den[4];
        lv_snprintf(num, sizeof(num), "%d", s->ts_num);
        lv_snprintf(den, sizeof(den), "%d", s->ts_den);
        int tx = ox + (shown ? key_x + (shown - 1) * key_step + kg->header.w + 1 : key_x);
        // (the font's line is 21 px with the baseline 4 up: digits sit on the lines)
        view_text(layer, num, tx, oy + c->top[st] - 5, 14, FONT_16, COL_INK, LV_TEXT_ALIGN_CENTER);
        view_text(layer, den, tx, oy + c->top[st] + 2 * GAP - 5, 14, FONT_16, COL_INK, LV_TEXT_ALIGN_CENTER);
    }
}

static void progress(lv_layer_t *layer, const staff_ctx_t *c, int ox, int oy, int w, int32_t pos)
{
    const song_t *s = c->common.song;
    view_fill(layer, ox, oy, ox + w - 1, oy + PROGRESS_H - 1, lv_color_hex(0xE6DFCB), 0);
    if (pos > 0 && s->length) {
        int pw = (int)((int64_t)w * (pos > (int32_t)s->length ? (int32_t)s->length : pos) / s->length);
        if (pw > 0) view_fill(layer, ox, oy, ox + pw - 1, oy + PROGRESS_H - 1, COL_SKY, 0);
    }
}

// Play line, the next notes' names above it, the other hand's legend
static void overlay(lv_layer_t *layer, const staff_ctx_t *c, int ox, int oy, int w, int h, int32_t pos)
{
    line(layer, ox + PLAYHEAD_X + 4, oy + PROGRESS_H, ox + PLAYHEAD_X + 4, oy + h - 1, COL_SKY, 2);
    char names[96];
    names[0] = '\0';
    if (!c->common.no_hints) view_next_names(c->common.run, names, sizeof(names));
    if (names[0] && pos >= 0) view_chip(layer, names, ox + PLAYHEAD_X + 4, oy + 6, CHIP_H, FONT_12, COL_SKY, COL_TEXT);
    if (c->common.legend) view_legend(layer, c->common.legend, ox + w - 8, oy + h - 18, COL_INK);
}

// --------------------------------------------------------------------------- drawing

// Without the cache (no PSRAM for it): everything, every frame
static void draw_direct(lv_layer_t *layer, const staff_ctx_t *c, int ox, int oy, int w, int h, int32_t pos)
{
    view_fill(layer, ox, oy, ox + w - 1, oy + h - 1, COL_PAPER, 0);
    progress(layer, c, ox, oy, w, pos);
    // Play line band behind everything
    view_fill(layer, ox + PLAYHEAD_X - BAND_W / 2 + 4, oy + PROGRESS_H, ox + PLAYHEAD_X + BAND_W / 2 + 4, oy + h - 1,
              COL_PAPER_BAND, 0);
    staff_lines(layer, c, ox + 6, ox + w - 1, oy);
    bar_lines(layer, c, ox, oy, pos, c->content_x, w);
    notes(layer, c, ox, oy, pos, c->content_x - 2 * QUARTER_PX, w + 4, NOTES_ALL);
    header(layer, c, ox, oy, h);
    overlay(layer, c, ox, oy, w, h, pos);
}

static void blit(lv_layer_t *layer, const lv_draw_buf_t *buf, int x, int y)
{
    lv_draw_image_dsc_t d;
    lv_draw_image_dsc_init(&d);
    d.src = buf;
    lv_area_t a = {x, y, x + (int)buf->header.w - 1, y + (int)buf->header.h - 1};
    lv_draw_image(layer, &d, &a);
}

// With the cache: the whole song drawn once in plain ink (c->score, PSRAM) is copied
// in at the scroll position; only what differs is drawn on top: the band behind the
// play line (with what passes through it), coloured notes, the header, the overlay
static void draw_cached(lv_layer_t *layer, const staff_ctx_t *c, int ox, int oy, int w, int h, int32_t pos)
{
    int shift = (int)tick_px(pos);
    int img_x = ox + PLAYHEAD_X - SCORE_MARGIN - shift;
    // Paper where the image doesn't reach (before the first note while counting in)
    if (img_x > ox) {
        view_fill(layer, ox, oy, img_x - 1, oy + h - 1, COL_PAPER, 0);
        staff_lines(layer, c, ox + 6, img_x - 1, oy);
    }
    blit(layer, c->score, img_x, oy);

    // The band: drawn again inside its own clip, with the staff, bars and notes in it
    int bx1 = PLAYHEAD_X - BAND_W / 2 + 4, bx2 = PLAYHEAD_X + BAND_W / 2 + 4;
    lv_area_t saved = layer->_clip_area, band = {ox + bx1, oy + PROGRESS_H, ox + bx2, oy + h - 1};
    if (lv_area_intersect(&layer->_clip_area, &saved, &band)) {
        view_fill(layer, band.x1, band.y1, band.x2, band.y2, COL_PAPER_BAND, 0);
        staff_lines(layer, c, band.x1, band.x2, oy);
        bar_lines(layer, c, ox, oy, pos, bx1 - 2, bx2 + 2);
        notes(layer, c, ox, oy, pos, bx1 - 16, bx2 + 12, NOTES_ALL);   // + accidentals left of a head
    }
    layer->_clip_area = saved;

    notes(layer, c, ox, oy, pos, c->content_x - 2 * QUARTER_PX, w + 4, NOTES_COLOURED);
    blit(layer, c->head, ox, oy);
    progress(layer, c, ox, oy, w, pos);       // after the header image, which covers its left end
    overlay(layer, c, ox, oy, w, h, pos);
}

static void draw_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    const staff_ctx_t *c = lv_obj_get_user_data(obj);
    if (!c || !c->common.song) return;
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    int ox = a.x1, oy = a.y1, w = lv_area_get_width(&a), h = lv_area_get_height(&a);
    int32_t pos = practice_position(c->common.run);
    if (c->score && c->head) draw_cached(layer, c, ox, oy, w, h, pos);
    else draw_direct(layer, c, ox, oy, w, h, pos);
}

// --------------------------------------------------------------------------- cache

static void free_buf(lv_draw_buf_t *b)
{
    if (!b) return;
    // If an image cache is ever turned on, it must not keep this (soon reused) address
    lv_image_cache_drop(b);
    lv_image_header_cache_drop(b);
    heap_caps_free(b->data);
    lv_free(b);
}

static lv_draw_buf_t *psram_buf(int w, int h)
{
    uint32_t stride = lv_draw_buf_width_to_stride((uint32_t)w, LV_COLOR_FORMAT_RGB565);
    size_t size = (size_t)stride * (size_t)h;
    void *data = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    lv_draw_buf_t *b = data ? lv_malloc(sizeof(lv_draw_buf_t)) : NULL;
    if (!b || lv_draw_buf_init(b, (uint32_t)w, (uint32_t)h, LV_COLOR_FORMAT_RGB565, stride, data, (uint32_t)size) !=
                  LV_RESULT_OK) {
        heap_caps_free(data);
        lv_free(b);
        return NULL;
    }
    return b;
}

// Draws into an off-screen buffer through a hidden canvas, in vertical slices of
// SLICE_W px: without an OS, LVGL keeps every draw task of a layer until it is
// finished, so one pass over a long song would pile up thousands of them
static void render_into(lv_obj_t *parent, lv_draw_buf_t *buf,
                        void (*fn)(lv_layer_t *, const staff_ctx_t *, int, int, int), const staff_ctx_t *c, int h)
{
    lv_obj_t *cv = lv_canvas_create(parent);
    lv_obj_add_flag(cv, LV_OBJ_FLAG_HIDDEN);
    lv_canvas_set_draw_buf(cv, buf);
    int w = (int)buf->header.w;
    for (int x0 = 0; x0 < w; x0 += SLICE_W) {
        int x1 = x0 + SLICE_W - 1 < w - 1 ? x0 + SLICE_W - 1 : w - 1;
        lv_layer_t layer;
        lv_canvas_init_layer(cv, &layer);
        layer._clip_area = (lv_area_t){x0, 0, x1, h - 1};
        fn(&layer, c, h, x0, x1);
        lv_canvas_finish_layer(cv, &layer);
    }
    lv_obj_delete(cv);
}

// The song in plain ink at position 0, shifted so the first note sits SCORE_MARGIN
// in; the slice x0..x1 (buffer coords)
static void render_score(lv_layer_t *layer, const staff_ctx_t *c, int h, int x0, int x1)
{
    int ox = SCORE_MARGIN - PLAYHEAD_X;
    view_fill(layer, x0, 0, x1, h - 1, COL_PAPER, 0);
    staff_lines(layer, c, x0, x1, 0);
    bar_lines(layer, c, ox, 0, 0, x0 - ox - 4, x1 - ox + 4);
    const staff_ctx_t plain = {.common = {.song = c->common.song}, .two_staves = c->two_staves,
                               .top = {c->top[0], c->top[1]}, .acc = c->acc, .stems = c->stems,
                               .reach_ticks = c->reach_ticks};
    // Notes reaching into the slice: accidentals left of a head, flags right of it
    notes(layer, &plain, ox, 0, 0, x0 - ox - 12, x1 - ox + 16, NOTES_ALL);
}

static void render_head(lv_layer_t *layer, const staff_ctx_t *c, int h, int x0, int x1)
{
    view_fill(layer, x0, 0, x1, h - 1, COL_PAPER, 0);
    header(layer, c, 0, 0, h);
}

static void build_cache(staff_ctx_t *c, lv_obj_t *parent, int w, int h)
{
    const song_t *s = c->common.song;
    // Wide enough for the last note at the play line with the staff running on to the edge
    int score_w = SCORE_MARGIN + (int)floor((double)s->length * QUARTER_PX / SONG_PPQ) + w;
    if (score_w > SCORE_MAX_W || s->n_notes > SCORE_MAX_NOTES) return;
    c->score = psram_buf(score_w, h);
    c->head = psram_buf(c->content_x - 3, h);
    if (!c->score || !c->head) {
        free_buf(c->score);
        free_buf(c->head);
        c->score = c->head = NULL;
        return;
    }
    render_into(parent, c->score, render_score, c, h);
    render_into(parent, c->head, render_head, c, h);
}

static void delete_cb(lv_event_t *e)
{
    staff_ctx_t *c = lv_obj_get_user_data(lv_event_get_target(e));
    if (c) {
        lv_free(c->acc);
        lv_free(c->stems);
        free_buf(c->score);
        free_buf(c->head);
    }
    lv_free(c);
}

// Accidentals as printed music shows them: once per bar and staff position, cancelled
// with a natural when needed. Notes are sorted by time, so one pass per staff works.
static void work_out_accidentals(staff_ctx_t *c)
{
    const song_t *s = c->common.song;
    c->acc = lv_malloc(s->n_notes ? s->n_notes : 1);
    if (!c->acc) return;
    notation_bar_t bars[2];
    uint32_t bar_no[2] = {UINT32_MAX, UINT32_MAX};
    for (uint32_t i = 0; i < s->n_notes; i++) {
        const song_note_t *n = &s->notes[i];
        int st = c->two_staves && n->staff == STAFF_BASS ? 1 : 0;
        uint32_t b = song_bar_index(s, n->start);
        if (b != bar_no[st]) {
            notation_bar_reset(&bars[st]);
            bar_no[st] = b;
        }
        c->acc[i] = notation_place_bar(n->pitch, st ? STAFF_BASS : STAFF_TREBLE, s->key_fifths, n->accidental,
                                       &bars[st]).acc;
    }
}

lv_obj_t *staff_view_create(lv_obj_t *parent, int x, int y, int w, int h, const song_t *song, const practice_t *run)
{
    if (!song) return NULL;
    staff_ctx_t *c = lv_malloc(sizeof(staff_ctx_t));
    if (!c) return NULL;
    memset(c, 0, sizeof(*c));
    c->common.song = song;
    c->common.run = run;
    c->common.px_per_beat = QUARTER_PX;
    for (uint32_t i = 0; i < song->n_notes; i++) {
        if (song->notes[i].staff == STAFF_BASS) c->two_staves = true;
    }
    if (c->two_staves) {
        // Treble staff with room for the chip and ledger lines above; the bass staff
        // below with the space for middle C between them
        c->top[0] = 32;
        c->top[1] = 92;
    } else {
        c->top[0] = h / 2 - 2 * GAP + 4;
    }
    c->stems = lv_malloc(sizeof(notation_stem_t) * (song->n_notes ? song->n_notes : 1));
    if (!c->stems) {
        lv_free(c);
        return NULL;
    }
    notation_stems(song, c->two_staves, c->stems);
    // How far right of its start a note draws (its beam to the next note of the group)
    c->reach_ticks = 2 * SONG_PPQ;
    for (uint32_t i = 0; i < song->n_notes; i++) {
        uint32_t b = c->stems[i].beam_next;
        if (b != NOTATION_NO_BEAM && song->notes[b].start - song->notes[i].start > c->reach_ticks) {
            c->reach_ticks = song->notes[b].start - song->notes[i].start;
        }
    }
    work_out_accidentals(c);
    // Clef, key signature (up to 3 shown) and time signature come first
    int nk = song->key_fifths < 0 ? -song->key_fifths : song->key_fifths;
    int shown = nk < 3 ? nk : 3;
    const lv_image_dsc_t *kg = song->key_fifths < 0 ? &glyph_flat : &glyph_sharp;
    c->content_x = 29 + (shown ? (shown - 1) * 6 + kg->header.w + 1 : 0) + 14 + 8;
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_user_data(o, c);
    lv_obj_add_event_cb(o, draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_event_cb(o, delete_cb, LV_EVENT_DELETE, NULL);
    build_cache(c, parent, w, h);
    return o;
}
