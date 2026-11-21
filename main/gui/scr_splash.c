// Start-up check: a quick colour sweep (a dead backlight or a wrong colour shows at
// once) while the chime plays, then a checklist that stays up long enough for Wi-Fi
// to start (a supply that dips under the radio resets the board here, visibly), and
// "Tap here to start!". With everything fine it starts by itself after a countdown;
// with something red it waits for a tap or a key (and gives up waiting after a while,
// so a broken touch panel without a keyboard can't lock the instrument out).
//
// Display: its ID read back at start (lcd.c). Touch: the controller answered (touch.c);
// the tap on the button proves the panel. The knob, Wi-Fi and the keyboard live.

#include <stdio.h>

#include "app_state.h"
#include "library.h"
#include "lcd.h"
#include "touch.h"
#include "gui_internal.h"
#include "theme.h"
#include "widgets.h"

#define SWEEP_STEP_MS  150              // red, green, blue, white
#define ROW_STEP_MS    250              // the checklist's lines appear one by one
#define CHECK_MS       4500             // the checklist alone (Wi-Fi's start and calibration)
#define COUNTDOWN_S    5
#define GIVE_UP_MS     30000            // something red and nobody taps: start anyway

enum { ROW_SCREEN, ROW_TOUCH, ROW_VOLUME, ROW_WIFI, ROW_KEYBOARD, ROWS };
typedef enum { ST_FINE, ST_NEUTRAL, ST_WAIT, ST_RED } row_state_t;

static const lv_color_t s_sweep_cols[] = {LV_COLOR_MAKE(255, 0, 0), LV_COLOR_MAKE(0, 255, 0),
                                          LV_COLOR_MAKE(0, 0, 255), LV_COLOR_MAKE(255, 255, 255)};
#define SWEEP_MS (SWEEP_STEP_MS * (int)(sizeof(s_sweep_cols) / sizeof(s_sweep_cols[0])))

static lv_obj_t *s_sweep, *s_title, *s_checking, *s_icon[ROWS], *s_name[ROWS], *s_value[ROWS];
static lv_obj_t *s_start, *s_hint;
static uint32_t s_open_ms, s_ready_ms;
static bool s_ready;                    // the button is up: a tap or a key starts
static int s_shown_left = -1;

