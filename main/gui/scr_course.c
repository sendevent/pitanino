// The course: piano from the very beginning (components/course). The player (a profile:
// scr_who.c) has a place in it: the map of lessons, then a lesson: pages that explain
// (the keys they speak of lit on the key strip) and tasks checked on the keyboard.
//
// Lessons that ask for exact keys (middle C, the hand positions) start by asking for
// the leftmost white key: the keyboard's OCTAVE shift is undone from then on, as in
// Beetles. Note names follow the setting (letters or Do Re Mi): {C}... in the texts.

#include <limits.h>
#include <stdio.h>
#include <string.h>

#include "esp_random.h"
#include "notation.h"

#include "app_state.h"
#include "course.h"
#include "library.h"
#include "midi.h"
#include "synth.h"
#include "glyphs.h"
#include "gui_internal.h"
#include "theme.h"
#include "uiutil.h"
#include "runctl.h"
#include "views.h"
#include "widgets.h"

#define COL_COURSE   COL_SKY
#define HINT_MS      8000              // a task's answer lights up after this long (or a wrong key)
#define FEEDBACK_MS  1400
#define EAR_GAP_MS   700               // the two notes of a higher/lower question
#define EAR_LEN_MS   550
#define PIC_GAP      8                 // a page's staff: its lines this far apart
#define PIC_Y        62                // (under three lines of text)
#define PIC_H        88
#define FLASH_MS     160               // a tick's flash

typedef enum { ST_MAP, ST_GATE, ST_LESSON, ST_DONE } state_t;

static state_t s_state;
static lv_obj_t *s_scr;
static cs_run_t s_run;
static status_bar_t s_bar;
static keystrip_t s_keys;
static bottom_bar_t s_bottom;
static lv_obj_t *s_text, *s_asked, *s_feedback, *s_dots, *s_ear_row, *s_legend;
static lv_obj_t *s_pic, *s_go, *s_beats;      // a page's picture; a hand-over's button; the ticks
static lv_obj_t *s_blind;                      // over the key strip: the keys are found by feel
static bool s_even_missed;                     // CS_EVEN: the last run was uneven (its bars shown red)
static int s_tick;                             // the last tick sounded (CS_BEAT) / beats held (CS_HOLD)
static uint32_t s_flash_ms;
static uint32_t s_feedback_ms;
static bool s_hint;                    // the answer is lit (a wrong key, or it took a while)
static bool s_paging;                  // on from a page (a tap): no "Right!"
static bool s_down[128], s_wrong[128];
static int s_shown_step = -1;
static int s_shown_step_beats = -1;            // the step the beat circles are for
// CS_RHYTHM: the slot shown as now, the pass whose taps are shown (bits per lane), the
// notes played while listening (and when to let them go), "your turn" said
static int s_rh_slot = -2, s_rh_pass = -1;
static uint16_t s_rh_hits[CS_RH_LANES];
static int s_demo_slot = -1;
static uint8_t s_demo_on[CS_RH_LANES];
static uint32_t s_demo_off[CS_RH_LANES];
static bool s_turn_said;
// The higher/lower notes: when they were started, which have sounded
static uint32_t s_ear_ms;
static int s_ear_phase;                // 0 none, 1 first on, 2 first off, 3 second on, 4 done
static int s_ear_on = -1;              // the ear test's note sounding now, -1 none
static run_gate_t s_gate;              // ST_GATE: waiting for the leftmost key

static void show_map(void);
static void start_lesson(int lesson);

// --------------------------------------------------------------------------- texts

// A text with its note names: {C} {D} ... become the names as the setting says
void course_text(i18n_str_t id, char *out, size_t len)
{
    static const char letters[] = "CDEFGAB";
    static const int pcs[] = {0, 2, 4, 5, 7, 9, 11};
    const char *s = tr(id);
    size_t n = 0;
    while (*s && n + 1 < len) {
        const char *l = s[0] == '{' && s[1] && s[2] == '}' ? strchr(letters, s[1]) : NULL;
        if (l && *l) {
            const char *name = theme_note_letter(pcs[l - letters]);
            for (; *name && n + 1 < len; name++) out[n++] = *name;
            s += 3;
        } else {
            out[n++] = *s++;
        }
    }
    out[n] = '\0';
}

#define co_text course_text

static library_learner_t *learner(void)
{
    return &library_course()->l[library_profile()];
}

// A row of the lists: a disc (number or symbol), a title, a dim note on the right
static lv_obj_t *list_row(lv_obj_t *parent, const char *disc, lv_color_t disc_col, const char *title,
                          lv_color_t title_col, const char *note)
{
    lv_obj_t *row = theme_button(parent, COL_SURFACE);
    lv_obj_set_size(row, 304, 34);
    lv_obj_t *d = theme_rect(row, 6, 4, 26, 26, disc_col, LV_RADIUS_CIRCLE);
    lv_obj_center(theme_label(d, FONT_12, COL_BG, disc));
    lv_obj_t *t = theme_label(row, FONT_14, title_col, title);
    lv_obj_set_size(t, 190, 18);
    lv_label_set_long_mode(t, LV_LABEL_LONG_DOT);
    lv_obj_align(t, LV_ALIGN_LEFT_MID, 42, 0);
    if (note) lv_obj_align(theme_label(row, FONT_12, COL_DIM, note), LV_ALIGN_RIGHT_MID, -10, 0);
    return row;
}

static lv_obj_t *list_box(void)
{
    lv_obj_t *box = theme_box(s_scr);
    lv_obj_set_pos(box, 0, 32);
    lv_obj_set_size(box, 320, 208);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(box, 4, 0);
    lv_obj_set_style_pad_bottom(box, 6, 0);
    lv_obj_add_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(box, LV_DIR_VER);
    return box;
}

// The notes played while listening to a rhythm: off
static void demo_off(void)
{
    for (int l = 0; l < CS_RH_LANES; l++) {
        if (s_demo_on[l]) midi_post(0x80, s_demo_on[l], 0);
        s_demo_on[l] = 0;
    }
}

// The ear test's note still sounding ends (a new pair, a new step, leaving)
static void ear_stop(void)
{
    if (s_ear_on >= 0) midi_post(0x80, (uint8_t)s_ear_on, 0);
    s_ear_on = -1;
    s_ear_ms = 0;
    s_ear_phase = 0;
}

static void clean(void)
{
    demo_off();
    ear_stop();
    lv_obj_clean(s_scr);
    gui_modal_end();
    s_text = s_asked = s_feedback = s_dots = s_ear_row = s_legend = NULL;
    s_pic = s_go = s_beats = s_blind = NULL;
    s_bar.bar = NULL;
    memset(&s_keys, 0, sizeof(s_keys));
}

// A black key as a flat ("D♭"), as the setting says
static void flat_name(int pitch, char *out, size_t len)
{
    static const char flats[12][3] = {"", "Db", "", "Eb", "", "", "Gb", "", "Ab", "", "Bb", ""};
    i18n_note_name(flats[pitch % 12], theme_solfege(), false, true, out, len);
}

// A key's name; a black key both ways ("C♯ / D♭")
static void key_name(int pitch, char *out, size_t len)
{
    const char *sharp = theme_note_letter(pitch % 12);
    if (cs_group_of(pitch) == 0) {
        snprintf(out, len, "%s", sharp);
        return;
    }
    char flat[16];
    flat_name(pitch, flat, sizeof(flat));
    snprintf(out, len, "%s / %s", sharp, flat);
}

// --------------------------------------------------------------------------- the map

static void lesson_clicked(lv_event_t *e)
{
    start_lesson((int)(intptr_t)lv_event_get_user_data(e));
}

// Back: who's playing (another player's place), then on to the course again
static void map_back_clicked(lv_event_t *e)
{
    g_gui.who_next = SCR_COURSE;
    gui_show(SCR_WHO);
}

static void show_map(void)
{
    s_state = ST_MAP;
    clean();
    g_state.key_offset = 0;                     // the keyboard as it is, until a lesson asks
    lv_obj_t *back;
    lv_obj_t *hdr = header_create(s_scr, learner()->name, map_back_clicked, &back);
    lv_obj_align(theme_label(hdr, FONT_12, COL_COURSE, tr(S_MODE_COURSE)), LV_ALIGN_RIGHT_MID, -10, 0);
    lv_obj_t *box = list_box();
    int done = learner()->lessons_done;
    lv_obj_t *focus = NULL;
    char title[64], num[12];
    for (int i = 0; i < cs_lesson_count(); i++) {
        co_text(cs_lesson(i)->title, title, sizeof(title));
        bool passed = i < done, next = i == done, open = i <= done;
        snprintf(num, sizeof(num), "%d", i + 1);
        lv_obj_t *row = list_row(box, passed ? LV_SYMBOL_OK : num, passed ? COL_TEAL : next ? COL_SUN : COL_LINE,
                                 title, open ? COL_TEXT : COL_MUTE, NULL);
        if (open) {
            lv_obj_add_event_cb(row, lesson_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        } else {
            lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);
            lv_group_remove_obj(row);
        }
        if (next || (!focus && i == cs_lesson_count() - 1)) focus = row;
    }
    lv_group_focus_obj(focus);
    lv_obj_scroll_to_view(focus, LV_ANIM_OFF);
}

