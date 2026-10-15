// Roll view (Train mode): one lane per pitch used in the song, notes as bars as long
// as they should be held. The held note fills up to the hit line; a played note shows
// how its length went: right teal, too short sun, too long coral. A chip says when to
// keep holding and when to let go.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "notation.h"
#include "theme.h"
#include "views.h"

#define BEAT_PX      36
#define HIT_X        95
#define GUTTER_MIN   28                   // lane names; wider for long (solfège) names
#define MAX_LANES    15
#define LANE_H_MAX   30
#define BAR_H_MAX    20
#define TOP_PAD      4

typedef struct {
    view_common_t common;
    uint8_t lane_pitch[MAX_LANES];    // high to low
    int8_t lane_of[128];              // pitch -> lane, -1 if not shown
    int n_lanes;
    int gutter_w;
    uint32_t longest;                 // longest note (a bar can reach in from far left)
    char names[MAX_LANES][16];            // gutter: "F#4" / "Фа#4"
    char labels[MAX_LANES][16];           // on the bars: "F#" / "Фа#"
} roll_ctx_t;

static lv_color_t done_color(const practice_t *run, uint32_t i)
{
    switch (run->notes[i].state) {
    case NOTE_MISSED: return COL_RED;
    case NOTE_DONE: {
        int v = practice_length_verdict(run, i);
        return v < 0 ? COL_SUN : v > 0 ? COL_CORAL : COL_TEAL;
    }
    default: return COL_SURFACE2;
    }
}

static void draw_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    const roll_ctx_t *c = lv_obj_get_user_data(obj);
    if (!c || !c->common.song || c->n_lanes == 0) return;
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    int ox = a.x1, oy = a.y1, w = lv_area_get_width(&a), h = lv_area_get_height(&a);
    const song_t *s = c->common.song;
    const practice_t *run = c->common.run;

    int lane_h = (h - TOP_PAD) / c->n_lanes;
    if (lane_h > LANE_H_MAX) lane_h = LANE_H_MAX;
    int bar_h = lane_h - 6 < BAR_H_MAX ? lane_h - 6 : BAR_H_MAX;
    if (bar_h < 6) bar_h = lane_h - 2;
    int top = oy + TOP_PAD + (h - TOP_PAD - lane_h * c->n_lanes) / 2;   // few lanes: in the middle

    // The lane of the next note is highlighted
    uint32_t next[16];
    int n_next = c->common.no_hints ? 0 : view_next_notes(run, next, 16);
    bool cur_lane[MAX_LANES] = {false};
    for (int k = 0; k < n_next; k++) {
        int l = c->lane_of[s->notes[next[k]].pitch];
        if (l >= 0) cur_lane[l] = true;
    }
    view_fill(layer, ox, oy, ox + w - 1, oy + h - 1, COL_BG, 0);
    for (int l = 0; l < c->n_lanes; l++) {
        int y = top + l * lane_h;
        lv_color_t bg = cur_lane[l] ? COL_SURFACE : (l % 2 ? lv_color_hex(0x121736) : lv_color_hex(0x151A3D));
        view_fill(layer, ox + c->gutter_w, y, ox + w - 1, y + lane_h - 1, bg, 0);
    }

    int32_t pos = practice_position(run);
    int held_idx = -1;
    bool held_lane[MAX_LANES] = {false};
    // From the first note that can still reach the gutter (a long bar from far left)
    int64_t pos_px = view_px(pos, BEAT_PX);
    int64_t t_lo = (int64_t)pos - (int64_t)(HIT_X + 8) * SONG_PPQ / BEAT_PX - c->longest;
    for (uint32_t i = view_first_note(s, t_lo); i < s->n_notes; i++) {
        const song_note_t *n = &s->notes[i];
        int x1 = HIT_X + (int)(view_px(n->start, BEAT_PX) - pos_px);   // as the redraw check
        if (x1 > w) break;
        int len = (int)view_px(n->dur, BEAT_PX) - 4;
        if (len < bar_h) len = bar_h;
        int x2 = x1 + len;
        if (x2 < c->gutter_w) continue;
        int l = c->lane_of[n->pitch];
        if (l < 0) continue;
        int y = top + l * lane_h + (lane_h - bar_h) / 2;
        const practice_note_t *pn = &run->notes[i];
        int r = bar_h / 2;

        if (pn->state == NOTE_SKIPPED) {
            view_frame(layer, ox + x1, y, ox + x2, y + bar_h - 1, COL_LILAC, 1, r);
            continue;
        }
        if (pn->state == NOTE_HELD) {
            // Fills from the bar's start to the hit line; sun border around it
            held_idx = (int)i;
            held_lane[l] = true;
            view_fill(layer, ox + x1, y, ox + x2, y + bar_h - 1, COL_SURFACE2, r);
            int fx = HIT_X < x2 ? HIT_X : x2;
            if (fx > x1) view_fill(layer, ox + x1, y, ox + fx, y + bar_h - 1, COL_TEAL, r);
            view_frame(layer, ox + x1 - 2, y - 2, ox + x2 + 2, y + bar_h + 1, COL_SUN, 2, r + 2);
        } else {
            view_fill(layer, ox + x1, y, ox + x2, y + bar_h - 1, done_color(run, i), r);
        }
        if (len >= 16 && bar_h >= 12) {
            const char *nm = c->labels[l];
            bool upcoming = pn->state == NOTE_PENDING;
            lv_color_t tc = upcoming ? COL_DIM : COL_BG;
            if (upcoming) {
                for (int k = 0; k < n_next; k++) {
                    if (next[k] == i) tc = COL_TEXT;
                }
            }
            int tx = x1 + 4 < c->gutter_w + 2 ? c->gutter_w + 2 : x1 + 4;
            int lw = len - 6 < 30 ? len - 6 : 30;      // solfège names are wider than letters
            view_text(layer, nm, ox + tx, y + (bar_h - FONT_12->line_height) / 2, lw < 18 ? 18 : lw, FONT_12, tc,
                      LV_TEXT_ALIGN_CENTER);
        }
    }

    // Gutter with the note names (the next note's lane in sun), over bars passing it
    view_fill(layer, ox, oy, ox + c->gutter_w - 1, oy + h - 1, COL_BAR, 0);
    for (int l = 0; l < c->n_lanes && lane_h >= 10; l++) {
        int y = top + l * lane_h;
        view_text(layer, c->names[l], ox + 2, y + (lane_h - FONT_10->line_height) / 2, c->gutter_w - 4, FONT_10,
                  cur_lane[l] ? COL_SUN : COL_DIM, LV_TEXT_ALIGN_LEFT);
    }
    // Keys held right now: a sun mark at the lane's edge
    for (int l = 0; l < c->n_lanes; l++) {
        if (!held_lane[l]) continue;
        int y = top + l * lane_h + (lane_h - bar_h) / 2;
        view_fill(layer, ox + c->gutter_w, y, ox + c->gutter_w + 3, y + bar_h - 1, COL_SUN, 2);
    }

    // Hit line with a knob on top
    view_fill(layer, ox + HIT_X - 1, oy + 2, ox + HIT_X, oy + h - 1, COL_SUN, 0);
    view_fill(layer, ox + HIT_X - 4, oy, ox + HIT_X + 3, oy + 5, COL_SUN, 2);

    // Keep holding / let go
    if (held_idx >= 0) {
        int v = practice_length_verdict(run, (uint32_t)held_idx);
        char t[48];
        snprintf(t, sizeof(t), "%s%s", v < 0 ? LV_SYMBOL_BELL " " : v == 0 ? LV_SYMBOL_OK " " : "",
                 tr(v < 0 ? S_KEEP_HOLDING : v == 0 ? S_LET_GO : S_TOO_LONG));
        lv_color_t fg = v < 0 ? COL_TEXT : COL_BG;
        lv_color_t bg = v < 0 ? COL_SURFACE : v == 0 ? COL_TEAL : COL_CORAL;
        int cw = view_text_width(t, FONT_12) + 18;
        view_chip(layer, t, ox + w - 6 - cw / 2, oy + 8, 18, FONT_12, bg, fg);
    }
    if (c->common.legend) view_legend(layer, c->common.legend, ox + w - 8, oy + h - 16, COL_DIM);
}

