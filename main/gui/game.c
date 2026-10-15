// Game view: note pills fly towards the hit line where Pyta waits. A catch flashes the
// pill white with two rings and makes Pyta jump; a miss makes it shake and blush red.
// Pill length is the note's duration, its lane the pitch, its colour the note name.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_timer.h"
#include "theme.h"
#include "views.h"
#include "widgets.h"

#define BEAT_PX      40
#define HIT_X        64
#define GROUND_H     16
#define PILL_H       18
#define LANE_H_MAX   22
#define MAX_LANES    10
#define MASCOT       32
#define FLASH_MS     200
#define WORD_MS      600

typedef struct {
    view_common_t common;
    int8_t lane_of[128];
    int n_lanes;
    uint32_t longest;               // longest note (a pill can reach in from far left)
    uint32_t fb_ms;                 // when the last feedback happened
    bool fb_hit;
    int fb_lane;
    const char *fb_text;
    bool fb_great;                  // the colour goes by the kind of hit, not by the word
} game_ctx_t;

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static int lane_h_of(const game_ctx_t *c, int h)
{
    int lh = (h - GROUND_H - 12) / (c->n_lanes ? c->n_lanes : 1);
    return lh > LANE_H_MAX ? LANE_H_MAX : lh;
}

// Pyta from flat shapes (see widgets.c mascot_create), size s, top-left x, y
static void draw_mascot(lv_layer_t *layer, int x, int y, int s, lv_color_t body, int step)
{
    #define P(v) ((v) * s / 100)
    view_fill(layer, x + P(22), y + P(80) - (step ? 1 : 0), x + P(42), y + s - 1, COL_MASCOT_FEET, P(8));
    view_fill(layer, x + P(58), y + P(80) - (step ? 0 : 1), x + P(78), y + s - 1, COL_MASCOT_FEET, P(8));
    view_fill(layer, x, y, x + s - 1, y + P(88), body, LV_RADIUS_CIRCLE);
    for (int i = 0; i < 2; i++) {
        int ex = x + P(20 + i * 36), ey = y + P(24);
        view_fill(layer, ex, ey, ex + P(24), ey + P(28), COL_TEXT, LV_RADIUS_CIRCLE);
        view_fill(layer, ex + P(9), ey + P(10), ex + P(9) + P(12), ey + P(10) + P(14), COL_BG, LV_RADIUS_CIRCLE);
        view_fill(layer, x + P(10 + i * 66), y + P(54), x + P(24 + i * 66), y + P(64), COL_CHEEK, LV_RADIUS_CIRCLE);
    }
    view_fill(layer, x + P(40), y + P(58), x + P(60), y + P(68), COL_BG, P(5));
    #undef P
}