// --------------------------------------------------------------------------- a lesson

static void update_keys(void)
{
    if (!s_keys.box) return;
    uint8_t lit[128], st[128] = {0};
    if (s_state == ST_GATE) {
        st[UU_KEYBOARD_LO] = KEY_NEXT;
    } else if (s_state == ST_LESSON) {
        cs_lit_keys(&s_run, s_hint, lit);
        for (int p = 0; p < 128; p++) {
            if (lit[p] == CS_LIT_MAIN) st[p] = KEY_NEXT;
            else if (lit[p] == CS_LIT_TWIN) st[p] = KEY_SOON;
            else if (lit[p] == CS_LIT_VARIANT) st[p] = KEY_OTHER;
        }
    }
    for (int p = 0; p < 128; p++) {
        if (s_down[p]) st[p] = s_wrong[p] ? KEY_WRONG : KEY_HELD;
    }
    keystrip_update(&s_keys, st);
}

static void feedback(const char *text, lv_color_t bg)
{
    if (!s_feedback) return;
    theme_set_text(lv_obj_get_child(s_feedback, 0), text);
    theme_set_color(s_feedback, bg);
    lv_obj_set_width(s_feedback, view_text_width(text, FONT_14) + 28);
    lv_obj_align(s_feedback, LV_ALIGN_TOP_MID, 0, STRIP_Y - 30);
    lv_obj_remove_flag(s_feedback, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_feedback);
    s_feedback_ms = gui_now_ms() | 1;
}

static void ear_play(void)
{
    ear_stop();                                 // (a note of the last pair may still sound)
    s_ear_ms = gui_now_ms() | 1;                // (0 means none)
}

static void ear_frame(uint32_t now)
{
    if (!s_ear_ms) return;
    uint8_t a, b;
    cs_ear_notes(&s_run, &a, &b);
    uint32_t t = now - s_ear_ms;
    if (s_ear_phase == 0) {
        midi_post(0x90, a, 90);
        s_ear_on = a;
        s_ear_phase = 1;
    } else if (s_ear_phase == 1 && t >= EAR_LEN_MS) {
        midi_post(0x80, a, 0);
        s_ear_on = -1;
        s_ear_phase = 2;
    } else if (s_ear_phase == 2 && t >= EAR_GAP_MS) {
        midi_post(0x90, b, 90);
        s_ear_on = b;
        s_ear_phase = 3;
    } else if (s_ear_phase == 3 && t >= EAR_GAP_MS + EAR_LEN_MS) {
        midi_post(0x80, b, 0);
        s_ear_on = -1;
        s_ear_phase = 4;
        s_ear_ms = 0;
    }
}

// A note met: what its lit keys are (as coloured on the strip)
static void legend_row(lv_color_t col, i18n_str_t fmt, const char *name)
{
    lv_obj_t *row = theme_box(s_legend);
    lv_obj_set_size(row, 296, 18);
    theme_rect(row, 0, 3, 12, 12, col, 3);
    char t[80];
    snprintf(t, sizeof(t), tr(fmt), name);
    lv_obj_t *l = theme_label(row, FONT_14, COL_TEXT, t);
    lv_obj_set_pos(l, 20, 0);
}