static row_state_t row(int r, char *text, size_t len)
{
    switch (r) {
    case ROW_SCREEN:
        snprintf(text, len, "%s", lcd_id_ok() ? tr(S_SPL_OK) : tr(S_SPL_NO_ANSWER));
        return lcd_id_ok() ? ST_FINE : ST_RED;
    case ROW_TOUCH: {
        if (!touch_answers()) {
            snprintf(text, len, "%s", tr(S_SPL_NO_ANSWER));
            return ST_RED;
        }
        // The panel itself, live: a press shows its IRQ and pressure; one of them missing
        // stays red (the countdown waits), naming the wire that's off
        // A mismatch counts only once it lasts a few frames: a press's IRQ comes before its
        // pressure, and an untouched panel's pressure reading may flicker above the floor
        static int seen;                 // 0 nothing yet, 1 a good press, 2 IRQ only, 3 pressure only
        static int odd, odd_frames;      // the mismatch seen in the last frames, for how many
        static uint16_t seen_z;
        int irq;
        uint16_t z;
        touch_probe(&irq, &z);
        bool pressed = z >= 80 && z <= 0x0FFF;          // (0xFFFF: the SPI read failed)
        int now = irq == 0 && pressed ? 1 : irq == 0 ? 2 : pressed ? 3 : 0;
        if (now == 1) { seen = 1; seen_z = z; }
        if (now == odd) odd_frames++;
        else { odd = now; odd_frames = 1; }
        if ((now == 2 || now == 3) && seen != 1 && odd_frames >= 5) { seen = now; seen_z = z; }
        switch (seen) {
        case 1: snprintf(text, len, "%s, z %u", tr(S_SPL_OK), seen_z); return ST_FINE;
        case 2: snprintf(text, len, "IRQ, z %u: T_DO/T_DIN?", seen_z); return ST_RED;
        case 3: snprintf(text, len, "z %u, no IRQ: T_IRQ?", seen_z); return ST_RED;
        default: snprintf(text, len, "%s", tr(S_SPL_OK)); return ST_FINE;
        }
    }
    case ROW_VOLUME:
        snprintf(text, len, "%d%%", g_state.volume_pct);
        return ST_FINE;
    case ROW_WIFI:
        switch (g_state.wifi_state) {
        case WIFI_STATE_UP: snprintf(text, len, "%s", g_state.wifi_ip); return ST_FINE;   // (for updates)
        case WIFI_STATE_CONNECTING: snprintf(text, len, "%s...", tr(S_CONNECTING)); return ST_WAIT;
        case WIFI_STATE_SKIPPED: snprintf(text, len, "%s", tr(S_SPL_WIFI_DIPPED)); return ST_RED;
        case WIFI_STATE_DISABLED: snprintf(text, len, "%s", tr(S_WIFI_DISABLED)); return ST_NEUTRAL;
        default: snprintf(text, len, "%s", tr(S_SPL_WIFI_NONE)); return ST_NEUTRAL;
        }
    default:
        switch (g_state.usb_state) {
        case USB_STATE_CONNECTED:
            snprintf(text, len, "%s", g_state.device_name[0] ? g_state.device_name : tr(S_SPL_OK));
            return ST_FINE;
        case USB_STATE_NOT_MIDI: snprintf(text, len, "%s", tr(S_SPL_KBD_NOT_MIDI)); return ST_RED;
        case USB_STATE_ERROR: snprintf(text, len, "%s", tr(S_SPL_KBD_ERROR)); return ST_RED;
        default: snprintf(text, len, "%s", tr(S_SPL_KBD_NONE)); return ST_NEUTRAL;
        }
    }
}

// Home, asking who's playing first when more than one player has a name
static void start(void)
{
    g_gui.who_next = SCR_HOME;
    gui_show(library_profile_count() > 1 ? SCR_WHO : SCR_HOME);
}

static void start_clicked(lv_event_t *e)
{
    start();
}