static void draw_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    const game_ctx_t *c = lv_obj_get_user_data(obj);
    if (!c || !c->common.song) return;
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    int ox = a.x1, oy = a.y1, w = lv_area_get_width(&a), h = lv_area_get_height(&a);
    const song_t *s = c->common.song;
    const practice_t *run = c->common.run;
    uint32_t t = now_ms();
    uint32_t since = t - c->fb_ms;
    int ground = oy + h - GROUND_H;

    // Sky (the one gradient), lanes, ground, hit line
    lv_draw_rect_dsc_t sky;
    lv_draw_rect_dsc_init(&sky);
    sky.bg_color = lv_color_hex(0x161D4E);
    sky.bg_grad.dir = LV_GRAD_DIR_VER;
    sky.bg_grad.stops_count = 2;
    sky.bg_grad.stops[0].color = lv_color_hex(0x161D4E);
    sky.bg_grad.stops[0].frac = 0;
    sky.bg_grad.stops[0].opa = LV_OPA_COVER;
    sky.bg_grad.stops[1].color = COL_BG;
    sky.bg_grad.stops[1].frac = 255;
    sky.bg_grad.stops[1].opa = LV_OPA_COVER;
    lv_area_t sa = {ox, oy, ox + w - 1, ground - 1};
    lv_draw_rect(layer, &sky, &sa);
    int lane_h = lane_h_of(c, h);
    int top = oy + 8;
    for (int l = 1; l < c->n_lanes; l++) {
        int y = top + l * lane_h;
        view_fill(layer, ox, y, ox + w - 1, y, lv_color_hex(0x1E2552), 0);
    }
    view_fill(layer, ox, ground, ox + w - 1, oy + h - 1, COL_SURFACE, 0);
    view_fill(layer, ox, ground, ox + w - 1, ground, COL_LINE, 0);
    view_fill(layer, ox + HIT_X - 1, oy + 4, ox + HIT_X, ground - 1, COL_SCROLL, 0);

    int32_t pos = practice_position(run);
    int64_t pos_px = view_px(pos, BEAT_PX);

    // Finish line at the end of the song: a chequered post with a flag on top
    int fx = HIT_X + (int)(view_px(s->length, BEAT_PX) - pos_px);
    if (fx > -8 && fx < w) {
        for (int y = oy + 16, k = 0; y < ground; y += 6, k++) {
            view_fill(layer, ox + fx, y, ox + fx + 2, y + 5, k % 2 ? COL_TEXT : COL_BG, 0);
            view_fill(layer, ox + fx + 3, y, ox + fx + 5, y + 5, k % 2 ? COL_BG : COL_TEXT, 0);
        }
        view_text(layer, PYT_SYMBOL_FLAG, ox + fx - 4, oy, 20, FONT_14, COL_SUN, LV_TEXT_ALIGN_LEFT);
    }

    // From the first note whose pill can still be on screen (integer pixels: no FPU
    // for doubles on this chip)
    int64_t t_lo = (int64_t)pos - (int64_t)(HIT_X + PILL_H) * SONG_PPQ / BEAT_PX - c->longest;
    for (uint32_t i = view_first_note(s, t_lo); i < s->n_notes; i++) {
        const song_note_t *n = &s->notes[i];
        const practice_note_t *pn = &run->notes[i];
        int x1 = HIT_X - PILL_H / 2 + (int)(view_px(n->start, BEAT_PX) - pos_px);
        if (x1 > w) break;
        int len = (int)view_px(n->dur, BEAT_PX) - 4;
        if (len < PILL_H + 14) len = PILL_H + 14;
        if (x1 + len < 0 || pn->state == NOTE_SKIPPED || pn->state == NOTE_DONE) continue;
        int lane = c->lane_of[n->pitch];
        if (lane < 0) continue;
        int y = top + lane * lane_h + (lane_h - PILL_H) / 2;
        lv_color_t col = theme_note_color(n->pitch), tc = COL_BG;
        if (pn->state == NOTE_MISSED) {
            col = COL_LINE;
            tc = COL_DIM;
        } else if (pn->state == NOTE_HELD) {
            col = COL_TEXT;                                   // caught: white
        }
        view_fill(layer, ox + x1, y, ox + x1 + len, y + PILL_H - 1, col, PILL_H / 2);
        if (x1 + len > 0) {
            int tx = x1 + 6 < 2 ? 2 : x1 + 6;
            const char *nm = theme_note_letter(n->pitch);   // "C" or "До#": as wide as it needs
            view_text(layer, nm, ox + tx, y + 2, view_text_width(nm, FONT_12) + 2, FONT_12, tc, LV_TEXT_ALIGN_LEFT);
        }
    }

    // A catch: two rings around the hit point
    if (c->fb_text && c->fb_hit && since < FLASH_MS && c->fb_lane >= 0) {
        int cy = top + c->fb_lane * lane_h + lane_h / 2;
        int cx = ox + HIT_X;
        view_frame(layer, cx - 11, cy - 11, cx + 11, cy + 11, COL_TEAL, 2, LV_RADIUS_CIRCLE);
        view_frame(layer, cx - 18, cy - 18, cx + 18, cy + 18, lv_color_hex(0x1F8F7A), 2, LV_RADIUS_CIRCLE);
    }

    // Pyta: jumps on a catch, shakes on a miss, runs otherwise
    int jump = 0, shake = 0;
    lv_color_t body = COL_TEAL;
    if (c->fb_text && since < 350) {
        if (c->fb_hit) {
            int k = (int)since - 175;
            jump = 20 - k * k * 20 / (175 * 175);
        } else {
            shake = (since / 40) % 2 ? 3 : -3;
            body = COL_RED;
        }
    }
    int step = (t / 140) % 2;
    draw_mascot(layer, ox + HIT_X - MASCOT / 2 - 8 + shake, ground - MASCOT - jump, MASCOT, body, step);

    // Score and combo, top right
    char buf[24];
    snprintf(buf, sizeof(buf), "%lu", (unsigned long)run->stats.score);
    int sw = view_text_width(buf, FONT_16);
    view_text(layer, buf, ox + w - 8 - sw, oy + 4, sw + 2, FONT_16, COL_TEXT, LV_TEXT_ALIGN_LEFT);
    uint32_t mult = 1 + run->stats.combo / 10;
    if (mult > 4) mult = 4;
    if (mult > 1) {
        snprintf(buf, sizeof(buf), "x%lu", (unsigned long)mult);
        int cw = view_text_width(buf, FONT_12) + 16;
        view_chip(layer, buf, ox + w - 8 - sw - 6 - cw / 2, oy + 5, 16, FONT_12, COL_SUN, COL_BG);
    }

    // Great! / Good / Miss
    if (c->fb_text && since < WORD_MS) {
        lv_color_t fc = !c->fb_hit ? COL_RED : c->fb_great ? COL_SUN : COL_TEAL;
        view_text(layer, c->fb_text, ox + HIT_X + 10, oy + 4 - (int)(since / 60), 100, FONT_16, fc, LV_TEXT_ALIGN_LEFT);
    }
}

