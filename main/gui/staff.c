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

#include "notation.h"
#include "glyphs.h"
#include "theme.h"
#include "views.h"

#define GAP          6                      // px between staff lines
#define QUARTER_PX   24
#define PLAYHEAD_X   108                    // from the view's left edge: room to see played notes
#define BAND_W       20
#define HEAD_W       9
#define HEAD_H       7
#define PROGRESS_H   3
#define CHIP_H       16

typedef struct {
    view_common_t common;
    bool two_staves;
    int top[2];                             // y of the top line of each staff (view coords)
    uint8_t *acc;                           // accidental to print per note (bar-aware), worked out once
    notation_stem_t *stems;                 // stem direction, length and beams per note
    int content_x;                          // notes are clipped left of this (after clef, key, time)
} staff_ctx_t;

// --------------------------------------------------------------------------- shared

void view_update(lv_obj_t *view)
{
    view_common_t *c = view ? lv_obj_get_user_data(view) : NULL;
    if (!c) return;
    const practice_t *r = c->run;
    if (c->px_per_tick > 0 && r) {
        // While a key is held its bar's verdict changes with time (roll)
        bool held = false;
        for (int p = 0; c->held_varies && p < 128 && !held; p++) held = r->held_note[p] != 0;
        uint32_t sig[8] = {
            (uint32_t)(int32_t)floor(practice_position(r) * c->px_per_tick),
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

// "play E" / "play C E G": the next notes' names
void view_next_names(const practice_t *run, char *out, size_t len)
{
    uint32_t idx[6];
    int n = view_next_notes(run, idx, 6);
    strlcpy(out, n ? "play" : "", len);
    for (int k = 0; k < n; k++) {
        char nm[8], word[12];
        notation_name(run->song->notes[idx[k]].pitch, run->song->key_fifths, nm, sizeof(nm));
        nm[nm[1] == '#' || nm[1] == 'b' ? 2 : 1] = '\0';   // letter (+ accidental), no octave
        snprintf(word, sizeof(word), " %s", nm);
        // The same name in two octaves is said once
        const char *f = strstr(out, word);
        if (f && (f[strlen(word)] == ' ' || f[strlen(word)] == '\0')) continue;
        strlcat(out, word, len);
    }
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
static int note_x(int32_t pos, uint32_t tick)
{
    const double ppt = (double)QUARTER_PX / SONG_PPQ;
    return PLAYHEAD_X + (int)(floor((double)tick * ppt) - floor((double)pos * ppt));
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

static void draw_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    const staff_ctx_t *c = lv_obj_get_user_data(obj);
    if (!c || !c->common.song) return;
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    int ox = a.x1, oy = a.y1, w = lv_area_get_width(&a), h = lv_area_get_height(&a);
    const song_t *s = c->common.song;
    const practice_t *run = c->common.run;
    int32_t pos = practice_position(run);

    view_fill(layer, ox, oy, ox + w - 1, oy + h - 1, COL_PAPER, 0);
    // Progress through the song
    view_fill(layer, ox, oy, ox + w - 1, oy + PROGRESS_H - 1, lv_color_hex(0xE6DFCB), 0);
    if (pos > 0 && s->length) {
        int pw = (int)((int64_t)w * (pos > (int32_t)s->length ? (int32_t)s->length : pos) / s->length);
        if (pw > 0) view_fill(layer, ox, oy, ox + pw - 1, oy + PROGRESS_H - 1, COL_SKY, 0);
    }
    // Play line band behind everything
    view_fill(layer, ox + PLAYHEAD_X - BAND_W / 2 + 4, oy + PROGRESS_H, ox + PLAYHEAD_X + BAND_W / 2 + 4, oy + h - 1,
              COL_PAPER_BAND, 0);

    int nstaves = c->two_staves ? 2 : 1;
    for (int st = 0; st < nstaves; st++) {
        for (int k = 0; k < 5; k++) {
            int y = oy + c->top[st] + k * GAP;
            line(layer, ox + 6, y, ox + w - 1, y, COL_STAFF, 1);
        }
    }
    int sys_y1 = oy + c->top[0], sys_y2 = oy + c->top[nstaves - 1] + 4 * GAP;

    // Bar lines
    uint32_t bar = song_ticks_per_bar(s);
    if (bar == 0) bar = SONG_PPQ * 4;
    int32_t first_bar = pos > 0 ? pos - pos % (int32_t)bar - (int32_t)bar : 0;
    for (int32_t t = first_bar; t <= (int32_t)s->length; t += bar) {
        int x = note_x(pos, (uint32_t)t) - 4;
        if (x < c->content_x) continue;
        if (x > w) break;
        line(layer, ox + x, sys_y1, ox + x, sys_y2, COL_INK, t == (int32_t)s->length ? 3 : 1);
    }

    // Notes in view (sorted by start: stop at the first one beyond the right edge).
    // A beam reaches to the next note, so a note just left of the clef area still draws.
    uint32_t next[16];
    int n_next = c->common.no_hints ? 0 : view_next_notes(run, next, 16);
    for (uint32_t i = 0; i < s->n_notes; i++) {
        int x = note_x(pos, s->notes[i].start);
        if (x > w + 4) break;
        if (x < c->content_x - 2 * QUARTER_PX) continue;
        bool is_next = false;
        for (int k = 0; k < n_next; k++) is_next |= next[k] == i;
        lv_color_t col = note_color(run, i, is_next);
        lv_color_t beam_col = col;
        if (c->stems[i].beam_next != NOTATION_NO_BEAM && run->notes[c->stems[i].beam_next].state == NOTE_PENDING) {
            beam_col = COL_INK;             // a beam to a note still to play stays ink
        }
        draw_note(layer, c, ox, oy, i, x, col, pos, beam_col);
    }

    // Clef area on top, so passing notes slide under it
    view_fill(layer, ox, oy + PROGRESS_H, ox + c->content_x - 4, oy + h - 1, COL_PAPER, 0);
    line(layer, ox + 6, sys_y1, ox + 6, sys_y2, COL_INK, 1);
    for (int st = 0; st < nstaves; st++) {
        for (int k = 0; k < 5; k++) {
            int y = oy + c->top[st] + k * GAP;
            line(layer, ox + 6, y, ox + c->content_x - 4, y, COL_STAFF, 1);
        }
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
        view_text(layer, num, tx, oy + c->top[st] - 3, 14, FONT_16, COL_INK, LV_TEXT_ALIGN_CENTER);
        view_text(layer, den, tx, oy + c->top[st] + 2 * GAP - 3, 14, FONT_16, COL_INK, LV_TEXT_ALIGN_CENTER);
    }

    // Play line, the next notes' names above it, the other hand's legend
    line(layer, ox + PLAYHEAD_X + 4, oy + PROGRESS_H, ox + PLAYHEAD_X + 4, oy + h - 1, COL_SKY, 2);
    char names[40];
    names[0] = '\0';
    if (!c->common.no_hints) view_next_names(run, names, sizeof(names));
    if (names[0] && pos >= 0) view_chip(layer, names, ox + PLAYHEAD_X + 4, oy + 6, CHIP_H, FONT_12, COL_SKY, COL_TEXT);
    if (c->common.legend) view_legend(layer, c->common.legend, ox + w - 8, oy + h - 18, COL_INK);
}

static void delete_cb(lv_event_t *e)
{
    staff_ctx_t *c = lv_obj_get_user_data(lv_event_get_target(e));
    if (c) {
        lv_free(c->acc);
        lv_free(c->stems);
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
    uint32_t bar_len = song_ticks_per_bar(s);
    if (bar_len == 0) bar_len = SONG_PPQ * 4;
    notation_bar_t bars[2];
    uint32_t bar_no[2] = {UINT32_MAX, UINT32_MAX};
    for (uint32_t i = 0; i < s->n_notes; i++) {
        const song_note_t *n = &s->notes[i];
        int st = c->two_staves && n->staff == STAFF_BASS ? 1 : 0;
        uint32_t b = n->start / bar_len;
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
    c->common.px_per_tick = (double)QUARTER_PX / SONG_PPQ;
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
    return o;
}
