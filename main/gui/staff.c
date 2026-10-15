// Score view (Follow mode): one or two staves scrolling past a fixed play line.
//
// Notes are spaced by time (a quarter = QUARTER_PX), not engraved like printed
// music: that keeps the distance to the play line honest while it scrolls. Colours
// follow the practice engine: next notes blue, held amber, played green, missed red,
// the other hand grey.

#include <string.h>

#include "notation.h"
#include "glyphs.h"
#include "theme.h"
#include "views.h"

#define GAP          8                      // px between staff lines
#define QUARTER_PX   36
#define PLAYHEAD_X   128                    // from the view's left edge: room to see played notes
#define HEAD_W       10
#define HEAD_H       8
#define STEM_LEN     26

typedef struct {
    const song_t *song;
    const practice_t *run;
    bool two_staves;
    int top[2];                             // y of the top line of each staff (view coords)
    uint8_t *acc;                           // accidental to print per note (bar-aware), worked out once
    int content_x;                          // notes are clipped left of this (after clef, key, time)
} staff_ctx_t;

// --------------------------------------------------------------------------- shared

void view_update(lv_obj_t *view)
{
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

// --------------------------------------------------------------------------- drawing helpers

static void fill(lv_layer_t *layer, int x1, int y1, int x2, int y2, lv_color_t c, lv_opa_t opa, int radius)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = c;
    d.bg_opa = opa;
    d.radius = radius;
    lv_area_t a = {x1, y1, x2, y2};
    lv_draw_rect(layer, &d, &a);
}

static void ring(lv_layer_t *layer, int x1, int y1, int x2, int y2, lv_color_t c, int width)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_opa = LV_OPA_TRANSP;
    d.border_color = c;
    d.border_width = width;
    d.border_opa = LV_OPA_COVER;
    d.radius = LV_RADIUS_CIRCLE;
    lv_area_t a = {x1, y1, x2, y2};
    lv_draw_rect(layer, &d, &a);
}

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

static void text(lv_layer_t *layer, const char *t, int x, int y, const lv_font_t *font, lv_color_t c)
{
    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.text = t;
    d.text_local = 1;   // t lives on the caller's stack
    d.font = font;
    d.color = c;
    lv_area_t a = {x, y, x + 40, y + font->line_height};
    lv_draw_label(layer, &d, &a);
}

// y of a staff position (half-spaces above the bottom line)
static int step_y(const staff_ctx_t *c, int staff, int step)
{
    return c->top[staff] + 4 * GAP - step * GAP / 2;
}

static lv_color_t note_color(const practice_t *run, uint32_t i, bool next)
{
    switch (run->notes[i].state) {
    case NOTE_HELD: return COL_AMBER;
    case NOTE_DONE: return COL_DONE_INK;
    case NOTE_MISSED: return COL_RED;
    case NOTE_SKIPPED: return lv_color_hex(0xA8A9B5);
    default: return next ? COL_BLUE_INK : COL_INK;
    }
}

