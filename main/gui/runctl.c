// Controls shared by the screens that play (see runctl.h).

#include <limits.h>
#include <stdio.h>

#include "app_state.h"
#include "synth.h"
#include "gui_internal.h"
#include "runctl.h"
#include "theme.h"
#include "uiutil.h"
#include "views.h"
#include "widgets.h"

// --------------------------------------------------------------------------- start gate

void run_gate_begin(run_gate_t *g, lv_obj_t *parent)
{
    g->waiting = true;
    g->chip = NULL;
    if (!parent) return;
    g->chip = chip_create(parent, tr(S_PRESS_LEFTMOST), FONT_14, COL_SKY, COL_BG, 24);
    lv_obj_align(g->chip, LV_ALIGN_TOP_MID, 0, STRIP_Y - 30);
}

run_gate_note_t run_gate_note(run_gate_t *g, uint8_t note)
{
    if (!g->waiting) return RUN_GATE_NOT_WAITING;
    int off = uu_start_offset(note - g_state.key_offset);
    if (off == INT_MIN) {
        if (g->chip) theme_set_color(g->chip, COL_CORAL);   // another key: that one, please
        return RUN_GATE_WRONG;
    }
    g_state.key_offset = off;
    run_gate_open(g);
    return RUN_GATE_OPENED;
}

void run_gate_open(run_gate_t *g)
{
    g->waiting = false;
    if (g->chip) lv_obj_add_flag(g->chip, LV_OBJ_FLAG_HIDDEN);
}

void run_gate_forget(run_gate_t *g)
{
    g->waiting = false;
    g->chip = NULL;
}

bool run_gate_keys(const run_gate_t *g, uint8_t st[128])
{
    if (!g->waiting) return false;
    st[UU_KEYBOARD_LO] = KEY_NEXT;      // the key that starts it
    return true;
}

// --------------------------------------------------------------------------- keys

bool run_play_twice(uint32_t *last_ms)
{
    uint32_t now = gui_now_ms();
    bool twice = *last_ms && now - *last_ms < RUN_DOUBLE_PLAY_MS;
    *last_ms = twice ? 0 : now;         // (a third press starts counting again)
    return twice;
}

lv_obj_t *run_restart_chip(bottom_bar_t *bb, lv_event_cb_t cb, void *arg)
{
    lv_obj_t *c = theme_rect(bb->bar, 320 - 6 - 34, 1, 34, 16, COL_SURFACE2, 8);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(c, 6);
    lv_obj_center(theme_label(c, FONT_12, COL_TEXT, LV_SYMBOL_REFRESH));
    lv_obj_add_event_cb(c, cb, LV_EVENT_CLICKED, arg);
    status_bar_focusable(c);            // (in the focus order, with the same ring)
    lv_obj_align(bb->right, LV_ALIGN_RIGHT_MID, -6 - 34 - 8, 0);
    return c;
}

int run_sound_step(int d)
{
    int n = synth_patch_count();
    int next = (g_state.instrument + n + d) % n;
    gui_set_instrument(next);
    return next;
}

run_kbd_t run_kbd_change(bool *was_on)
{
    bool on = g_state.usb_state == USB_STATE_CONNECTED;
    run_kbd_t c = *was_on == on ? RUN_KBD_SAME : on ? RUN_KBD_BACK : RUN_KBD_TAKEN;
    *was_on = on;
    return c;
}

// --------------------------------------------------------------------------- pause panel

#define PANEL_X   20
#define PANEL_Y   26
#define PANEL_W   280
#define PAD       14
#define MAIN_Y    58
#define MAIN_H    40
#define ROW_Y     104
#define ROW_H     36
#define ROW_STEP  42

// A button: icon and text, the icon left out when both don't fit (longer languages)
static lv_obj_t *button(lv_obj_t *p, int x, int y, int w, int h, lv_color_t bg, lv_color_t fg,
                        const lv_font_t *font, const run_button_t *b)
{
    lv_obj_t *o = theme_button(p, bg);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_radius(o, h / 2, 0);
    char t[64];
    const char *text = tr(b->text);
    int room = w - 16;
    if (b->icon[0] && view_text_width(b->icon, font) + 8 + view_text_width(text, font) <= room) {
        snprintf(t, sizeof(t), "%s  %s", b->icon, text);
    } else {
        snprintf(t, sizeof(t), "%s", text);
    }
    lv_obj_t *l = theme_label(o, font, fg, t);
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    if (view_text_width(t, font) > room) lv_obj_set_width(l, room);
    lv_obj_center(l);
    lv_obj_add_event_cb(o, b->cb, LV_EVENT_CLICKED, b->arg);
    return o;
}

lv_obj_t *run_pause_panel(lv_obj_t *parent, lv_color_t accent, const char *why, const char *hint,
                          const run_button_t *main_button, const run_button_t *more, int n_more,
                          lv_obj_t **line_out)
{
    gui_modal_begin();                  // the panel's buttons take the keys alone
    int rows = (n_more + 1) / 2;
    int h = ROW_Y + rows * ROW_STEP + PAD - (ROW_STEP - ROW_H);
    lv_obj_t *p = theme_rect(parent, PANEL_X, PANEL_Y, PANEL_W, h, COL_SURFACE2, 14);
    lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);     // taps don't reach what is behind it
    lv_obj_set_style_border_color(p, accent, 0);
    lv_obj_set_style_border_width(p, 1, 0);
    char t[48];
    snprintf(t, sizeof(t), LV_SYMBOL_PAUSE "  %s", tr(S_PAUSED));
    lv_obj_align(theme_label(p, FONT_20, COL_TEXT, t), LV_ALIGN_TOP_MID, 0, 10);
    lv_obj_t *line = theme_label(p, FONT_12, why ? COL_CORAL : COL_DIM, why ? why : hint ? hint : "");
    lv_obj_align(line, LV_ALIGN_TOP_MID, 0, 38);
    if (line_out) *line_out = line;
    int inner = PANEL_W - 2 * PAD, half = (inner - 8) / 2;
    lv_obj_t *go = button(p, PAD, MAIN_Y, inner, MAIN_H, accent, COL_BG, FONT_16, main_button);
    for (int i = 0; i < n_more; i++) {
        bool wide = i == n_more - 1 && n_more % 2;     // an odd last one: the whole row
        int x = wide ? PAD : PAD + (i % 2) * (half + 8);
        button(p, x, ROW_Y + (i / 2) * ROW_STEP, wide ? inner : half, ROW_H, COL_SURFACE, COL_TEXT, FONT_14, &more[i]);
    }
    lv_group_focus_obj(go);
    return p;
}
