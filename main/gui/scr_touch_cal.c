// Touch calibration: tap four crosses, then try it out (a dot follows the finger)
// and save. The raw readings are taken directly from the controller, so it works
// however wrong the old calibration was. While tapping there are no buttons (the
// old calibration could put a cross on one): any nav key cancels, and three
// failed rounds give up. When trying it out: Save, Redo, Cancel.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "library.h"
#include "touch.h"
#include "gui_internal.h"
#include "theme.h"
#include "views.h"
#include "widgets.h"

#define N_POINTS     4
#define MIN_SAMPLES  4          // readings during one tap
#define MAX_SAMPLES  24
#define RELEASE_MS   120        // no reading this long = finger lifted
#define MAX_FAILS    3

static const int s_px[N_POINTS] = {20, 300, 300, 20}, s_py[N_POINTS] = {20, 20, 220, 220};

static lv_obj_t *s_scr, *s_cross, *s_title, *s_sub, *s_dot, *s_buttons, *s_save, *s_hint, *s_dots[N_POINTS];
static int s_step;                              // target being tapped; N_POINTS = trying it out
static uint16_t s_rx[N_POINTS], s_ry[N_POINTS];
static uint16_t s_sx[MAX_SAMPLES], s_sy[MAX_SAMPLES];
static int s_n;                                 // readings during this tap (the latest MAX_SAMPLES kept)
static int s_fails;
static uint32_t s_last_ms;
static touch_cal_t s_old, s_new;

static int cmp_u16(const void *a, const void *b)
{
    return (int)*(const uint16_t *)a - (int)*(const uint16_t *)b;
}

static uint16_t median(uint16_t *v, int n)
{
    qsort(v, (size_t)n, sizeof(v[0]), cmp_u16);
    return v[n / 2];
}

static void show_step(void)
{
    for (int i = 0; i < N_POINTS; i++) theme_set_color(s_dots[i], i < s_step ? COL_TEAL : i == s_step ? COL_SUN : COL_LINE);
    if (s_step < N_POINTS) {
        lv_obj_set_pos(s_cross, s_px[s_step] - 12, s_py[s_step] - 12);
        lv_obj_remove_flag(s_cross, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_cross, LV_OBJ_FLAG_HIDDEN);
    }
}

static void restart(const char *why)
{
    s_step = 0;
    s_n = 0;
    touch_set_calibration(&s_old);
    theme_set_text(s_title, why ? why : tr(S_TAP_CROSS));
    theme_set_text_color(s_title, why ? COL_CORAL : COL_TEXT);
    theme_set_text(s_sub, tr(S_FINGERNAIL));
    lv_obj_add_flag(s_buttons, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_dot, LV_OBJ_FLAG_HIDDEN);
    if (s_hint) lv_obj_remove_flag(s_hint, LV_OBJ_FLAG_HIDDEN);
    show_step();
}

static void cancel(void)
{
    touch_set_calibration(&s_old);
    gui_show(SCR_SETTINGS);
}

static void save_clicked(lv_event_t *e)
{
    library_touch_cal_save(&s_new);
    gui_show(SCR_SETTINGS);
}

static void redo_clicked(lv_event_t *e)
{
    s_fails = 0;
    restart(NULL);
}

static void cancel_clicked(lv_event_t *e)
{
    cancel();
}

static void tap_done(void)
{
    int n = s_n < MAX_SAMPLES ? s_n : MAX_SAMPLES;
    s_rx[s_step] = median(s_sx, n);
    s_ry[s_step] = median(s_sy, n);
    s_step++;
    s_n = 0;
    if (s_step < N_POINTS) {
        show_step();
        return;
    }
    if (!touch_cal_compute(s_px, s_py, s_rx, s_ry, TOUCH_W, TOUCH_H, &s_new)) {
        if (++s_fails >= MAX_FAILS) cancel();
        else restart(tr(S_TAPS_OFF));
        return;
    }
    touch_set_calibration(&s_new);
    show_step();
    theme_set_text(s_title, tr(S_TRY_IT));
    theme_set_text_color(s_title, COL_TEXT);
    theme_set_text(s_sub, tr(S_THEN_SAVE));
    lv_obj_remove_flag(s_buttons, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_hint, LV_OBJ_FLAG_HIDDEN);       // keys now move between the buttons
    lv_group_focus_obj(s_save);
}