static void delete_cb(lv_event_t *e)
{
    lv_free(lv_obj_get_user_data(lv_event_get_target(e)));
}

lv_obj_t *roll_view_create(lv_obj_t *parent, int x, int y, int w, int h, const song_t *song, const practice_t *run)
{
    if (!song) return NULL;
    roll_ctx_t *c = lv_malloc(sizeof(roll_ctx_t));
    if (!c) return NULL;
    memset(c, 0, sizeof(*c));
    memset(c->lane_of, -1, sizeof(c->lane_of));
    c->gutter_w = GUTTER_MIN;
    c->common.song = song;
    c->common.run = run;
    c->common.px_per_beat = BEAT_PX;
    c->longest = view_longest_note(song);
    c->common.held_varies = true;
    // Lanes: the distinct pitches the player has to play, highest on top. With too
    // many, keep the MAX_LANES around the middle of the range.
    bool used[128] = {false};
    for (uint32_t i = 0; i < song->n_notes; i++) {
        if (run->notes[i].state != NOTE_SKIPPED) used[song->notes[i].pitch] = true;
    }
    uint8_t list[128];
    int n = 0;
    for (int p = 127; p >= 0; p--) {
        if (used[p]) list[n++] = (uint8_t)p;
    }
    int skip = n > MAX_LANES ? (n - MAX_LANES) / 2 : 0;
    for (int i = skip; i < n && c->n_lanes < MAX_LANES; i++) {
        c->lane_pitch[c->n_lanes] = list[i];
        c->lane_of[list[i]] = (int8_t)c->n_lanes;
        theme_note_name(list[i], song->key_fifths, true, true, c->names[c->n_lanes], sizeof(c->names[0]));
        theme_note_name(list[i], song->key_fifths, false, true, c->labels[c->n_lanes], sizeof(c->labels[0]));
        int nw = view_text_width(c->names[c->n_lanes], FONT_10) + 6;
        if (nw > c->gutter_w) c->gutter_w = nw;
        c->n_lanes++;
    }
    // Pitches beyond the lanes shown go on the top or bottom lane: every note to play
    // stays visible (the key strip and its edge chips tell which key it is)
    for (int i = 0; i < n && c->n_lanes > 0; i++) {
        if (c->lane_of[list[i]] >= 0) continue;
        c->lane_of[list[i]] = (int8_t)(list[i] > c->lane_pitch[0] ? 0 : c->n_lanes - 1);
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
