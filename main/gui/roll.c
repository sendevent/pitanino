// Roll view (Train mode): one row per pitch used in the song, notes as bars as long
// as they should be held. A held note fills up; past its written length the extra
// shows orange, so the player sees when to let go.

#include <string.h>

#include "notation.h"
#include "theme.h"
#include "views.h"

#define QUARTER_PX   44
#define PLAYHEAD_X   92
#define LABEL_W      26
#define MAX_ROWS     16
#define BAR_H_MAX    18

typedef struct {
    const song_t *song;
    const practice_t *run;
    uint8_t row_pitch[MAX_ROWS];      // high to low
    int8_t row_of[128];               // pitch -> row, -1 if not shown
    int n_rows;
    char names[MAX_ROWS][6];
} roll_ctx_t;

static void rect(lv_layer_t *layer, int x1, int y1, int x2, int y2, lv_color_t c, int radius)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = c;
    d.bg_opa = LV_OPA_COVER;
    d.radius = radius;
    lv_area_t a = {x1, y1, x2, y2};
    lv_draw_rect(layer, &d, &a);
}

static void frame_rect(lv_layer_t *layer, int x1, int y1, int x2, int y2, lv_color_t c, int radius)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_opa = LV_OPA_TRANSP;
    d.border_color = c;
    d.border_width = 2;
    d.radius = radius;
    lv_area_t a = {x1, y1, x2, y2};
    lv_draw_rect(layer, &d, &a);
}

static void draw_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    const roll_ctx_t *c = lv_obj_get_user_data(obj);
    if (!c || !c->song || c->n_rows == 0) return;
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    int ox = a.x1, oy = a.y1, w = lv_area_get_width(&a), h = lv_area_get_height(&a);
    const song_t *s = c->song;
    const practice_t *run = c->run;

    rect(layer, ox, oy, ox + w - 1, oy + h - 1, lv_color_hex(0x141938), 0);
    int row_h = (h - 6) / c->n_rows;
    int bar_h = row_h - 6 < BAR_H_MAX ? row_h - 6 : BAR_H_MAX;
    if (bar_h < 4) bar_h = 4;

    // Row guides (names are drawn last, over the bars that scroll past them)
    for (int r = 0; r < c->n_rows; r++) {
        int y = oy + 3 + r * row_h;
        rect(layer, ox, y, ox + w - 1, y, lv_color_hex(0x1F2550), 0);
    }

    int32_t pos = practice_position(run);
    double ppt = (double)QUARTER_PX / SONG_PPQ;
    uint32_t next[16];
    int n_next = view_next_notes(run, next, 16);

    for (uint32_t i = 0; i < s->n_notes; i++) {
        const song_note_t *n = &s->notes[i];
        int x1 = PLAYHEAD_X + (int)(((double)n->start - pos) * ppt);
        if (x1 > w) break;
        int len = (int)(n->dur * ppt) - 3;
        if (len < 6) len = 6;
        int x2 = x1 + len;
        if (x2 < LABEL_W) continue;
        int r = c->row_of[n->pitch];
        if (r < 0) continue;
        int y = oy + 3 + r * row_h + (row_h - bar_h) / 2;

        const practice_note_t *pn = &run->notes[i];
        bool skipped = pn->state == NOTE_SKIPPED;
        lv_color_t base = skipped ? lv_color_hex(0x1D2244) : lv_color_hex(0x2F3770);
        if (pn->state == NOTE_PENDING && n_next) {
            for (int k = 0; k < n_next; k++) {
                if (next[k] == i) base = lv_color_hex(0x3A4590);
            }
        }
        rect(layer, ox + x1, y, ox + x2, y + bar_h, base, bar_h / 2);

        float f = practice_fill(run, i);
        if (f > 0.0f) {
            // Fill: right length teal, the part held too long orange
            int filled = (int)(len * (f < 1.0f ? f : 1.0f));
            lv_color_t fc = COL_TEAL;
            if (pn->state == NOTE_DONE && f < 0.7f) fc = COL_BLUE;            // let go too early
            rect(layer, ox + x1, y, ox + x1 + filled, y + bar_h, fc, bar_h / 2);
            if (f > 1.0f) {
                int extra = (int)(len * (f - 1.0f));
                if (extra > 120) extra = 120;
                rect(layer, ox + x2 - bar_h / 2, y, ox + x2 + extra, y + bar_h, COL_ORANGE, bar_h / 2);
            }
        }
        if (pn->state == NOTE_MISSED) frame_rect(layer, ox + x1, y, ox + x2, y + bar_h, COL_RED, bar_h / 2);
        if (pn->state == NOTE_HELD) {
            frame_rect(layer, ox + x1 - 1, y - 1, ox + x2 + 1, y + bar_h + 1, COL_AMBER, bar_h / 2);
            // "let go here" marker at the written end
            rect(layer, ox + x2 - 1, y - 4, ox + x2 + 1, y + bar_h + 4, COL_TEXT, 0);
        }
    }

    // Note names in a column of their own
    rect(layer, ox, oy, ox + LABEL_W, oy + h - 1, lv_color_hex(0x141938), 0);
    for (int r = 0; r < c->n_rows && row_h >= 10; r++) {
        int y = oy + 3 + r * row_h;
        lv_draw_label_dsc_t d;
        lv_draw_label_dsc_init(&d);
        d.text = c->names[r];
        d.font = FONT_S;
        d.color = COL_DIM;
        lv_area_t ta = {ox + 3, y + (row_h - 12) / 2, ox + LABEL_W, y + row_h};
        lv_draw_label(layer, &d, &ta);
    }

    // Play line
    rect(layer, ox + PLAYHEAD_X - 1, oy, ox + PLAYHEAD_X, oy + h - 1, COL_AMBER, 0);
}

static void delete_cb(lv_event_t *e)
{
    lv_free(lv_obj_get_user_data(lv_event_get_target(e)));
}

lv_obj_t *roll_view_create(lv_obj_t *parent, int x, int y, int w, int h, const song_t *song, const practice_t *run)
{
    roll_ctx_t *c = lv_malloc(sizeof(roll_ctx_t));
    if (!c) return NULL;
    memset(c, 0, sizeof(*c));
    memset(c->row_of, -1, sizeof(c->row_of));
    c->song = song;
    c->run = run;
    // Rows: the distinct pitches the player has to play, highest on top. With too many,
    // keep the MAX_ROWS around the middle of the range.
    bool used[128] = {false};
    for (uint32_t i = 0; song && i < song->n_notes; i++) {
        if (run->notes[i].state != NOTE_SKIPPED) used[song->notes[i].pitch] = true;
    }
    uint8_t list[128];
    int n = 0;
    for (int p = 127; p >= 0; p--) {
        if (used[p]) list[n++] = (uint8_t)p;
    }
    int skip = n > MAX_ROWS ? (n - MAX_ROWS) / 2 : 0;
    for (int i = skip; i < n && c->n_rows < MAX_ROWS; i++) {
        c->row_pitch[c->n_rows] = list[i];
        c->row_of[list[i]] = (int8_t)c->n_rows;
        notation_name(list[i], song->key_fifths, c->names[c->n_rows], sizeof(c->names[0]));
        c->n_rows++;
    }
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