static void draw_note(lv_layer_t *layer, const staff_ctx_t *c, int ox, int oy, uint32_t i, int x, lv_color_t col)
{
    const song_note_t *n = &c->song->notes[i];
    int staff = c->two_staves && n->staff == STAFF_BASS ? 1 : 0;
    // One staff: even low notes of a one-hand song go on the treble staff (ledger lines)
    notation_pos_t pos = notation_place(n->pitch, staff ? STAFF_BASS : STAFF_TREBLE, c->song->key_fifths, n->accidental);
    pos.acc = c->acc ? c->acc[i] : pos.acc;
    notation_len_t len = notation_length(n->dur);
    int y = oy + step_y(c, staff, pos.step);

    // Ledger lines
    for (int k = 1; k <= pos.ledger_below; k++) {
        int ly = oy + step_y(c, staff, -2 * k);
        line(layer, ox + x - 3, ly, ox + x + HEAD_W + 2, ly, COL_INK, 1);
    }
    for (int k = 1; k <= pos.ledger_above; k++) {
        int ly = oy + step_y(c, staff, 8 + 2 * k);
        line(layer, ox + x - 3, ly, ox + x + HEAD_W + 2, ly, COL_INK, 1);
    }

    // Head: filled for quarter and shorter, hollow for half and whole
    int hx = ox + x, hy = y - HEAD_H / 2;
    if (len.value >= VALUE_QUARTER) {
        fill(layer, hx, hy, hx + HEAD_W - 1, hy + HEAD_H - 1, col, LV_OPA_COVER, LV_RADIUS_CIRCLE);
    } else {
        ring(layer, hx, hy, hx + HEAD_W - 1, hy + HEAD_H - 1, col, 2);
    }
    if (len.dotted) fill(layer, hx + HEAD_W + 2, y - 1, hx + HEAD_W + 4, y + 1, col, LV_OPA_COVER, 1);

    // Accidental to the left of the head
    const lv_image_dsc_t *acc = pos.acc == ACC_SHARP ? &glyph_sharp : pos.acc == ACC_FLAT ? &glyph_flat :
                                pos.acc == ACC_NATURAL ? &glyph_natural : pos.acc == ACC_DOUBLE_SHARP ? &glyph_double_sharp :
                                pos.acc == ACC_DOUBLE_FLAT ? &glyph_double_flat : NULL;
    if (acc) {
        bool flat_shape = pos.acc == ACC_FLAT || pos.acc == ACC_DOUBLE_FLAT;
        int ay = flat_shape ? y - acc->header.h + 5 : y - acc->header.h / 2;
        glyph(layer, acc, hx - acc->header.w - 1, ay, col);
    }

    // Stem and flags (none for whole notes): up on the right below the middle line
    if (len.value == VALUE_WHOLE) return;
    bool up = pos.step < 4;
    int sx = up ? hx + HEAD_W - 1 : hx;
    int sy2 = up ? y - STEM_LEN : y + STEM_LEN;
    line(layer, sx, y, sx, sy2, col, 1);
    int flags = len.value == VALUE_EIGHTH ? 1 : len.value == VALUE_SIXTEENTH ? 2 : 0;
    for (int f = 0; f < flags; f++) {
        int fy = up ? sy2 + f * 6 : sy2 - f * 6;
        line(layer, sx, fy, sx + 7, fy + (up ? 9 : -9), col, 2);
    }
}