static void show_legend(const cs_step_t *s)
{
    lv_obj_clean(s_legend);
    if (s->kind != CS_MEET) {
        lv_obj_add_flag(s_legend, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_remove_flag(s_legend, LV_OBJ_FLAG_HIDDEN);
    char name[24];
    key_name(s->arg, name, sizeof(name));
    legend_row(COL_SKY, S_CO_LEG_HERE, name);
    legend_row(lv_color_mix(COL_SKY, COL_KEY_WHITE, 80), S_CO_LEG_TWINS, name);
    int flat, sharp;
    cs_variants(s->arg, &flat, &sharp);
    if (flat >= 0) {
        flat_name(flat, name, sizeof(name));
        legend_row(COL_LILAC, S_CO_LEG_FLAT, name);
    }
    if (sharp >= 0) {
        snprintf(name, sizeof(name), "%s", theme_note_letter(sharp % 12));
        legend_row(COL_LILAC, S_CO_LEG_SHARP, name);
    }
}

// --------------------------------------------------------------------------- pictures

static void pic_line(lv_layer_t *layer, int x1, int y1, int x2, int y2, lv_color_t c, int w)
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

// The music glyphs made for a 20 px staff, at this one's size
static void pic_glyph(lv_layer_t *layer, const lv_image_dsc_t *g, int x, int y, lv_color_t c)
{
    lv_draw_image_dsc_t d;
    lv_draw_image_dsc_init(&d);
    d.src = g;
    d.recolor = c;
    d.recolor_opa = LV_OPA_COVER;
    d.scale_x = d.scale_y = 256 * PIC_GAP / 20;
    d.pivot.x = 0;
    d.pivot.y = 0;
    lv_area_t a = {x, y, x + g->header.w - 1, y + g->header.h - 1};
    lv_draw_image(layer, &d, &a);
}

// A note head (hollow: a half or whole note), a stem (0: none, 1 up, -1 down)
static void pic_head(lv_layer_t *layer, int cx, int cy, lv_color_t c, bool hollow, int stem)
{
    int hw = PIC_GAP * 7 / 10, hh = PIC_GAP / 2;
    if (hollow) view_frame(layer, cx - hw, cy - hh, cx + hw, cy + hh, c, 2, LV_RADIUS_CIRCLE);
    else view_fill(layer, cx - hw, cy - hh, cx + hw, cy + hh, c, LV_RADIUS_CIRCLE);
    if (stem > 0) pic_line(layer, cx + hw - 1, cy, cx + hw - 1, cy - 7 * PIC_GAP / 2, c, 2);
    if (stem < 0) pic_line(layer, cx - hw + 1, cy, cx - hw + 1, cy + 7 * PIC_GAP / 2, c, 2);
}

// A note on the staff at x (ledger lines, accidental: -1 flat, 1 sharp), its name under
// the staff (NULL: none)
static void pic_note_key(lv_layer_t *layer, int top, int staff, int8_t fifths, uint8_t pitch, int acc, int cx,
                         lv_color_t c, const char *name)
{
    notation_pos_t p = notation_place(pitch, (uint8_t)staff, fifths, acc ? (int8_t)acc : SONG_ACC_NONE);
    int cy = top + 4 * PIC_GAP - p.step * PIC_GAP / 2;
    for (int k = 1; k <= p.ledger_below; k++) {
        int y = top + 4 * PIC_GAP + k * PIC_GAP;
        pic_line(layer, cx - PIC_GAP - 2, y, cx + PIC_GAP + 2, y, COL_INK, 1);
    }
    for (int k = 1; k <= p.ledger_above; k++) {
        int y = top - k * PIC_GAP;
        pic_line(layer, cx - PIC_GAP - 2, y, cx + PIC_GAP + 2, y, COL_INK, 1);
    }
    if (p.acc == ACC_SHARP || p.acc == ACC_FLAT) {
        const lv_image_dsc_t *g = p.acc == ACC_SHARP ? &glyph_sharp_big : &glyph_flat_big;
        int aw = g->header.w * PIC_GAP / 20, ah = g->header.h * PIC_GAP / 20;
        int ay = p.acc == ACC_FLAT ? cy - ah + PIC_GAP / 2 + 1 : cy - ah / 2;
        pic_glyph(layer, g, cx - PIC_GAP - aw - 2, ay, c);
    }
    pic_head(layer, cx, cy, c, false, 0);
    if (name) {
        int y = top + 4 * PIC_GAP + 2 * PIC_GAP + 2;     // under middle C's ledger line
        if (y < cy + PIC_GAP) y = cy + PIC_GAP;
        view_text(layer, name, cx - 20, y, 40, FONT_12, c, LV_TEXT_ALIGN_CENTER);
    }
}

static void pic_note(lv_layer_t *layer, int top, int staff, uint8_t pitch, int acc, int cx, lv_color_t c,
                     const char *name)
{
    pic_note_key(layer, top, staff, 0, pitch, acc, cx, c, name);
}

static void pic_staff(lv_layer_t *layer, int x1, int x2, int top)
{
    for (int k = 0; k < 5; k++) pic_line(layer, x1, top + k * PIC_GAP, x2, top + k * PIC_GAP, COL_STAFF, 1);
}

// Note lengths: a whole, a half, a quarter, each with its beats as dots
static void pic_lengths(lv_layer_t *layer, int ox, int oy, int w)
{
    static const int beats[3] = {4, 2, 1};
    int y = oy + 44;
    for (int i = 0; i < 3; i++) {
        int cx = ox + w * (2 * i + 1) / 6;
        pic_head(layer, cx, y, COL_INK, beats[i] > 1, beats[i] == 4 ? 0 : 1);
        for (int b = 0; b < beats[i]; b++) {
            int dx = cx + (b * 2 - (beats[i] - 1)) * 7;
            view_fill(layer, dx - 4, oy + 64, dx + 4, oy + 72, COL_SKY, LV_RADIUS_CIRCLE);
        }
        char n[12];
        snprintf(n, sizeof(n), "%d", beats[i]);
        view_text(layer, n, cx - 20, oy + 74, 40, FONT_12, COL_INK, LV_TEXT_ALIGN_CENTER);
    }
}

// A dashed level line (elbows / the wrist as high as the keys)
static void pic_level(lv_layer_t *layer, int x1, int x2, int y)
{
    for (int x = x1; x < x2; x += 10) pic_line(layer, x, y, x + 5 < x2 ? x + 5 : x2, y, COL_SUN, 2);
}

// A child at the keyboard, from the side: the forearm level with the keys
static void pic_sit(lv_layer_t *layer, int ox, int oy)
{
    int hip_x = ox + 100, hip_y = oy + 64, key_y = oy + 46;
    view_fill(layer, ox + 66, hip_y + 2, ox + 126, hip_y + 7, COL_INK_OTHER, 2);              // the stool
    pic_line(layer, ox + 72, hip_y + 7, ox + 72, oy + 84, COL_INK_OTHER, 3);
    pic_line(layer, ox + 120, hip_y + 7, ox + 120, oy + 84, COL_INK_OTHER, 3);
    pic_line(layer, hip_x, hip_y, ox + 94, oy + 26, COL_INK, 6);                             // the back
    view_fill(layer, ox + 84, oy + 4, ox + 104, oy + 24, COL_INK, LV_RADIUS_CIRCLE);          // the head
    pic_line(layer, hip_x, hip_y, ox + 136, hip_y, COL_INK, 6);                               // thigh, shin
    pic_line(layer, ox + 136, hip_y, ox + 136, oy + 84, COL_INK, 6);
    pic_line(layer, ox + 95, oy + 28, ox + 112, key_y, COL_INK, 5);                          // upper arm
    pic_line(layer, ox + 112, key_y, ox + 160, key_y, COL_INK, 5);                           // forearm
    view_fill(layer, ox + 158, key_y + 2, ox + 250, key_y + 12, COL_KEY_WHITE, 2);           // the keyboard
    view_frame(layer, ox + 158, key_y + 2, ox + 250, key_y + 12, COL_INK, 1, 2);
    view_fill(layer, ox + 158, key_y + 12, ox + 250, key_y + 20, COL_INK, 2);
    pic_line(layer, ox + 204, key_y + 20, ox + 204, oy + 84, COL_INK, 3);                    // its stand
    pic_level(layer, ox + 100, ox + 270, key_y);
}

// A hand from the side: round fingers over a ball, the wrist level, a fingertip on the key
static void pic_hand(lv_layer_t *layer, int ox, int oy)
{
    int key_y = oy + 66, wrist_y = oy + 44;
    view_fill(layer, ox + 30, key_y, ox + 270, key_y + 12, COL_KEY_WHITE, 2);
    view_frame(layer, ox + 30, key_y, ox + 270, key_y + 12, COL_INK, 1, 2);
    view_frame(layer, ox + 146, oy + 42, ox + 172, key_y - 2, COL_SKY, 2, LV_RADIUS_CIRCLE);   // the ball
    // Forearm, wrist, the back of the hand up to the knuckle, the finger curving down
    static const int16_t pts[][2] = {{30, 44}, {128, 44}, {150, 38}, {172, 37}, {186, 43}, {195, 53}, {198, 64}};
    for (size_t i = 0; i + 1 < sizeof(pts) / sizeof(pts[0]); i++) {
        lv_draw_line_dsc_t d;
        lv_draw_line_dsc_init(&d);
        d.color = COL_INK;
        d.width = i == 0 ? 12 : 9;
        d.round_start = d.round_end = 1;
        d.p1.x = ox + pts[i][0];
        d.p1.y = oy + pts[i][1];
        d.p2.x = ox + pts[i + 1][0];
        d.p2.y = oy + pts[i + 1][1];
        lv_draw_line(layer, &d);
    }
    pic_level(layer, ox + 20, ox + 280, wrist_y);
}


// A quarter rest (a zigzag) or an eighth rest (a dot and a stroke) on the line at ly
static void pic_rest(lv_layer_t *layer, int cx, int ly, bool quarter)
{
    if (quarter) {
        static const int8_t z[][2] = {{-3, -14}, {3, -7}, {-3, -1}, {3, 5}, {-2, 4}, {1, 11}};
        for (size_t i = 0; i + 1 < sizeof(z) / sizeof(z[0]); i++) {
            pic_line(layer, cx + z[i][0], ly + z[i][1], cx + z[i + 1][0], ly + z[i + 1][1], COL_INK, 3);
        }
        return;
    }
    view_fill(layer, cx - 6, ly - 9, cx - 1, ly - 4, COL_INK, LV_RADIUS_CIRCLE);
    pic_line(layer, cx - 2, ly - 5, cx + 4, ly - 8, COL_INK, 2);
    pic_line(layer, cx + 4, ly - 8, cx - 1, ly + 8, COL_INK, 2);
}

// A rhythm: one line a hand, its notes and rests from the pattern (an eighth a slot),
// the syllables under them (one hand) and the beats' numbers
static void pic_rhythm(lv_layer_t *layer, const cs_step_t *s, int ox, int oy, int w)
{
    const char *lane[CS_RH_LANES];
    int len[CS_RH_LANES];
    int lanes = cs_rhythm_lanes(s, lane, len);
    int x0 = ox + (lanes == 2 ? 34 : 22), sw = (w - (x0 - ox) - 14) / (len[0] ? len[0] : 1);
    int stem = lanes == 2 ? 20 : 28, hw = 7, hh = 5;
    for (int l = 0; l < lanes; l++) {
        int ly = lanes == 2 ? oy + 34 + l * 36 : oy + 44;
        pic_line(layer, ox + (lanes == 2 ? 26 : 10), ly, ox + w - 10, ly, COL_STAFF, 1);
        if (lanes == 2) {
            view_text(layer, tr(l ? S_CO_HAND_L : S_CO_HAND_R), ox + 6, ly - 9, 16, FONT_14, COL_INK_OTHER,
                      LV_TEXT_ALIGN_CENTER);
        }
        const char *p = lane[l];
        for (int k = 0; k < len[l];) {
            int n = 1;
            while (k + n < len[l] && p[k + n] == '-') n++;      // (a note or a rest goes on)
            int cx = x0 + k * sw + hw;
            if (p[k] == 'r') {
                // Quarter rests on the beat, eighth rests otherwise
                bool quarter = n >= 2 && k % 2 == 0;
                pic_rest(layer, cx, ly, quarter);
                if (quarter && n > 2) n = 2;
                else if (!quarter) n = 1;
                k += n;
                continue;
            }
            if (p[k] != 'x') {
                k++;
                continue;
            }
            bool hollow = n >= 4;
            if (hollow) view_frame(layer, cx - hw, ly - hh, cx + hw, ly + hh, COL_INK, 2, LV_RADIUS_CIRCLE);
            else view_fill(layer, cx - hw, ly - hh, cx + hw, ly + hh, COL_INK, LV_RADIUS_CIRCLE);
            if (n < 8) pic_line(layer, cx + hw - 1, ly, cx + hw - 1, ly - stem, COL_INK, 2);
            if (n == 3) view_fill(layer, cx + hw + 3, ly - 2, cx + hw + 7, ly + 2, COL_INK, LV_RADIUS_CIRCLE);
            if (n == 1) {
                // A pair on a beat shares a beam; one alone has a flag
                bool pair_first = k % 2 == 0 && k + 1 < len[l] && p[k + 1] == 'x' &&
                                  (k + 2 >= len[l] || p[k + 2] != '-');
                bool pair_second = k % 2 == 1 && p[k - 1] == 'x' && (k + 1 >= len[l] || p[k + 1] != '-');
                if (pair_first) {
                    int cx2 = cx + sw;
                    for (int t = 0; t < 4; t++) {
                        pic_line(layer, cx + hw - 1, ly - stem + t, cx2 + hw - 1, ly - stem + t, COL_INK, 1);
                    }
                } else if (!pair_second) {
                    pic_line(layer, cx + hw - 1, ly - stem, cx + hw + 7, ly - stem + 9, COL_INK, 2);
                }
            }
            if (lanes == 1) {
                char syl[16];
                snprintf(syl, sizeof(syl), "%s%s", tr(n == 1 ? S_CO_SYL_TI : S_CO_SYL_TA), n == 3 ? "-a" : "");
                view_text(layer, syl, cx - 16, ly + 8, 32, FONT_14, COL_INK_NEXT, LV_TEXT_ALIGN_CENTER);
            }
            k += n;
        }
    }
    // The beats: 1 2 3 4 under their slots
    for (int b = 0; b * 2 < len[0]; b++) {
        char num[8];
        snprintf(num, sizeof(num), "%d", b % 4 + 1);
        view_text(layer, num, x0 + b * 2 * sw + hw - 10, oy + (lanes == 2 ? 1 : 70), 20, FONT_12, COL_STAFF,
                  LV_TEXT_ALIGN_CENTER);
    }
}

// The fingers: `seq`'s keys on a little keyboard, the finger numbers over them (where the
// thumb goes under, or a finger over it, in sun)
static void pic_fingers(lv_layer_t *layer, const cs_step_t *s, int ox, int oy, int w)
{
    int n = 0, lo = 127, hi = 0;
    while (s->seq && s->seq[n]) {
        lo = LV_MIN(lo, s->seq[n]);
        hi = LV_MAX(hi, s->seq[n]);
        n++;
    }
    if (!n) return;
    while (cs_group_of(lo)) lo--;
    while (cs_group_of(hi)) hi++;
    int whites = 0;
    for (int p = lo; p <= hi; p++) whites += cs_group_of(p) == 0;
    int kw = LV_MIN(30, (w - 20) / whites), x0 = ox + (w - kw * whites) / 2, ky = oy + 34, kh = 48;
    // The key's x: white keys in a row, black ones over their gaps
    int wx[128] = {0};
    for (int p = lo, i = 0; p <= hi; p++) {
        if (cs_group_of(p)) wx[p] = x0 + i * kw;
        else wx[p] = x0 + i++ * kw + kw / 2;
    }
    bool up = s->seq[n - 1] >= s->seq[0];
    for (int p = lo; p <= hi; p++) {
        if (cs_group_of(p)) continue;
        bool in = false;
        for (int i = 0; i < n; i++) in |= s->seq[i] == p;
        view_fill(layer, wx[p] - kw / 2 + 1, ky, wx[p] + kw / 2 - 1, ky + kh, in ? COL_SKY : COL_KEY_WHITE, 2);
        view_frame(layer, wx[p] - kw / 2 + 1, ky, wx[p] + kw / 2 - 1, ky + kh, COL_INK, 1, 2);
    }
    for (int p = lo; p <= hi; p++) {
        if (!cs_group_of(p)) continue;
        bool in = false;
        for (int i = 0; i < n; i++) in |= s->seq[i] == p;
        view_fill(layer, wx[p] - kw / 3, ky, wx[p] + kw / 3, ky + kh * 6 / 10, in ? COL_SKY : COL_INK, 2);
    }
    for (int i = 0; i < n && s->fingers; i++) {
        int f = s->fingers[i], prev = i ? s->fingers[i - 1] : f;
        bool cross = i && (up ? f < prev : f > prev);
        int cx = wx[s->seq[i]];
        view_fill(layer, cx - 9, oy + 8, cx + 9, oy + 26, cross ? COL_SUN : COL_INK_NEXT, LV_RADIUS_CIRCLE);
        char t[4];
        snprintf(t, sizeof(t), "%d", f);
        view_text(layer, t, cx - 9, oy + 9, 18, FONT_12, COL_PAPER, LV_TEXT_ALIGN_CENTER);
    }
}

// A key signature after the clef: its sharps (F, C) or flats (B, E) where the treble staff
// writes them; returns the x after it
static int pic_key_sig(lv_layer_t *layer, int top, int x, int8_t fifths)
{
    static const uint8_t sharps[] = {77, 72}, flats[] = {71, 76};
    int n = fifths < 0 ? -fifths : fifths;
    for (int i = 0; i < n && i < 2; i++) {
        uint8_t pitch = fifths > 0 ? sharps[i] : flats[i];
        int cy = top + 4 * PIC_GAP - notation_place(pitch, STAFF_TREBLE, 0, SONG_ACC_NONE).step * PIC_GAP / 2;
        const lv_image_dsc_t *g = fifths > 0 ? &glyph_sharp_big : &glyph_flat_big;
        int ah = g->header.h * PIC_GAP / 20, aw = g->header.w * PIC_GAP / 20;
        pic_glyph(layer, g, x, fifths < 0 ? cy - ah + PIC_GAP / 2 + 1 : cy - ah / 2, COL_INK);
        x += aw + 3;
    }
    return x + 6;
}

static void pic_draw(lv_event_t *e)
{
    const cs_step_t *s = cs_step(&s_run);
    if (!s || !s->pic) return;
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t a;
    lv_obj_get_coords(lv_event_get_target(e), &a);
    int ox = a.x1, oy = a.y1, w = lv_area_get_width(&a);
    view_fill(layer, ox, oy, a.x2, a.y2, COL_PAPER, 8);
    if (s->pic == CS_PIC_LENGTHS) {
        pic_lengths(layer, ox, oy, w);
        return;
    }
    if (s->pic == CS_PIC_SIT || s->pic == CS_PIC_HAND) {
        if (s->pic == CS_PIC_SIT) pic_sit(layer, ox, oy);
        else pic_hand(layer, ox, oy);
        return;
    }
    if (s->pic == CS_PIC_RHYTHM) {
        pic_rhythm(layer, s, ox, oy, w);
        return;
    }
    if (s->pic == CS_PIC_FINGERS) {
        pic_fingers(layer, s, ox, oy, w);
        return;
    }
    int top = oy + 18, x1 = ox + 10, x2 = a.x2 - 10;
    pic_staff(layer, x1, x2, top);
    int staff = s->pic == CS_PIC_BASS ? STAFF_BASS : STAFF_TREBLE, nx = x1 + 12;
    if (s->pic == CS_PIC_TREBLE || s->pic == CS_PIC_ACC || s->pic == CS_PIC_KEY || s->pic == CS_PIC_CHORDS) {
        pic_glyph(layer, &glyph_treble_big, x1 + 4, top - 10 * PIC_GAP / 6 - 4 * PIC_GAP / 10, COL_INK);
        nx = x1 + 44;
    } else if (s->pic == CS_PIC_BASS) {
        pic_glyph(layer, &glyph_bass_big, x1 + 4 + PIC_GAP * 2 / 10, top - PIC_GAP / 5, COL_INK);
        nx = x1 + 44;
    }
    if (s->pic == CS_PIC_ACC) {
        // One key, two names: C# and Db
        char n[16];
        int cx = nx + (x2 - nx) / 3;
        snprintf(n, sizeof(n), "%s", theme_note_letter(1));
        pic_note(layer, top, STAFF_TREBLE, 61, 1, cx, COL_INK_OTHER, n);
        flat_name(61, n, sizeof(n));
        pic_note(layer, top, STAFF_TREBLE, 61, -1, nx + 2 * (x2 - nx) / 3, COL_INK_OTHER, n);
        return;
    }
    // Names under the notes on pages (a task reads them from the staff)
    bool page = s->kind == CS_PAGE;
    if (s->pic == CS_PIC_CHORDS) {
        int chords = cs_chord_count(s);
        for (int c = 0; c < chords; c++) {
            uint8_t keys[CS_CHORD_MAX];
            int k = cs_chord_keys(s, c, keys);
            int cx = nx + (x2 - nx) * (2 * c + 1) / (2 * chords);
            for (int i = 0; i < k; i++) {
                pic_note(layer, top, STAFF_TREBLE, keys[i], 0, cx, COL_INK_NEXT,
                         page && i == 0 ? theme_note_letter(keys[0] % 12) : NULL);
            }
        }
        return;
    }
    int8_t fifths = s->pic == CS_PIC_KEY ? s->key_fifths : 0;
    if (fifths) nx = pic_key_sig(layer, top, nx, fifths);
    int n = 0;
    while (s->seq && s->seq[n]) n++;
    bool named = s->pic != CS_PIC_STAFF && page;
    for (int i = 0; i < n; i++) {
        int cx = nx + (x2 - nx) * (2 * i + 1) / (2 * n);
        uint8_t p = s->seq[i];
        // Notes on the lines and in the spaces apart (no clef: no names); a task: the notes
        // played so far in teal
        lv_color_t c = s->pic == CS_PIC_STAFF ? (notation_place(p, STAFF_TREBLE, 0, SONG_ACC_NONE).step % 2
                                                     ? COL_INK_DONE
                                                     : COL_INK_NEXT)
                       : !page && i < s_run.seq_pos ? COL_INK_DONE
                       : !page                      ? COL_INK
                                                    : COL_INK_NEXT;
        char nm[16] = "";
        if (named && fifths < 0 && cs_group_of(p)) flat_name(p, nm, sizeof(nm));      // (B♭, not A♯)
        else if (named) snprintf(nm, sizeof(nm), "%s", theme_note_letter(p % 12));
        pic_note_key(layer, top, staff, fifths, p, 0, cx, c, named ? nm : NULL);
    }
}

// --------------------------------------------------------------------------- ticks and holds

// The beats: one big circle flashing on every tick (CS_BEAT); a circle a beat to hold,
// filled as the key is held (CS_HOLD)
// CS_RHYTHM: a cell an eighth, a row a hand: the notes' syllables, the rests dim
static void rhythm_cells(const cs_step_t *s)
{
    const char *lane[CS_RH_LANES];
    int len[CS_RH_LANES];
    int lanes = cs_rhythm_lanes(s, lane, len);
    lv_obj_set_layout(s_beats, LV_LAYOUT_NONE);
    lv_obj_remove_flag(s_beats, LV_OBJ_FLAG_HIDDEN);
    int cw = 300 / (len[0] ? len[0] : 1), ch = lanes == 2 ? 20 : 30;
    for (int l = 0; l < lanes; l++) {
        const char *p = lane[l];
        for (int k = 0; k < len[l]; k++) {
            int n = 1;
            while (p[k] == 'x' && k + n < len[l] && p[k + n] == '-') n++;
            int at = k;
            while (at > 0 && p[at] == '-') at--;           // a rest goes on: a rest
            bool rest = p[at] == 'r';
            lv_obj_t *c = theme_rect(s_beats, k * cw + 1, lanes == 2 ? l * 23 : 6, cw - 3, ch,
                                     rest ? COL_BG : COL_SURFACE2, 5);
            lv_obj_set_style_border_color(c, COL_LINE, 0);
            lv_obj_set_style_border_width(c, rest ? 1 : 0, 0);
            const char *t = "";
            char syl[16];
            if (p[k] == 'x') {
                snprintf(syl, sizeof(syl), "%s%s", tr(n == 1 ? S_CO_SYL_TI : S_CO_SYL_TA), n == 3 ? "-a" : "");
                t = syl;
            } else if (p[k] == 'r') {
                t = "\xE2\x80\x94";                       // an em dash: silence
            }
            lv_obj_center(theme_label(c, FONT_12, p[k] == 'r' ? COL_DIM : COL_TEXT, t));
        }
    }
}

static void beats_show(const cs_step_t *s)
{
    lv_obj_clean(s_beats);
    lv_obj_set_flex_flow(s_beats, LV_FLEX_FLOW_ROW);
    if (s->kind == CS_RHYTHM) {
        rhythm_cells(s);
        return;
    }
    if (s->kind == CS_EVEN) {
        // One bar a press, as high as it was loud
        lv_obj_remove_flag(s_beats, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_flex_align(s_beats, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
        for (int i = 0; i < s->count; i++) {
            lv_obj_t *b = theme_rect(s_beats, 0, 0, 18, 4, COL_LINE, 3);
            lv_obj_set_style_border_width(b, 0, 0);
        }
        return;
    }
    lv_obj_set_flex_align(s_beats, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    int n = s->kind == CS_BEAT ? 1 : s->kind == CS_HOLD ? s->arg : 0;
    if (!n) {
        lv_obj_add_flag(s_beats, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_remove_flag(s_beats, LV_OBJ_FLAG_HIDDEN);
    int d = s->kind == CS_BEAT ? 40 : 28;
    for (int i = 0; i < n; i++) {
        lv_obj_t *c = theme_rect(s_beats, 0, 0, d, d, COL_SURFACE2, LV_RADIUS_CIRCLE);
        lv_obj_set_style_border_color(c, COL_LINE, 0);
        lv_obj_set_style_border_width(c, 2, 0);
        char num[12];
        snprintf(num, sizeof(num), "%d", i + 1);
        if (s->kind == CS_HOLD) lv_obj_center(theme_label(c, FONT_12, COL_TEXT, num));
    }
}

static void feedback(const char *text, lv_color_t bg);

// The cells as now: the slot sounding framed, this pass's taps teal
static void rhythm_paint(const cs_step_t *s, int slot)
{
    const char *lane[CS_RH_LANES];
    int len[CS_RH_LANES];
    int lanes = cs_rhythm_lanes(s, lane, len);
    for (int l = 0; l < lanes; l++) {
        for (int k = 0; k < len[l]; k++) {
            lv_obj_t *c = lv_obj_get_child(s_beats, l * len[0] + k);
            if (!c) continue;
            bool now_here = slot >= 0 && slot % len[l] == k;
            bool hit = (s_rh_hits[l] >> k) & 1;
            int at = k;
            while (at > 0 && lane[l][at] == '-') at--;
            bool rest = lane[l][at] == 'r';
            theme_set_color(c, hit ? COL_TEAL : rest ? COL_BG : COL_SURFACE2);
            lv_obj_set_style_border_color(c, now_here ? COL_SUN : COL_LINE, 0);
            lv_obj_set_style_border_width(c, now_here ? 2 : rest ? 1 : 0, 0);
        }
    }
}

// The ticks; the bar to listen to played (high notes the right hand, low the left); then
// the taps shown pass by pass
static void rhythm_frame(const cs_step_t *s, uint32_t now)
{
    int k = cs_beat_index(&s_run, now);
    if (k >= 0 && k != s_tick) {
        s_tick = k;
        synth_sfx(SFX_TICK);
    }
    const char *lane[CS_RH_LANES];
    int len[CS_RH_LANES];
    int lanes = cs_rhythm_lanes(s, lane, len);
    for (int l = 0; l < lanes; l++) {
        if (s_demo_on[l] && (int32_t)(now - s_demo_off[l]) >= 0) {
            midi_post(0x80, s_demo_on[l], 0);
            s_demo_on[l] = 0;
        }
    }
    int32_t since = (int32_t)(now - s_run.beat_t0);
    int demo = since < 0 ? -1 : since / CS_SLOT_MS;
    int slot = cs_rhythm_slot(&s_run, now);
    if (slot < 0 && demo >= 0 && demo != s_demo_slot && demo < len[0]) {
        s_demo_slot = demo;
        for (int l = 0; l < lanes; l++) {
            if (lane[l][demo] != 'x') continue;
            int n = 1;
            while (demo + n < len[l] && lane[l][demo + n] == '-') n++;
            if (s_demo_on[l]) midi_post(0x80, s_demo_on[l], 0);
            s_demo_on[l] = l ? 48 : 72;
            s_demo_off[l] = now + (uint32_t)n * CS_SLOT_MS - 60;
            midi_post(0x90, s_demo_on[l], 80);
        }
    }
    if (slot >= 0 && !s_turn_said) {
        s_turn_said = true;
        feedback(tr(S_CO_YOUR_TURN), COL_SKY);
    }
    int shown = slot >= 0 ? slot : demo >= 0 && demo < len[0] ? demo : -1;
    int pass = slot >= 0 ? slot / len[0] : -1;
    if (pass != s_rh_pass) {
        s_rh_pass = pass;
        memset(s_rh_hits, 0, sizeof(s_rh_hits));
    }
    if (shown != s_rh_slot) {
        s_rh_slot = shown;
        rhythm_paint(s, shown);
    }
}

// A tap on a note's slot: its cell lit for this pass
static void rhythm_tapped(const cs_step_t *s, uint8_t pitch)
{
    const char *lane[CS_RH_LANES];
    int len[CS_RH_LANES];
    int lanes = cs_rhythm_lanes(s, lane, len);
    int l = lanes == 2 && pitch < 60 ? 1 : 0;
    int k = s_run.rh_hit[l];
    if (k < 0 || len[l] <= 0 || k / len[l] != s_rh_pass) return;
    s_rh_hits[l] |= (uint16_t)(1u << (k % len[l]));
    rhythm_paint(s, s_rh_slot);
}

static void beats_frame(uint32_t now)
{
    const cs_step_t *s = cs_step(&s_run);
    if (!s || !s_beats) return;
    if (s->kind == CS_BEAT) {
        int k = cs_beat_index(&s_run, now);
        if (k >= 0 && k != s_tick) {
            s_tick = k;
            synth_sfx(SFX_TICK);
            s_flash_ms = now | 1;
        }
        bool lit = s_flash_ms && now - s_flash_ms < FLASH_MS;
        if (!lit) s_flash_ms = 0;
        lv_obj_t *c = lv_obj_get_child(s_beats, 0);
        if (c) theme_set_color(c, lit ? COL_SUN : COL_SURFACE2);
    } else if (s->kind == CS_RHYTHM) {
        rhythm_frame(s, now);
    } else if (s->kind == CS_HOLD) {
        // A tick on every beat held (not past the note's time), the circles filled so far
        uint32_t held = s_run.holding ? now - s_run.hold_ms : 0;
        uint32_t want = cs_hold_want_ms(&s_run);
        int beats = (int)(held / CS_BEAT_MS);
        if (s_run.holding && beats > s_tick && held <= want + cs_hold_tolerance(want)) synth_sfx(SFX_TICK);
        s_tick = s_run.holding ? beats : 0;
        for (int i = 0; i < s->arg; i++) {
            lv_obj_t *c = lv_obj_get_child(s_beats, i);
            bool full = s_run.holding && (uint32_t)i * CS_BEAT_MS < held;
            if (c) theme_set_color(c, full ? (beats > s->arg ? COL_CORAL : COL_TEAL) : COL_SURFACE2);
        }
    }
}

// CS_EVEN: the bars of this run (or the uneven one just missed, in red)
static void even_bars(const cs_step_t *s)
{
    if (s->kind != CS_EVEN || !s_beats) return;
    int shown = s_even_missed ? s->count : s_run.done;
    for (int i = 0; i < s->count; i++) {
        lv_obj_t *b = lv_obj_get_child(s_beats, i);
        if (!b) continue;
        bool on = i < shown;
        lv_obj_set_height(b, on ? 4 + s_run.vel[i] * 36 / 127 : 4);
        theme_set_color(b, !on ? COL_LINE : s_even_missed ? COL_CORAL : COL_TEAL);
    }
}

// --------------------------------------------------------------------------- handing over

// Over to Beetles or a song; the result comes back to create()
static void hand_over(void)
{
    const cs_step_t *s = cs_step(&s_run);
    if (!s) return;
    g_gui.course_result = false;
    g_gui.course_pct = 0;
    g_gui.course_passed = false;
    if (s->kind == CS_BEETLES) {
        g_gui.course_handoff = CO_HANDOFF_BEETLES;
        g_gui.course_level = s->arg;
        gui_show(SCR_BEETLES);
    } else if (s->kind == CS_SONG) {
        int idx = library_find(s->song);
        if (idx < 0 || !gui_select_song(idx)) {
            gui_toast(s->song);                         // (a built-in song: never)
            return;
        }
        g_gui.course_handoff = CO_HANDOFF_SONG;
        gui_start_mode(s->arg == 2 ? PRACTICE_TRAIN : PRACTICE_FOLLOW);
    }
}

static void go_clicked(lv_event_t *e)
{
    hand_over();
}

// The name or the hand-over asked, in the chip; the button under it
static void show_chip(const cs_step_t *s)
{
    char t[64];
    t[0] = '\0';
    if (s->kind == CS_NAME) {
        if (s_run.asked_flat && cs_group_of(s_run.asked)) flat_name(s_run.asked, t, sizeof(t));
        else snprintf(t, sizeof(t), "%s", theme_note_letter(s_run.asked));
    } else if (s->kind == CS_BEETLES) {
        snprintf(t, sizeof(t), tr(S_CO_BEETLES_LEVEL), s->arg + 1);
    } else if (s->kind == CS_SONG) {
        int idx = library_find(s->song);
        snprintf(t, sizeof(t), "%s", idx >= 0 ? library_get(idx)->title : s->song);
    }
    bool hand = s->kind == CS_BEETLES || s->kind == CS_SONG;
    if (!t[0]) {
        lv_obj_add_flag(s_asked, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_t *l = lv_obj_get_child(s_asked, 0);
        lv_obj_set_style_text_font(l, hand ? FONT_16 : FONT_20, 0);
        theme_set_text(l, t);
        int w = view_text_width(t, hand ? FONT_16 : FONT_20) + 40;
        lv_obj_set_size(s_asked, LV_CLAMP(100, w, 300), hand ? 30 : 46);
        lv_obj_align(s_asked, LV_ALIGN_TOP_MID, 0, hand ? 60 : 66);
        lv_obj_remove_flag(s_asked, LV_OBJ_FLAG_HIDDEN);
    }
    if (hand) {
        lv_obj_remove_flag(s_go, LV_OBJ_FLAG_HIDDEN);
        lv_group_focus_obj(s_go);
    } else {
        lv_obj_add_flag(s_go, LV_OBJ_FLAG_HIDDEN);
    }
}

// The page or the task as it is now: its text, the name asked, the dots, the buttons
static void show_step(void)
{
    const cs_step_t *s = cs_step(&s_run);
    if (!s || !s_text) return;
    s_shown_step = s_run.step;
    char buf[320];
    co_text(s->text, buf, sizeof(buf));
    theme_set_text(s_text, buf);
    bool page = s->kind == CS_PAGE || s->kind == CS_MEET;
    bool hand = s->kind == CS_BEETLES || s->kind == CS_SONG;
    theme_set_text_color(s_text, page ? COL_TEXT : COL_COURSE);
    theme_set_text(s_bottom.right, s->kind == CS_MEET ? tr(S_CO_MEET_GO) : page ? tr(S_CO_GO_ON) : "");
    // A picture: the text above it, smaller
    lv_obj_set_style_text_font(s_text, s->pic || hand ? FONT_14 : FONT_16, 0);
    show_legend(s);
    show_chip(s);
    if (s->pic) {
        lv_obj_set_height(s_pic, page ? PIC_H : PIC_H - 14);       // (a task: its dots under it)
        lv_obj_remove_flag(s_pic, LV_OBJ_FLAG_HIDDEN);
        lv_obj_invalidate(s_pic);
    } else {
        lv_obj_add_flag(s_pic, LV_OBJ_FLAG_HIDDEN);
    }
    if (s_shown_step_beats != s_run.step) {
        s_shown_step_beats = s_run.step;
        s_tick = -1;
        s_rh_slot = -2;
        s_rh_pass = -1;
        s_demo_slot = -1;
        s_turn_said = false;
        memset(s_rh_hits, 0, sizeof(s_rh_hits));
        beats_show(s);
        if (s->kind == CS_RHYTHM) feedback(tr(S_CO_LISTEN), COL_SURFACE2);
    }
    even_bars(s);
    // Found by feel: the key strip covered
    if (s_blind) {
        if (s->blind) lv_obj_remove_flag(s_blind, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(s_blind, LV_OBJ_FLAG_HIDDEN);
    }
    if (s->kind == CS_EAR) {
        lv_obj_remove_flag(s_ear_row, LV_OBJ_FLAG_HIDDEN);
        lv_group_focus_obj(lv_obj_get_child(s_ear_row, 1));   // "again": the center button replays
    } else {
        lv_obj_add_flag(s_ear_row, LV_OBJ_FLAG_HIDDEN);
    }

    // One dot per right answer the task needs, filled as they come (under a picture)
    lv_obj_set_y(s_dots, s->pic ? PIC_Y + PIC_H - 10 : 124);
    lv_obj_clean(s_dots);
    if (!page && !hand && s->kind != CS_EVEN) {
        for (int i = 0; i < s->count; i++) {
            theme_rect(s_dots, 0, 0, 10, 10, i < s_run.done ? COL_TEAL : COL_LINE, LV_RADIUS_CIRCLE);
        }
    }
    // Lesson n · step m / all
    char info[24];
    snprintf(info, sizeof(info), "%d / %d", s_run.step + 1, cs_lesson(s_run.lesson)->n_steps);
    status_bar_set_info(&s_bar, info);
    update_keys();
}

static void lesson_done(void);

static void after(cs_verdict_t v)
{
    switch (v) {
    case CS_RIGHT:
        s_hint = false;
        s_even_missed = false;
        // (tapping along: the dots say it, a word on every tick would flicker)
        if (cs_step(&s_run) && cs_step(&s_run)->kind != CS_BEAT) feedback(tr(S_CO_RIGHT), COL_TEAL);
        break;
    case CS_MISSED:
        feedback(tr(S_CO_MISSED), COL_SUN);
        break;
    case CS_ON_REST:
        feedback(tr(S_CO_ON_REST), COL_CORAL);
        break;
    case CS_LET_GO:
        s_hint = true;
        feedback(tr(S_CO_LET_GO), COL_SUN);
        break;
    case CS_SPREAD:
        feedback(tr(S_CO_SPREAD), COL_SUN);
        break;
    case CS_WRONG: {
        s_hint = true;
        const cs_step_t *s = cs_step(&s_run);
        int kind = s ? s->kind : CS_PAGE;
        feedback(tr(kind == CS_BEAT || kind == CS_RHYTHM ? S_CO_OFF_BEAT : kind == CS_BEETLES || kind == CS_SONG ? S_CO_NOT_YET
                                                                                           : S_CO_WRONG),
                 kind == CS_BEETLES || kind == CS_SONG ? COL_SUN : COL_CORAL);
        break;
    }
    case CS_SHORT:
        feedback(tr(S_CO_TOO_SHORT), COL_SUN);
        break;
    case CS_LONG:
        feedback(tr(S_CO_TOO_LONG), COL_CORAL);
        break;
    case CS_UNEVEN:
        feedback(tr(S_CO_UNEVEN), COL_SUN);
        break;
    case CS_SMUDGE:
        s_hint = true;
        feedback(tr(S_CO_SMUDGE), COL_CORAL);
        break;
    case CS_UNEVEN_LOUD:
        s_even_missed = true;
        feedback(tr(S_CO_UNEVEN_LOUD), COL_SUN);
        show_step();
        return;
    case CS_STEP_DONE:
        s_hint = false;
        s_even_missed = false;
        if (!s_paging && cs_step(&s_run) && cs_step(&s_run)->kind != CS_PAGE) feedback(tr(S_CO_RIGHT), COL_TEAL);
        break;
    case CS_LESSON_DONE:
        lesson_done();
        return;
    default:
        return;
    }
    show_step();
    const cs_step_t *s = cs_step(&s_run);
    if (s && s->kind == CS_EAR && (v == CS_RIGHT || v == CS_STEP_DONE)) ear_play();
}

// A page read (a tap, a key, Enter): on
static void go_on(void)
{
    s_paging = true;
    after(cs_next(&s_run, gui_now_ms()));
    s_paging = false;
}

static void page_clicked(lv_event_t *e)
{
    if (s_state == ST_LESSON) go_on();
}

static void lower_clicked(lv_event_t *e)
{
    after(cs_answer(&s_run, false, gui_now_ms()));
}

static void higher_clicked(lv_event_t *e)
{
    after(cs_answer(&s_run, true, gui_now_ms()));
}

static void again_clicked(lv_event_t *e)
{
    ear_play();
}

// The status bar's note: the next sound (its name for a moment)
static void instr_clicked(lv_event_t *e)
{
    gui_toast(theme_patch_name(run_sound_step(1)));   // (the new one: g_state follows a moment later)
}

// Settings; their Back comes to the course map (this lesson starts again from there)
static void settings_clicked(lv_event_t *e)
{
    g_gui.settings_return = SCR_COURSE;
    gui_show(SCR_SETTINGS);
}

static void bar_clicked(lv_event_t *e)
{
    show_map();
}

static lv_obj_t *ear_button(lv_obj_t *row, const char *text, lv_color_t bg, lv_event_cb_t cb)
{
    lv_obj_t *b = theme_button(row, bg);
    lv_obj_set_size(b, 96, 34);
    lv_obj_center(theme_label(b, FONT_14, COL_TEXT, text));
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    return b;
}

static void build_lesson(void)
{
    clean();
    char title[64], full[80];
    co_text(cs_lesson(s_run.lesson)->title, title, sizeof(title));
    snprintf(full, sizeof(full), tr(S_CO_LESSON_N), s_run.lesson + 1);
    strlcat(full, " \xC2\xB7 ", sizeof(full));           // " · "
    strlcat(full, title, sizeof(full));
    status_bar_create(&s_bar, s_scr, tr(S_MODE_COURSE), COL_COURSE, full);
    lv_obj_add_flag(s_bar.bar, LV_OBJ_FLAG_CLICKABLE);    // a tap on the bar: back to the map
    lv_obj_add_event_cb(s_bar.bar, bar_clicked, LV_EVENT_CLICKED, NULL);
    // The sound and Settings, as in the other modes (their own taps, not the bar's)
    status_bar_focusable(status_bar_add_icon(&s_bar, LV_SYMBOL_AUDIO, COL_TEXT, instr_clicked));
    status_bar_focusable(status_bar_add_icon(&s_bar, LV_SYMBOL_SETTINGS, COL_DIM, settings_clicked));

    // The page: tapping it goes on (pages only)
    lv_obj_t *area = theme_box(s_scr);
    lv_obj_set_pos(area, 0, STATUS_H);
    lv_obj_set_size(area, 320, STRIP_Y - STATUS_H);
    lv_obj_add_flag(area, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(area, page_clicked, LV_EVENT_CLICKED, NULL);
    s_text = theme_label(area, FONT_16, COL_TEXT, "");
    lv_obj_set_pos(s_text, 12, 8);
    lv_obj_set_width(s_text, 296);
    lv_label_set_long_mode(s_text, LV_LABEL_LONG_WRAP);

    // The name asked, big
    s_asked = theme_rect(area, 110, 66, 100, 46, COL_COURSE, 12);
    lv_obj_center(theme_label(s_asked, FONT_20, COL_BG, ""));
    lv_obj_add_flag(s_asked, LV_OBJ_FLAG_HIDDEN);
    // Higher / lower: lower left, again, higher right (the arrows do the same)
    s_ear_row = theme_box(area);
    lv_obj_set_size(s_ear_row, 320, 40);
    lv_obj_set_pos(s_ear_row, 0, 70);
    lv_obj_set_flex_flow(s_ear_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(s_ear_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(s_ear_row, 8, 0);
    char t[32];
    snprintf(t, sizeof(t), LV_SYMBOL_DOWN " %s", tr(S_CO_LOWER));
    ear_button(s_ear_row, t, COL_SURFACE2, lower_clicked);
    ear_button(s_ear_row, LV_SYMBOL_REFRESH, COL_SURFACE2, again_clicked);
    snprintf(t, sizeof(t), "%s " LV_SYMBOL_UP, tr(S_CO_HIGHER));
    ear_button(s_ear_row, t, COL_SURFACE2, higher_clicked);
    lv_obj_set_width(lv_obj_get_child(s_ear_row, 1), 50);
    lv_obj_add_flag(s_ear_row, LV_OBJ_FLAG_HIDDEN);

    // A note met: what the lit keys are
    s_legend = theme_box(area);
    lv_obj_set_size(s_legend, 296, 80);
    lv_obj_set_pos(s_legend, 12, 48);
    lv_obj_set_flex_flow(s_legend, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s_legend, 2, 0);
    lv_obj_add_flag(s_legend, LV_OBJ_FLAG_HIDDEN);

    // A page's picture (under its text)
    s_pic = theme_box(area);
    lv_obj_set_pos(s_pic, 10, PIC_Y);
    lv_obj_set_size(s_pic, 300, PIC_H);
    lv_obj_add_event_cb(s_pic, pic_draw, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_flag(s_pic, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_pic, LV_OBJ_FLAG_EVENT_BUBBLE);       // a tap on it: on, as on the page
    // Beetles / a song: go
    s_go = theme_button(area, COL_TEAL);
    lv_obj_set_size(s_go, 150, 32);
    lv_obj_align(s_go, LV_ALIGN_TOP_MID, 0, 96);
    char go[48];
    snprintf(go, sizeof(go), LV_SYMBOL_PLAY "  %s", tr(S_CO_GO));
    lv_obj_center(theme_label(s_go, FONT_16, COL_BG, go));
    lv_obj_add_event_cb(s_go, go_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_add_flag(s_go, LV_OBJ_FLAG_HIDDEN);
    // The beats
    s_beats = theme_box(area);
    lv_obj_set_size(s_beats, 300, 44);
    lv_obj_set_pos(s_beats, 10, 70);
    lv_obj_set_flex_flow(s_beats, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(s_beats, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(s_beats, 10, 0);
    lv_obj_add_flag(s_beats, LV_OBJ_FLAG_HIDDEN);
    s_shown_step_beats = -1;

    s_dots = theme_box(area);
    lv_obj_set_size(s_dots, 300, 12);
    lv_obj_set_pos(s_dots, 10, 124);                   // (under the name asked or the buttons)
    lv_obj_set_flex_flow(s_dots, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(s_dots, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(s_dots, 5, 0);

    keystrip_create(&s_keys, s_scr);
    if (cs_lesson(s_run.lesson)->exact_keys) keystrip_set_low(&s_keys, UU_KEYBOARD_LO);   // the shift undone
    s_blind = theme_rect(s_scr, 0, STRIP_Y, 320, STRIP_H, COL_SURFACE, 0);
    char feel[48];
    snprintf(feel, sizeof(feel), LV_SYMBOL_EYE_CLOSE "  %s", tr(S_CO_FEEL));
    lv_obj_center(theme_label(s_blind, FONT_14, COL_DIM, feel));
    lv_obj_add_flag(s_blind, LV_OBJ_FLAG_HIDDEN);
    bottom_bar_create(&s_bottom, s_scr);
    s_feedback = theme_rect(s_scr, 60, STRIP_Y - 30, 200, 24, COL_TEAL, 12);
    lv_obj_center(theme_label(s_feedback, FONT_14, COL_BG, ""));
    lv_obj_add_flag(s_feedback, LV_OBJ_FLAG_HIDDEN);
}

static void start_lesson(int lesson)
{
    memset(s_down, 0, sizeof(s_down));
    memset(s_wrong, 0, sizeof(s_wrong));
    s_hint = false;
    s_even_missed = false;
    s_ear_ms = 0;
    s_ear_phase = 0;
    s_shown_step = -1;
    cs_start(&s_run, lesson, esp_random(), gui_now_ms());
    build_lesson();
    if (cs_lesson(lesson)->exact_keys) {
        // First the keyboard's shift: its leftmost white key
        s_state = ST_GATE;
        run_gate_begin(&s_gate, NULL);                  // (the lesson's text asks for it)
        theme_set_text(s_text, tr(S_PRESS_LEFTMOST));
        theme_set_text_color(s_text, COL_COURSE);
        update_keys();
        return;
    }
    s_state = ST_LESSON;
    show_step();
}

// --------------------------------------------------------------------------- lesson done

static void next_clicked(lv_event_t *e)
{
    int next = s_run.lesson + 1;
    if (next < cs_lesson_count()) start_lesson(next);
    else show_map();
}

static void done_map_clicked(lv_event_t *e)
{
    show_map();
}

static void lesson_done(void)
{
    s_state = ST_DONE;
    library_learner_t *l = learner();
    if (l->lessons_done <= s_run.lesson) {
        l->lessons_done = (uint8_t)(s_run.lesson + 1);
        library_course_save();
    }
    clean();
    g_state.key_offset = 0;
    synth_sfx(SFX_CATCH);
    mascot_create(s_scr, 136, 30, 48);
    lv_obj_t *t = theme_label(s_scr, FONT_20, COL_TEAL, tr(S_CO_DONE));
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 96);
    char title[64];
    co_text(cs_lesson(s_run.lesson)->title, title, sizeof(title));
    lv_obj_align(theme_label(s_scr, FONT_14, COL_DIM, title), LV_ALIGN_TOP_MID, 0, 126);

    bool more = s_run.lesson + 1 < cs_lesson_count();
    lv_obj_t *map = theme_button(s_scr, COL_SURFACE2);
    lv_obj_set_size(map, more ? 120 : 200, 40);
    lv_obj_align(map, more ? LV_ALIGN_BOTTOM_LEFT : LV_ALIGN_BOTTOM_MID, more ? 20 : 0, -20);
    lv_obj_center(theme_label(map, FONT_14, COL_TEXT, LV_SYMBOL_LIST));
    lv_obj_add_event_cb(map, done_map_clicked, LV_EVENT_CLICKED, NULL);
    if (more) {
        lv_obj_t *next = theme_button(s_scr, COL_TEAL);
        lv_obj_set_size(next, 160, 40);
        lv_obj_align(next, LV_ALIGN_BOTTOM_RIGHT, -20, -20);
        lv_obj_center(theme_label(next, FONT_14, COL_BG, tr(S_CO_NEXT)));
        lv_obj_add_event_cb(next, next_clicked, LV_EVENT_CLICKED, NULL);
        lv_group_focus_obj(next);
    }
}

// --------------------------------------------------------------------------- screen

// Back from Beetles or a song: the lesson where it was, on if it went well there
static void come_back(void)
{
    bool had = g_gui.course_result;
    g_gui.course_handoff = CO_HANDOFF_NONE;
    g_gui.course_result = false;
    memset(s_down, 0, sizeof(s_down));
    memset(s_wrong, 0, sizeof(s_wrong));
    s_hint = false;
    s_shown_step = -1;
    build_lesson();
    s_state = ST_LESSON;
    cs_verdict_t v = had ? cs_result(&s_run, g_gui.course_pct, g_gui.course_passed, gui_now_ms()) : CS_IGNORED;
    if (v == CS_STEP_DONE || v == CS_LESSON_DONE || v == CS_WRONG) after(v);
    else show_step();
}

// Nobody named yet: who's playing (a new player) first, then back here
static void ask_who(void *arg)
{
    g_gui.who_next = SCR_COURSE;
    gui_show(SCR_WHO);
}

static void create(lv_obj_t *scr)
{
    s_scr = scr;
    bool named = learner()->name[0] != '\0';
    if (g_gui.course_handoff != CO_HANDOFF_NONE && named && cs_step(&s_run)) {
        come_back();
        return;
    }
    g_gui.course_handoff = CO_HANDOFF_NONE;
    // Straight to the player's map
    show_map();
    if (!named) lv_async_call(ask_who, NULL);
}

static void midi(uint8_t status, uint8_t d1, uint8_t d2, uint32_t t)
{
    uint8_t type = status & 0xF0;
    d1 &= 0x7F;
    if (type == 0x80 || (type == 0x90 && d2 == 0)) {
        s_down[d1] = s_wrong[d1] = false;
        if (s_state == ST_LESSON) {
            cs_verdict_t v = cs_release(&s_run, d1, gui_now_ms());
            if (v != CS_IGNORED) after(v);
        }
        update_keys();
        return;
    }
    if (type != 0x90) return;
    if (s_state == ST_GATE) {
        if (run_gate_note(&s_gate, d1) == RUN_GATE_WRONG) {
            theme_set_text_color(s_text, COL_CORAL);    // another key: that one, please
            return;
        }
        s_state = ST_LESSON;
        show_step();
        return;
    }
    if (s_state == ST_DONE) {
        next_clicked(NULL);
        return;
    }
    if (s_state != ST_LESSON) return;
    if (cs_lesson(s_run.lesson)->exact_keys) g_state.key_offset = uu_offset_follow(g_state.key_offset, d1);
    const cs_step_t *s = cs_step(&s_run);
    if (s && s->kind == CS_PAGE) {
        go_on();
        return;
    }
    s_down[d1] = true;
    if (s && s->kind == CS_MEET) {
        cs_verdict_t v = cs_key(&s_run, d1, gui_now_ms());
        if (v == CS_IGNORED) {
            // Another key: its name, to explore
            char name[24], t[40];
            key_name(d1, name, sizeof(name));
            snprintf(t, sizeof(t), tr(S_CO_THAT_IS), name);
            feedback(t, COL_LILAC);
            update_keys();
            return;
        }
        after(v);
        if (v == CS_STEP_DONE) feedback(tr(S_CO_RIGHT), COL_TEAL);   // the note itself
        update_keys();
        return;
    }
    cs_verdict_t v = cs_key_vel(&s_run, d1, d2, gui_now_ms());
    s_wrong[d1] = v == CS_WRONG || v == CS_SMUDGE || v == CS_ON_REST || v == CS_LET_GO || v == CS_SPREAD;
    if (s && s->kind == CS_RHYTHM && cs_step(&s_run) == s && !s_wrong[d1]) rhythm_tapped(s, d1);
    after(v);
    update_keys();
}

static bool key(uint32_t k)
{
    if (s_state == ST_LESSON) {
        const cs_step_t *s = cs_step(&s_run);
        if (k == LV_KEY_ESC) {
            show_map();
            return true;
        }
        // A page: the center button goes on (the arrows move over the bar's sound and gear)
        if (s && (s->kind == CS_PAGE || s->kind == CS_MEET) && k == LV_KEY_ENTER) {
            go_on();
            return true;
        }
        if (s && (s->kind == CS_BEETLES || s->kind == CS_SONG) && (k == LV_KEY_ENTER || k == GUI_KEY_PLAY)) {
            hand_over();
            return true;
        }
        // The ear test: lower / again / higher are buttons (arrows over them, the center
        // presses); the rest: arrows over the bar's sound and gear, the center presses
        return false;
    }
    if (s_state == ST_GATE && k == LV_KEY_ESC) {
        show_map();
        return true;
    }
    if (s_state == ST_MAP && k == LV_KEY_ESC) {
        map_back_clicked(NULL);
        return true;
    }
    if (s_state == ST_DONE && k == LV_KEY_ESC) {
        show_map();
        return true;
    }
    return false;                                       // the lists: arrows and select; Stop from Who: home
}

static void frame(uint32_t now)
{
    if (s_bar.bar) status_bar_update(&s_bar);
    if (s_state != ST_LESSON) return;
    ear_frame(now);
    // A task taking a while: its answer lights up
    const cs_step_t *s = cs_step(&s_run);
    beats_frame(now);
    cs_verdict_t tv = cs_tick(&s_run, now);
    if (tv != CS_IGNORED) {
        after(tv);
        if (s_state != ST_LESSON) return;
        s = cs_step(&s_run);
    }
    bool hints = s && !s->blind &&
                 (s->kind == CS_GROUP || s->kind == CS_NAME || s->kind == CS_EVERY || s->kind == CS_KEY ||
                  s->kind == CS_SEQ || s->kind == CS_DETACH || s->kind == CS_EVEN || s->kind == CS_HELD ||
                  s->kind == CS_CHORD);
    if (hints && !s_hint && now - s_run.task_ms > HINT_MS) {
        s_hint = true;
        update_keys();
    }
    if (s_feedback_ms && now - s_feedback_ms > FEEDBACK_MS) {
        s_feedback_ms = 0;
        lv_obj_add_flag(s_feedback, LV_OBJ_FLAG_HIDDEN);
    }
    // The higher/lower task starts by playing its first pair
    if (s && s->kind == CS_EAR && s_shown_step == s_run.step && s_run.done == 0 && !s_ear_ms && s_ear_phase == 0) {
        ear_play();
    }
}

static void leave(void)
{
    demo_off();
    g_state.key_offset = 0;                             // elsewhere the keyboard is as it is
    s_scr = NULL;
    s_text = s_asked = s_feedback = s_dots = s_ear_row = s_legend = NULL;
    s_pic = s_go = s_beats = s_blind = NULL;
    s_bar.bar = NULL;
    memset(&s_keys, 0, sizeof(s_keys));
    ear_stop();
}

const gui_screen_t scr_course = {.create = create, .frame = frame, .midi = midi, .key = key, .leave = leave};
