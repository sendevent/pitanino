// Game view: note pills fly towards the hit line where a small runner waits. A hit
// makes it jump and shows PERFECT / GOOD; a miss makes it flash red and shake.
// Pill length is the note's duration, its height the pitch.

#include <stdlib.h>
#include <string.h>

#include "esp_timer.h"
#include "notation.h"
#include "theme.h"
#include "views.h"

#define QUARTER_PX   48
#define HIT_X        52
#define GROUND_H     22
#define PILL_H       18
#define MAX_LANES    12

typedef struct {
    const song_t *song;
    const practice_t *run;
    int8_t lane_of[128];
    int n_lanes;
    uint32_t fb_ms;                 // when the last feedback happened
    bool fb_hit;
    const char *fb_text;
} game_ctx_t;

static const uint32_t s_colors[] = {0x7FA7FF, 0xFF7AA8, 0xFFB547, 0x2EC4B6, 0xB98CFF, 0xFF8A4C};

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static void rect(lv_layer_t *layer, int x1, int y1, int x2, int y2, lv_color_t c, lv_opa_t opa, int radius)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = c;
    d.bg_opa = opa;
    d.radius = radius;
    lv_area_t a = {x1, y1, x2, y2};
    lv_draw_rect(layer, &d, &a);
}

static void label(lv_layer_t *layer, const char *t, int x, int y, const lv_font_t *f, lv_color_t c)
{
    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.text = t;
    d.text_local = 1;   // t may live on the caller's stack
    d.font = f;
    d.color = c;
    lv_area_t a = {x, y, x + 120, y + f->line_height};
    lv_draw_label(layer, &d, &a);
}

static void draw_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    const game_ctx_t *c = lv_obj_get_user_data(obj);
    if (!c || !c->song) return;
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    int ox = a.x1, oy = a.y1, w = lv_area_get_width(&a), h = lv_area_get_height(&a);
    const song_t *s = c->song;
    const practice_t *run = c->run;
    uint32_t t = now_ms();
    uint32_t since = t - c->fb_ms;

    // Sky, ground, hit line
    rect(layer, ox, oy, ox + w - 1, oy + h - 1, lv_color_hex(0x182050), LV_OPA_COVER, 0);
    rect(layer, ox, oy + h - GROUND_H, ox + w - 1, oy + h - 1, lv_color_hex(0x232B66), LV_OPA_COVER, 0);
    rect(layer, ox, oy + h - GROUND_H, ox + w - 1, oy + h - GROUND_H + 1, lv_color_hex(0x3A4590), LV_OPA_COVER, 0);
    rect(layer, ox + HIT_X - 1, oy + 6, ox + HIT_X + 1, oy + h - GROUND_H - 2, COL_AMBER, LV_OPA_50, 0);

    int32_t pos = practice_position(run);
    double ppt = (double)QUARTER_PX / SONG_PPQ;
    int lane_h = (h - GROUND_H - 16) / (c->n_lanes ? c->n_lanes : 1);
    for (uint32_t i = 0; i < s->n_notes; i++) {
        const song_note_t *n = &s->notes[i];
        const practice_note_t *pn = &run->notes[i];
        int x1 = HIT_X + (int)(((double)n->start - pos) * ppt);
        if (x1 > w) break;
        int len = (int)(n->dur * ppt) - 4;
        if (len < PILL_H) len = PILL_H;
        if (x1 + len < 0 || pn->state == NOTE_SKIPPED || pn->state == NOTE_DONE) continue;
        int lane = c->lane_of[n->pitch];
        if (lane < 0) continue;
        int y = oy + 8 + lane * lane_h + (lane_h - PILL_H) / 2;
        lv_color_t col = lv_color_hex(s_colors[n->pitch % 6]);
        lv_opa_t opa = LV_OPA_COVER;
        if (pn->state == NOTE_MISSED) {
            col = lv_color_hex(0x5A6190);
            opa = LV_OPA_60;
        } else if (pn->state == NOTE_HELD) {
            col = COL_TEAL;
        }
        rect(layer, ox + x1, y, ox + x1 + len, y + PILL_H, col, opa, PILL_H / 2);
        char name[6];
        notation_name(n->pitch, s->key_fifths, name, sizeof(name));
        name[name[1] == '#' || name[1] == 'b' ? 2 : 1] = '\0';   // letter (+ accidental) only
        if (x1 + 6 > 0) label(layer, name, ox + x1 + 6, y + 2, FONT_M, lv_color_hex(0x10142B));
    }

    // Runner: jumps on a hit, shakes on a miss
    int jump = 0, shake = 0;
    lv_color_t body = COL_TEAL;
    if (c->fb_text && since < 350) {
        if (c->fb_hit) {
            int k = (int)since - 175;
            jump = 24 - k * k * 24 / (175 * 175);
        } else {
            shake = (since / 40) % 2 ? 3 : -3;
            body = COL_RED;
        }
    }
    int bx = ox + HIT_X - 26 + shake, by = oy + h - GROUND_H - 40 - jump;
    rect(layer, bx + 6, by + 4, bx + 32, by + 30, body, LV_OPA_COVER, 12);           // body
    rect(layer, bx + 22, by + 11, bx + 26, by + 15, lv_color_hex(0x10142B), LV_OPA_COVER, 2);   // eye
    int step = (t / 120) % 2;                                                          // running legs
    rect(layer, bx + 10, by + 30, bx + 15, by + 39 - (step ? 3 : 0), body, LV_OPA_COVER, 2);
    rect(layer, bx + 22, by + 30, bx + 27, by + 39 - (step ? 0 : 3), body, LV_OPA_COVER, 2);

    if (c->fb_text && since < 700) {
        // Above the runner's head, rising a little as it fades
        label(layer, c->fb_text, bx - 4, by - 22 - (int)(since / 50), FONT_L, c->fb_hit ? COL_TEAL : COL_RED);
    }
}

void game_view_feedback(lv_obj_t *view, bool hit, int timing_ms)
{
    if (!view) return;
    game_ctx_t *c = lv_obj_get_user_data(view);
    if (!c) return;
    c->fb_ms = now_ms();
    c->fb_hit = hit;
    int a = abs(timing_ms);
    c->fb_text = !hit ? "MISS" : a < 60 ? "PERFECT!" : a < 130 ? "GOOD" : "OK";
}

static void delete_cb(lv_event_t *e)
{
    lv_free(lv_obj_get_user_data(lv_event_get_target(e)));
}

lv_obj_t *game_view_create(lv_obj_t *parent, int x, int y, int w, int h, const song_t *song, const practice_t *run)
{
    game_ctx_t *c = lv_malloc(sizeof(game_ctx_t));
    if (!c) return NULL;
    memset(c, 0, sizeof(*c));
    memset(c->lane_of, -1, sizeof(c->lane_of));
    c->song = song;
    c->run = run;
    // Lanes: distinct pitches to play, high on top; too many share lanes by range
    bool used[128] = {false};
    int lo = 127, hi = 0;
    for (uint32_t i = 0; song && i < song->n_notes; i++) {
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