void game_view_feedback(lv_obj_t *view, bool hit, int timing_ms, int pitch)
{
    if (!view) return;
    game_ctx_t *c = lv_obj_get_user_data(view);
    if (!c) return;
    c->fb_ms = now_ms();
    c->fb_hit = hit;
    c->fb_lane = pitch >= 0 && pitch < 128 ? c->lane_of[pitch] : -1;
    int a = abs(timing_ms);
    // Great / Good / OK by thirds of the level's timing window (200 ms: 60 / 130)
    int win = c->common.run && c->common.run->cfg.window_ms ? c->common.run->cfg.window_ms : 200;
    c->fb_great = hit && a < win * 3 / 10;
    c->fb_text = tr(!hit ? S_FB_MISS : c->fb_great ? S_FB_GREAT : a < win * 13 / 20 ? S_FB_GOOD : S_FB_OK);
}

static void delete_cb(lv_event_t *e)
{
    lv_free(lv_obj_get_user_data(lv_event_get_target(e)));
}

lv_obj_t *game_view_create(lv_obj_t *parent, int x, int y, int w, int h, const song_t *song, const practice_t *run)
{
    if (!song) return NULL;
    game_ctx_t *c = lv_malloc(sizeof(game_ctx_t));
    if (!c) return NULL;
    memset(c, 0, sizeof(*c));
    memset(c->lane_of, -1, sizeof(c->lane_of));
    c->common.song = song;
    c->common.run = run;
    c->longest = view_longest_note(song);
    c->fb_lane = -1;
    // Lanes: distinct pitches to play, high on top; too many share lanes by range
    bool used[128] = {false};
    int lo = 127, hi = 0;
    for (uint32_t i = 0; i < song->n_notes; i++) {
        if (run->notes[i].state == NOTE_SKIPPED) continue;
        int p = song->notes[i].pitch;
        used[p] = true;
        if (p < lo) lo = p;
        if (p > hi) hi = p;
    }
    int distinct = 0;
    for (int p = 0; p < 128; p++) distinct += used[p];
    if (distinct > 0 && distinct <= MAX_LANES) {
        int lane = 0;
        for (int p = 127; p >= 0; p--) {
            if (used[p]) c->lane_of[p] = (int8_t)lane++;
        }
        c->n_lanes = lane;
    } else if (distinct > 0) {
        for (int p = lo; p <= hi; p++) c->lane_of[p] = (int8_t)((hi - p) * (MAX_LANES - 1) / (hi - lo ? hi - lo : 1));
        c->n_lanes = MAX_LANES;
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