static void draw_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    const staff_ctx_t *c = lv_obj_get_user_data(obj);
    if (!c || !c->song) return;
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    int ox = a.x1, oy = a.y1, w = lv_area_get_width(&a), h = lv_area_get_height(&a);
    const song_t *s = c->song;
    const practice_t *run = c->run;

    fill(layer, ox, oy, ox + w - 1, oy + h - 1, COL_PAPER, LV_OPA_COVER, 0);

    int32_t pos = practice_position(run);
    double ppt = (double)QUARTER_PX / SONG_PPQ;
    #define TICK_X(t) (PLAYHEAD_X + (int)(((double)(int64_t)(t) - pos) * ppt))

    // Play line band behind everything
    fill(layer, ox + PLAYHEAD_X - 10, oy, ox + PLAYHEAD_X + 18, oy + h - 1, lv_color_hex(0xDCE6FF), LV_OPA_COVER, 0);

    int nstaves = c->two_staves ? 2 : 1;
    for (int st = 0; st < nstaves; st++) {
        for (int k = 0; k < 5; k++) {
            int y = oy + c->top[st] + k * GAP;
            line(layer, ox + 2, y, ox + w - 3, y, COL_INK, 1);
        }
    }

    // Bar lines
    uint32_t bar = song_ticks_per_bar(s);
    if (bar == 0) bar = SONG_PPQ * 4;
    int32_t first_bar = pos > 0 ? pos - pos % (int32_t)bar - (int32_t)bar : 0;
    for (int32_t t = first_bar; t <= (int32_t)s->length; t += bar) {
        int x = TICK_X(t) - 4;
        if (x < c->content_x) continue;
        if (x > w) break;
        int y1 = oy + c->top[0], y2 = oy + c->top[nstaves - 1] + 4 * GAP;
        line(layer, ox + x, y1, ox + x, y2, COL_INK, t == (int32_t)s->length ? 3 : 1);
    }

    // Notes in view (sorted by start: stop at the first one beyond the right edge)
    uint32_t next[16];
    int n_next = view_next_notes(run, next, 16);
    for (uint32_t i = 0; i < s->n_notes; i++) {
        int x = TICK_X(s->notes[i].start);
        if (x > w + 4) break;
        int xe = TICK_X(s->notes[i].start + s->notes[i].dur);
        if (xe < c->content_x && x < c->content_x - 20) continue;
        if (x < c->content_x) continue;   // already passed: scrolled under the clef area
        bool is_next = false;
        for (int k = 0; k < n_next; k++) is_next |= next[k] == i;
        draw_note(layer, c, ox, oy, i, x, note_color(run, i, is_next));
    }

    // Clef area on top, so passing notes slide under it
    fill(layer, ox, oy, ox + c->content_x - 4, oy + h - 1, COL_PAPER, LV_OPA_COVER, 0);
    for (int st = 0; st < nstaves; st++) {
        for (int k = 0; k < 5; k++) {
            int y = oy + c->top[st] + k * GAP;
            line(layer, ox + 2, y, ox + c->content_x - 4, y, COL_INK, 1);
        }
        bool bass = c->two_staves && st == 1;
        if (bass) glyph(layer, &glyph_bass, ox + 4, oy + c->top[st] - 1, COL_INK);
        else glyph(layer, &glyph_treble, ox + 3, oy + c->top[st] - 13, COL_INK);
        // Key signature
        int8_t steps[7];
        int nk = notation_key_signature(s->key_fifths, bass ? STAFF_BASS : STAFF_TREBLE, steps);
        const lv_image_dsc_t *kg = s->key_fifths > 0 ? &glyph_sharp : &glyph_flat;
        int shown = nk < 3 ? nk : 3;              // room for 3; more keys are rare for beginners
        const int key_x = 28, key_step = 7;
        for (int k = 0; k < shown; k++) {
            int y = oy + step_y(c, st, steps[k]);
            glyph(layer, kg, ox + key_x + k * key_step, s->key_fifths > 0 ? y - kg->header.h / 2 : y - kg->header.h + 5,
                  COL_INK);
        }
        // Time signature
        char num[4], den[4];
        lv_snprintf(num, sizeof(num), "%d", s->ts_num);
        lv_snprintf(den, sizeof(den), "%d", s->ts_den);
        int tx = ox + (shown ? key_x + (shown - 1) * key_step + kg->header.w + 2 : key_x);
        text(layer, num, tx, oy + c->top[st] - 2, FONT_L, COL_INK);
        text(layer, den, tx, oy + c->top[st] + 2 * GAP - 2, FONT_L, COL_INK);
    }

    // Play line
    line(layer, ox + PLAYHEAD_X + 4, oy + 4, ox + PLAYHEAD_X + 4, oy + h - 5, COL_BLUE_INK, 2);
    #undef TICK_X
}

static void delete_cb(lv_event_t *e)
{
    staff_ctx_t *c = lv_obj_get_user_data(lv_event_get_target(e));
    if (c) lv_free(c->acc);
    lv_free(c);
}

// Accidentals as printed music shows them: once per bar and staff position, cancelled
// with a natural when needed. Notes are sorted by time, so one pass per staff works.
static void work_out_accidentals(staff_ctx_t *c)
{
    const song_t *s = c->song;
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
    staff_ctx_t *c = lv_malloc(sizeof(staff_ctx_t));
    if (!c) return NULL;
    memset(c, 0, sizeof(*c));
    c->song = song;
    c->run = run;
    for (uint32_t i = 0; song && i < song->n_notes; i++) {
        if (song->notes[i].staff == STAFF_BASS) c->two_staves = true;
    }
    if (c->two_staves) {
        // Treble staff with room for two ledger lines above; bass staff below with the
        // space for middle C between them
        c->top[0] = 22;
        c->top[1] = 22 + 4 * GAP + 6 * GAP;
    } else {
        c->top[0] = h / 2 - 2 * GAP;
    }
    if (song) work_out_accidentals(c);
    // Clef, key signature (up to 3 shown) and time signature come first
    int nk = song ? (song->key_fifths < 0 ? -song->key_fifths : song->key_fifths) : 0;
    int shown = nk < 3 ? nk : 3;
    const lv_image_dsc_t *kg = song && song->key_fifths < 0 ? &glyph_flat : &glyph_sharp;
    c->content_x = 28 + (shown ? (shown - 1) * 7 + kg->header.w + 2 : 0) + 18;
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