static lv_obj_t *cross(lv_obj_t *parent)
{
    lv_obj_t *c = theme_box(parent);
    lv_obj_set_size(c, 25, 25);
    theme_rect(c, 12, 0, 1, 25, COL_SUN, 0);
    theme_rect(c, 0, 12, 25, 1, COL_SUN, 0);
    lv_obj_t *ring = theme_rect(c, 6, 6, 13, 13, COL_SUN, LV_RADIUS_CIRCLE);
    lv_obj_set_style_bg_opa(ring, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(ring, COL_SUN, 0);
    lv_obj_set_style_border_width(ring, 2, 0);
    return c;
}

static void create(lv_obj_t *scr)
{
    s_scr = scr;
    s_old = *touch_calibration();
    s_fails = 0;
    s_title = theme_label(scr, FONT_16, COL_TEXT, "");
    lv_obj_align(s_title, LV_ALIGN_TOP_MID, 0, 82);
    s_sub = theme_label(scr, FONT_12, COL_DIM, "");
    lv_obj_align(s_sub, LV_ALIGN_TOP_MID, 0, 106);
    lv_obj_t *row = theme_box(scr);
    lv_obj_set_size(row, LV_SIZE_CONTENT, 10);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, 8, 0);
    for (int i = 0; i < N_POINTS; i++) s_dots[i] = theme_rect(row, 0, 0, 10, 10, COL_LINE, LV_RADIUS_CIRCLE);
    lv_obj_align(row, LV_ALIGN_TOP_MID, 0, 64);
    lv_obj_t *hint = theme_label(scr, FONT_12, COL_DIM, tr(S_ANY_KEY_CANCELS));
    s_hint = hint;
    lv_obj_align(hint, LV_ALIGN_TOP_MID, 0, 128);

    // Save / Redo / Cancel, shown once the new calibration is in use
    s_buttons = theme_box(scr);
    lv_obj_set_size(s_buttons, 300, 36);
    lv_obj_align(s_buttons, LV_ALIGN_TOP_MID, 0, 150);
    const struct {          // not static: the colours are not compile-time constants
        const char *text;
        lv_color_t bg, fg;
        lv_event_cb_t cb;
        int x, w;
    } b[3] = {
        {tr(S_SAVE), COL_TEAL, COL_BG, save_clicked, 0, 120},
        {tr(S_REDO), COL_SURFACE2, COL_TEXT, redo_clicked, 132, 80},
        {tr(S_CANCEL), COL_SURFACE2, COL_TEXT, cancel_clicked, 224, 76},
    };
    for (int i = 0; i < 3; i++) {
        lv_obj_t *o = theme_button(s_buttons, b[i].bg);
        lv_obj_set_pos(o, b[i].x, 0);
        lv_obj_set_size(o, b[i].w, 36);
        lv_obj_set_style_radius(o, 18, 0);
        char t[48];
        snprintf(t, sizeof(t), "%s%s", i == 0 ? LV_SYMBOL_OK "  " : i == 1 ? LV_SYMBOL_REFRESH "  " : "", b[i].text);
        lv_obj_t *l = theme_label(o, i ? FONT_12 : FONT_16, b[i].fg, t);
        lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
        lv_obj_set_width(l, LV_MIN(b[i].w - 8, view_text_width(t, i ? FONT_12 : FONT_16)));
        lv_obj_center(l);
        lv_obj_add_event_cb(o, b[i].cb, LV_EVENT_CLICKED, NULL);
        if (i == 0) s_save = o;
    }

    s_cross = cross(scr);
    s_dot = theme_rect(scr, 0, 0, 12, 12, COL_SKY, LV_RADIUS_CIRCLE);
    restart(NULL);
}

static void frame(uint32_t now)
{
    uint16_t rx, ry;
    bool down = touch_read_raw(&rx, &ry);
    if (s_step >= N_POINTS) {
        int x, y;
        if (down) {
            touch_cal_map(&s_new, rx, ry, TOUCH_W, TOUCH_H, &x, &y);
            lv_obj_set_pos(s_dot, x - 6, y - 6);
            lv_obj_remove_flag(s_dot, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }
    if (down) {
        // A ring: a long press keeps its latest (steadiest) readings
        s_sx[s_n % MAX_SAMPLES] = rx;
        s_sy[s_n % MAX_SAMPLES] = ry;
        s_n++;
        s_last_ms = now;
    } else if (s_n > 0 && now - s_last_ms > RELEASE_MS) {
        if (s_n >= MIN_SAMPLES) tap_done();
        else s_n = 0;                             // a bounce, not a tap
    }
}

static bool key(uint32_t k)
{
    // Trying it out: the buttons take the keys (focus moves, Enter presses); while
    // tapping any key cancels
    if (s_step >= N_POINTS && k != LV_KEY_ESC) return false;
    cancel();
    return true;
}

static void leave(void)
{
    // Not saved: back to the calibration in use before (save_clicked stored the new one)
    touch_cal_t saved;
    touch_set_calibration(library_touch_cal(&saved) ? &saved : &s_old);
    s_scr = NULL;
}

const gui_screen_t scr_touch_cal = {.create = create, .frame = frame, .key = key, .leave = leave};