static void create(lv_obj_t *scr)
{
    s_open_ms = gui_now_ms();
    s_ready = false;
    s_shown_left = -1;

    mascot_create(scr, 92, 10, 26);
    s_title = theme_label(scr, FONT_20, COL_SUN, "Pytanyano");
    lv_obj_set_pos(s_title, 128, 12);
    s_checking = theme_label(scr, FONT_12, COL_DIM, tr(S_SPL_CHECKING));
    lv_obj_align(s_checking, LV_ALIGN_TOP_MID, 0, 42);

    const i18n_str_t names[ROWS] = {S_SPL_SCREEN, S_SPL_TOUCH, S_SPL_VOLUME, S_WIFI, S_SPL_KEYBOARD};
    for (int r = 0; r < ROWS; r++) {
        int y = 60 + r * 21;
        s_icon[r] = theme_label(scr, FONT_14, COL_MUTE, LV_SYMBOL_MINUS);
        lv_obj_set_pos(s_icon[r], 34, y);
        s_name[r] = theme_label(scr, FONT_14, COL_DIM, tr(names[r]));
        lv_obj_set_pos(s_name[r], 58, y);
        s_value[r] = theme_label(scr, FONT_14, COL_TEXT, "");
        lv_obj_set_pos(s_value[r], 166, y);
        lv_obj_set_size(s_value[r], 146, 18);          // one line: a long value ends in "..."
        lv_label_set_long_mode(s_value[r], LV_LABEL_LONG_DOT);
        lv_obj_add_flag(s_icon[r], LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_name[r], LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_value[r], LV_OBJ_FLAG_HIDDEN);
    }

    // Nearly the full width: an uncalibrated panel (mirrored, say) still hits it
    s_start = theme_button(scr, COL_TEAL);
    lv_obj_set_size(s_start, 288, 40);
    lv_obj_align(s_start, LV_ALIGN_BOTTOM_MID, 0, -24);
    lv_obj_t *l = theme_label(s_start, FONT_16, COL_BG, tr(S_SPL_START));
    lv_obj_center(l);
    lv_obj_add_event_cb(s_start, start_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_add_flag(s_start, LV_OBJ_FLAG_HIDDEN);
    s_hint = theme_label(scr, FONT_12, COL_DIM, "");
    lv_obj_align(s_hint, LV_ALIGN_BOTTOM_MID, 0, -5);

    // Over everything for the first moments: the colour sweep
    s_sweep = theme_rect(scr, 0, 0, LCD_W, LCD_H, s_sweep_cols[0], 0);
}

static void frame(uint32_t now)
{
    uint32_t t = now - s_open_ms;
    if (s_sweep) {
        int step = (int)(t / SWEEP_STEP_MS);
        if (step < (int)(sizeof(s_sweep_cols) / sizeof(s_sweep_cols[0]))) {
            theme_set_color(s_sweep, s_sweep_cols[step]);
            return;
        }
        lv_obj_delete(s_sweep);
        s_sweep = NULL;
    }

    bool red = false;
    for (int r = 0; r < ROWS; r++) {
        if (t < (uint32_t)(SWEEP_MS + r * ROW_STEP_MS)) break;
        char text[48];
        row_state_t st = row(r, text, sizeof(text));
        red |= st == ST_RED;
        static const char *const icons[] = {LV_SYMBOL_OK, LV_SYMBOL_MINUS, LV_SYMBOL_REFRESH, LV_SYMBOL_CLOSE};
        lv_color_t col = st == ST_FINE ? COL_TEAL : st == ST_RED ? COL_RED : st == ST_WAIT ? COL_SUN : COL_MUTE;
        theme_set_text(s_icon[r], icons[st]);
        theme_set_text_color(s_icon[r], col);
        theme_set_text(s_value[r], text);
        theme_set_text_color(s_value[r], st == ST_NEUTRAL ? COL_DIM : col);
        lv_obj_remove_flag(s_icon[r], LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(s_name[r], LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(s_value[r], LV_OBJ_FLAG_HIDDEN);
    }
    if (t < CHECK_MS) return;

    if (!s_ready) {
        s_ready = true;
        s_ready_ms = now;
        lv_obj_add_flag(s_checking, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(s_start, LV_OBJ_FLAG_HIDDEN);
    }
    // All fine (grey lines count as fine: no network set up, no keyboard yet): the
    // countdown runs; anything red stops it and the screen waits
    if (red) {
        s_ready_ms = now;                // the countdown starts over once it is gone
        theme_set_text(s_hint, tr(S_SPL_RED));
        theme_set_text_color(s_hint, COL_RED);
        s_shown_left = -1;
        if (t > GIVE_UP_MS) start();
        return;
    }
    int left = COUNTDOWN_S - (int)((now - s_ready_ms) / 1000);
    if (left <= 0) {
        start();
        return;
    }
    if (left != s_shown_left) {
        s_shown_left = left;
        char hint[64];
        snprintf(hint, sizeof(hint), tr(S_SPL_STARTS_IN), left);
        theme_set_text(s_hint, hint);
        theme_set_text_color(s_hint, COL_DIM);
    }
}

// Before the button is up keys are ignored: the check gets its full time
static bool key(uint32_t k)
{
    if (s_ready) start();
    return true;
}

static void midi(uint8_t status, uint8_t d1, uint8_t d2, uint32_t t)
{
    if (s_ready && (status & 0xF0) == 0x90 && d2 > 0) start();
}

static void leave(void)
{
    s_sweep = NULL;
}

const gui_screen_t scr_splash = {.create = create, .frame = frame, .midi = midi, .key = key, .leave = leave};
