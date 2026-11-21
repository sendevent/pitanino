// GUI core: LVGL setup, display and input devices, screen switching, event queue.
//
// Everything LVGL happens in this one task. Other tasks post keyboard messages and
// navigation keys into a queue; the web server asks for screenshots through a
// request handled here too.

#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "core/lv_obj_draw_private.h"   // lv_obj_get_ext_draw_size (screenshot of pop-ups)

#include "config.h"
#include "lcd.h"
#include "touch.h"
#include "midi.h"
#include "synth.h"
#include "app_state.h"
#include "library.h"
#include "gui.h"
#include "gui_internal.h"
#include "midi_log.h"
#include "theme.h"
#include "widgets.h"

static const char *TAG = "GUI";

#define DRAW_LINES      60       // the score/roll view (158 lines) in three bands: as smooth as 80 lines
                                 // (measured 2026-11-21: Follow 27 fps, worst frame +5 ms) for 25 KB less
#define DRAW_LINES_MIN  40       // if internal RAM is short
#define FRAME_MS        33
#define EVENT_QUEUE_LEN 128
#define NO_KBD_MS       3000     // no keyboard this long: ask to plug it in

// Mackie Control note numbers of the Keystation's buttons (DAW mode "Mackie", its
// default). In "MIDI" or "HUI" mode they send other messages, which are logged.
#define MCU_REWIND  91
#define MCU_FFWD    92
#define MCU_STOP    93
#define MCU_PLAY    94
#define MCU_RECORD  95
#define MCU_UP      96
#define MCU_DOWN    97
#define MCU_LEFT    98
#define MCU_RIGHT   99
#define MCU_ZOOM    100     // the button in the middle of the arrows (Mackie "Zoom")
#define MCU_SCRUB   101     // (some firmware sends this one for it)

typedef enum { EV_MIDI, EV_KEY, EV_CALL } ev_type_t;

typedef struct {
    uint8_t type;
    uint8_t cable, status, d1, d2;
    uint32_t key;
    uint32_t t_ms;
    void (*fn)(void *);
    void *arg;
    SemaphoreHandle_t done;
} gui_event_t;

gui_ctx_t g_gui = {.song_idx = -1};

static QueueHandle_t s_events;
static lv_display_t *s_disp;
static lv_indev_t *s_touch, *s_keypad;
static scr_id_t s_cur = SCR_COUNT;
static lv_group_t *s_group;
static uint32_t s_pending_key;      // for the keypad indev: one key press, then release
static bool s_key_down;

// Screenshot hand-over to the web server
static SemaphoreHandle_t s_shot_done;
static SemaphoreHandle_t s_shot_lock;     // guards s_shot_buf between the two tasks
static volatile bool s_shot_req;
static uint16_t *s_shot_buf;

static const gui_screen_t *const s_screens[SCR_COUNT] = {
    [SCR_HOME] = &scr_home,
    [SCR_SONGS] = &scr_songs,
    [SCR_PLAY] = &scr_play,
    [SCR_SUMMARY] = &scr_summary,
    [SCR_SETTINGS] = &scr_settings,
    [SCR_ADD_SONGS] = &scr_add_songs,
    [SCR_TOUCH_CAL] = &scr_touch_cal,
    [SCR_NAME] = &scr_name,
    [SCR_BEETLES] = &scr_beetles,
    [SCR_SPLASH] = &scr_splash,
    [SCR_COURSE] = &scr_course,
    [SCR_WHO] = &scr_who,
};

// "Plug in the keyboard": over every screen (top layer) while no keyboard is there,
// until it is plugged in or put aside (any button, a tap, or a note from the web page)
static lv_obj_t *s_nokbd;
static status_bar_t s_nokbd_bar;
static lv_obj_t *s_nokbd_spin;
static bool s_nokbd_dismissed;
static uint32_t s_kbd_lost_ms;

uint32_t gui_now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static uint32_t tick_cb(void)
{
    return gui_now_ms();
}

// --------------------------------------------------------------------------- outside API

void gui_post_midi(uint8_t cable, uint8_t status, uint8_t d1, uint8_t d2)
{
    if (!s_events) return;
    gui_event_t e = {.type = EV_MIDI, .cable = cable, .status = status, .d1 = d1, .d2 = d2, .t_ms = gui_now_ms()};
    // Never waits (called from the USB callback and timers): when the GUI is busy and its
    // queue full, events are dropped; a lost key-up is caught by the play screen, which
    // compares its keys with the synth's (scr_play.c)
    xQueueSend(s_events, &e, 0);
}

void gui_post_key(uint32_t key)
{
    if (!s_events) return;
    gui_event_t e = {.type = EV_KEY, .key = key, .t_ms = gui_now_ms()};
    xQueueSend(s_events, &e, 0);
}

gui_run_t gui_run(void (*fn)(void *arg), void *arg, uint32_t timeout_ms)
{
    if (!s_events) return GUI_RUN_NOT_QUEUED;
    SemaphoreHandle_t done = xSemaphoreCreateBinary();
    if (!done) return GUI_RUN_NOT_QUEUED;
    gui_event_t e = {.type = EV_CALL, .fn = fn, .arg = arg, .done = done};
    if (xQueueSend(s_events, &e, pdMS_TO_TICKS(timeout_ms)) != pdTRUE) {
        vSemaphoreDelete(done);
        return GUI_RUN_NOT_QUEUED;
    }
    if (xSemaphoreTake(done, pdMS_TO_TICKS(timeout_ms)) != pdTRUE) {
        // The GUI task may still run it later and give the semaphore: keep it alive
        return GUI_RUN_LATE;
    }
    vSemaphoreDelete(done);
    return GUI_RUN_DONE;
}

void gui_library_changed(void)
{
    // Song indices shift when the sorted list changes: find the chosen song by name
    if (g_gui.song_idx >= 0) {
        int idx = library_find(g_gui.song_name);
        if (idx < 0) {
            // The chosen song was deleted: leave screens that use it before freeing it
            if (s_cur == SCR_PLAY || s_cur == SCR_SUMMARY || s_cur == SCR_NAME) gui_show(SCR_HOME);
            if (g_gui.run_valid) {
                practice_free(&g_gui.run);
                g_gui.run_valid = false;
            }
            if (g_gui.song_loaded) song_free(&g_gui.song);
            g_gui.song_loaded = false;
        }
        g_gui.song_idx = idx;
    }
    if (s_cur == SCR_SONGS || s_cur == SCR_HOME || s_cur == SCR_ADD_SONGS) gui_show(s_cur);
}

uint16_t *gui_screenshot(uint32_t timeout_ms)
{
    if (!s_shot_done) return NULL;
    // A late answer to an earlier request that timed out: drop it
    xSemaphoreTake(s_shot_lock, portMAX_DELAY);
    free(s_shot_buf);
    s_shot_buf = NULL;
    xSemaphoreTake(s_shot_done, 0);
    s_shot_req = true;
    xSemaphoreGive(s_shot_lock);
    if (xSemaphoreTake(s_shot_done, pdMS_TO_TICKS(timeout_ms)) != pdTRUE) {
        s_shot_req = false;
        return NULL;
    }
    xSemaphoreTake(s_shot_lock, portMAX_DELAY);
    uint16_t *b = s_shot_buf;
    s_shot_buf = NULL;
    xSemaphoreGive(s_shot_lock);
    return b;
}

// One top-layer object (pop-up, toast, notice) blended over the screen picture
static void blend_top_child(uint16_t *out, lv_obj_t *child)
{
    lv_draw_buf_t *snap = lv_snapshot_take(child, LV_COLOR_FORMAT_ARGB8888);
    if (!snap) return;
    lv_area_t a;
    lv_obj_get_coords(child, &a);
    int32_t ext = lv_obj_get_ext_draw_size(child);   // the snapshot includes shadows/outlines
    int x0 = a.x1 - ext, y0 = a.y1 - ext;
    for (int y = 0; y < (int)snap->header.h; y++) {
        int sy = y0 + y;
        if (sy < 0 || sy >= LCD_H) continue;
        const uint8_t *row = snap->data + y * snap->header.stride;
        for (int x = 0; x < (int)snap->header.w; x++) {
            int sx = x0 + x;
            if (sx < 0 || sx >= LCD_W) continue;
            const uint8_t *px = row + 4 * x;           // B G R A
            uint32_t al = px[3];
            if (al == 0) continue;
            uint16_t c = out[sy * LCD_W + sx];
            c = (uint16_t)((c >> 8) | (c << 8));        // back from big-endian
            uint32_t r = ((c >> 11) & 0x1F) << 3, g = ((c >> 5) & 0x3F) << 2, bl = (c & 0x1F) << 3;
            r = (px[2] * al + r * (255 - al)) / 255;
            g = (px[1] * al + g * (255 - al)) / 255;
            bl = (px[0] * al + bl * (255 - al)) / 255;
            c = (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (bl >> 3));
            out[sy * LCD_W + sx] = (uint16_t)((c >> 8) | (c << 8));
        }
    }
    lv_draw_buf_destroy(snap);
}

static void take_screenshot(void)
{
    s_shot_req = false;
    uint16_t *out = heap_caps_malloc(LCD_W * LCD_H * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    lv_draw_buf_t *snap = lv_snapshot_take(lv_screen_active(), LV_COLOR_FORMAT_RGB565);
    if (out && snap) {
        for (int y = 0; y < LCD_H && y < (int)snap->header.h; y++) {
            const uint16_t *row = (const uint16_t *)(snap->data + y * snap->header.stride);
            for (int x = 0; x < LCD_W && x < (int)snap->header.w; x++) {
                uint16_t c = row[x];
                out[y * LCD_W + x] = (uint16_t)((c >> 8) | (c << 8));   // big-endian like the panel
            }
        }
        // What the top layer shows over it (volume pop-up, messages, "plug in" notice):
        // the picture is what the child sees
        lv_obj_t *top = lv_layer_top();
        for (uint32_t i = 0; i < lv_obj_get_child_count(top); i++) {
            lv_obj_t *ch = lv_obj_get_child(top, (int32_t)i);
            if (!lv_obj_has_flag(ch, LV_OBJ_FLAG_HIDDEN)) blend_top_child(out, ch);
        }
    } else {
        free(out);
        out = NULL;
    }
    if (snap) lv_draw_buf_destroy(snap);
    xSemaphoreTake(s_shot_lock, portMAX_DELAY);
    free(s_shot_buf);
    s_shot_buf = out;
    xSemaphoreGive(s_shot_lock);
    xSemaphoreGive(s_shot_done);
}

// --------------------------------------------------------------------------- display + input

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px)
{
    int w = lv_area_get_width(area), h = lv_area_get_height(area);
    lv_draw_sw_rgb565_swap(px, (uint32_t)(w * h));   // the panel wants big-endian pixels
    // In the background: LVGL draws the next band into the other buffer meanwhile,
    // and calls flush_wait_cb before it needs this one again
    lcd_draw_rgb565_start(area->x1, area->y1, w, h, (const uint16_t *)px);
}

static void flush_wait_cb(lv_display_t *disp)
{
    lcd_wait();
}

// --------------------------------------------------------------------------- MIDI monitor

#if MIDI_MONITOR
// The last USB-MIDI packets that aren't keys, raw, bottom left over everything (a
// diagnostic build: does the keyboard say anything when its OCTAVE buttons are pressed?)
static void monitor_frame(void)
{
    static lv_obj_t *box;
    static uint32_t shown = UINT32_MAX;
    uint32_t n = g_state.mon_n;
#if MIDI_LOG
    n += midi_log_count() << 16;                // (the log's count shows too)
#endif
    if (box && n == shown) return;
    shown = n;
    n = g_state.mon_n;
    if (!box) {
        box = theme_rect(lv_layer_top(), 0, 128, 150, 80, COL_BG, 0);
        lv_obj_set_pos(theme_label(box, FONT_12, COL_SUN, ""), 3, 1);
    }
    char buf[128] = "MIDI:", line[24];
#if MIDI_LOG
    snprintf(buf, sizeof(buf), "MIDI (log %lu):", (unsigned long)midi_log_count());
#endif
    for (uint32_t i = n > 4 ? n - 4 : 0; i < n; i++) {
        uint32_t v = g_state.mon[i % 4];
        snprintf(line, sizeof(line), "\n%02X %02X %02X %02X", (unsigned)(v >> 24), (unsigned)(v >> 16 & 0xFF),
                 (unsigned)(v >> 8 & 0xFF), (unsigned)(v & 0xFF));
        strlcat(buf, line, sizeof(buf));
    }
    lv_label_set_text(lv_obj_get_child(box, 0), buf);
}
#endif

// --------------------------------------------------------------------------- speed readout

// Frames drawn per second and the draw times, top left: a diagnostic while tuning
// the drawing (temporary; GUI_PERF 0 removes it)

#if GUI_PERF
static lv_obj_t *s_perf;
static int64_t s_render_t0;
static uint32_t s_frames, s_render_max_us, s_render_sum_us, s_perf_ms;

static void render_event_cb(lv_event_t *e)
{
    int64_t now = esp_timer_get_time();
    if (lv_event_get_code(e) == LV_EVENT_RENDER_START) {
        s_render_t0 = now;
        return;
    }
    uint32_t us = (uint32_t)(now - s_render_t0);
    s_frames++;
    s_render_sum_us += us;
    if (us > s_render_max_us) s_render_max_us = us;
}

static void perf_frame(uint32_t now)
{
    if (now - s_perf_ms < 1000) return;
    if (!s_perf) {
        s_perf = theme_rect(lv_layer_top(), 0, 0, 150, 14, COL_BG, 0);
        lv_obj_set_style_bg_opa(s_perf, LV_OPA_80, 0);
        lv_obj_set_pos(theme_label(s_perf, FONT_10, COL_SUN, ""), 2, 0);
    }
    char buf[40];
    snprintf(buf, sizeof(buf), "%lu fps  avg %lu  max %lu ms", (unsigned long)s_frames,
             (unsigned long)(s_frames ? s_render_sum_us / s_frames / 1000 : 0), (unsigned long)(s_render_max_us / 1000));
    theme_set_text(lv_obj_get_child(s_perf, 0), buf);
    ESP_LOGI(TAG, "perf: %s, internal RAM %u free", buf, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    s_frames = s_render_max_us = s_render_sum_us = 0;
    s_perf_ms = now;
}
#endif

static void touch_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    int x, y;
    if (touch_read(&x, &y)) {
        data->point.x = x;
        data->point.y = y;
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

static void keypad_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    // Each queued key becomes a press in one read and a release in the next
    if (s_key_down) {
        data->key = s_pending_key;
        data->state = LV_INDEV_STATE_RELEASED;
        s_key_down = false;
        s_pending_key = 0;
    } else if (s_pending_key) {
        data->key = s_pending_key;
        data->state = LV_INDEV_STATE_PRESSED;
        s_key_down = true;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

// --------------------------------------------------------------------------- no keyboard

static void nokbd_hide(void)
{
    if (!s_nokbd) return;
    lv_obj_delete(s_nokbd);
    s_nokbd = NULL;
    s_nokbd_spin = NULL;
    memset(&s_nokbd_bar, 0, sizeof(s_nokbd_bar));
}

static void nokbd_dismiss(void)
{
    nokbd_hide();
    s_nokbd_dismissed = true;
}

static void nokbd_clicked(lv_event_t *e)
{
    nokbd_dismiss();
}

static void nokbd_step(lv_obj_t *p, int y, const char *n, const char *text)
{
    lv_obj_t *d = theme_rect(p, 52, y, 20, 20, COL_SURFACE2, LV_RADIUS_CIRCLE);
    lv_obj_center(theme_label(d, FONT_12, COL_DIM, n));
    lv_obj_set_pos(theme_label(p, FONT_14, COL_TEXT, text), 80, y + 1);
}

static void nokbd_show(void)
{
    lv_obj_t *o = theme_rect(lv_layer_top(), 0, 0, LCD_W, LCD_H, COL_BG, 0);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(o, nokbd_clicked, LV_EVENT_CLICKED, NULL);
    s_nokbd = o;
    status_bar_create(&s_nokbd_bar, o, "PYTANYANO", COL_SUN, "");
    lv_obj_remove_flag(s_nokbd_bar.wifi, LV_OBJ_FLAG_CLICKABLE);
    status_bar_show_keyboard(&s_nokbd_bar, true);

    // Pyta's box, a cable, the keyboard
    lv_obj_t *dev = theme_rect(o, 40, 32, 64, 46, COL_SURFACE2, 8);
    lv_obj_t *scr = theme_rect(dev, 6, 6, 52, 34, COL_BAR, 4);
    mascot_create(scr, 15, 6, 22);
    theme_rect(o, 104, 51, 6, 8, COL_MUTE, 1);
    for (int x = 114; x < 180; x += 8) theme_rect(o, x, 54, 5, 2, COL_MUTE, 0);
    theme_rect(o, 182, 50, 10, 10, COL_SKY, 2);
    lv_obj_t *kb = theme_rect(o, 196, 38, 92, 34, COL_SURFACE2, 6);
    for (int i = 0; i < 7; i++) theme_rect(kb, 6 + i * 11, 6, 10, 22, COL_KEY_WHITE, 2);
    static const int blacks[] = {0, 1, 3, 4, 5};
    for (int i = 0; i < 5; i++) theme_rect(kb, 6 + (blacks[i] + 1) * 11 - 3, 6, 6, 13, COL_KEY_BLACK, 1);

    bool other = g_state.usb_state == USB_STATE_NOT_MIDI;
    lv_obj_t *t = theme_label(o, FONT_20, COL_TEXT, tr(other ? S_NOT_A_KEYBOARD : S_PLUG_IN_KEYBOARD));
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 84);
    char usb[64];
    snprintf(usb, sizeof(usb), tr(S_USB_INTO_PORT), LV_SYMBOL_USB);
    if (other) {
        // Something else is in the port (a stick, a mouse): take it out first
        nokbd_step(o, 114, "1", tr(S_UNPLUG_OTHER));
        nokbd_step(o, 138, "2", usb);
    } else {
        nokbd_step(o, 114, "1", usb);
        nokbd_step(o, 138, "2", tr(S_SWITCH_KEYBOARD_ON));
    }
    lv_obj_t *pill = theme_rect(o, 70, 162, 180, 22, COL_SURFACE, 11);
    lv_obj_t *row = theme_box(pill);
    lv_obj_set_size(row, LV_SIZE_CONTENT, 22);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 6, 0);
    s_nokbd_spin = theme_label(row, FONT_12, COL_SKY, LV_SYMBOL_REFRESH);
    theme_label(row, FONT_12, COL_DIM, tr(S_LOOKING_FOR_KEYS));
    lv_obj_center(row);
    // A real button for going on without keys (any tap or button does it too)
    lv_obj_t *go = theme_rect(o, 50, 196, 220, 34, COL_SURFACE2, 17);
    lv_obj_t *gl = theme_label(go, FONT_14, COL_TEXT, "");
    lv_label_set_text_fmt(gl, LV_SYMBOL_RIGHT "  %s", tr(S_GO_ON_WITHOUT));
    lv_obj_center(gl);
}

static void nokbd_frame(uint32_t now)
{
    bool connected = g_state.usb_state == USB_STATE_CONNECTED;
    if (connected) {
        s_kbd_lost_ms = now;
        s_nokbd_dismissed = false;
        nokbd_hide();
        return;
    }
    // Not over the touch calibration: it needs the screen, not the keyboard
    // Not over the start-up check: it shows the keyboard's state itself
    if (s_cur == SCR_SPLASH) {
        s_kbd_lost_ms = now;
        return;
    }
    if (!s_nokbd && !s_nokbd_dismissed && s_cur != SCR_TOUCH_CAL && now - s_kbd_lost_ms > NO_KBD_MS) nokbd_show();
    if (s_nokbd) {
        status_bar_update(&s_nokbd_bar);
        // "Looking" blinks gently
        lv_obj_set_style_text_opa(s_nokbd_spin, (now / 600) % 2 ? LV_OPA_COVER : LV_OPA_40, 0);
    }
}

// --------------------------------------------------------------------------- toast

static lv_obj_t *s_toast;
static uint32_t s_toast_ms;

static lv_group_t *s_modal;

void gui_modal_begin(void)
{
    if (s_modal) return;
    s_modal = lv_group_create();
    lv_group_set_default(s_modal);
    lv_indev_set_group(s_keypad, s_modal);
}

void gui_modal_end(void)
{
    if (!s_modal) return;
    lv_group_set_default(s_group);
    lv_indev_set_group(s_keypad, s_group);
    lv_group_delete(s_modal);
    s_modal = NULL;
}

void gui_toast(const char *text)
{
    if (!s_toast) {
        s_toast = theme_rect(lv_layer_top(), 20, 186, 280, 26, COL_CORAL, 13);
        lv_obj_center(theme_label(s_toast, FONT_12, COL_BG, ""));
    }
    theme_set_text(lv_obj_get_child(s_toast, 0), text);
    lv_obj_remove_flag(s_toast, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_toast);
    s_toast_ms = gui_now_ms();
}

static void toast_frame(uint32_t now)
{
    if (s_toast && !lv_obj_has_flag(s_toast, LV_OBJ_FLAG_HIDDEN) && now - s_toast_ms > 2500) {
        lv_obj_add_flag(s_toast, LV_OBJ_FLAG_HIDDEN);
    }
}

// --------------------------------------------------------------------------- volume pop-up

// Two controls set the loudness: the knob on the box and the keyboard's slider
// (CC7); the higher one is the level (app_volume_pct). When either moves, a pop-up shows
// both for a moment, the one in effect bright (not while playing: the status bar says it).
#define VOL_POPUP_MS     1500
#define VOL_SETTLE_MS    2500       // the knob's first readings after boot are not a change
#define VOL_KNOB_STEP    1          // knob % that counts as turning it (audio_out already holds the reading steady)

static lv_obj_t *s_vol, *s_vol_bar[2], *s_vol_val[2];
static uint32_t s_vol_ms;
static int s_vol_knob = -1, s_vol_slider = -2;

static void vol_row(lv_obj_t *p, int i, int y, const char *name, lv_color_t c)
{
    lv_obj_set_pos(theme_label(p, FONT_12, COL_DIM, name), 10, y);
    lv_obj_t *track = theme_rect(p, 76, y + 4, 100, 8, COL_LINE, 4);
    s_vol_bar[i] = theme_rect(track, 0, 0, 8, 8, c, 4);
    s_vol_val[i] = theme_label(p, FONT_12, COL_TEXT, "");
    lv_obj_set_pos(s_vol_val[i], 184, y);
}

static void vol_set(int i, int pct, const char *text)
{
    lv_obj_set_width(s_vol_bar[i], pct < 8 ? 8 : pct);
    lv_obj_set_style_bg_opa(s_vol_bar[i], pct == 0 ? LV_OPA_TRANSP : LV_OPA_COVER, 0);
    theme_set_text(s_vol_val[i], text);
}

static void vol_frame(uint32_t now)
{
    // A slider not known yet (-1: not moved since the keyboard came, nothing remembered)
    int knob = g_state.volume_pct, slider = g_state.slider_pct;
    // Small knob drift updates an open pop-up but does not open one
    bool knob_moved = s_vol_knob < 0 || abs(knob - s_vol_knob) >= VOL_KNOB_STEP || (s_vol && knob != s_vol_knob);
    if (!knob_moved && slider == s_vol_slider) {
        if (s_vol && now - s_vol_ms > VOL_POPUP_MS) {
            lv_obj_delete(s_vol);
            s_vol = NULL;
        }
        return;
    }
    bool first = s_vol_knob < 0;
    s_vol_knob = knob;
    s_vol_slider = slider;
    if (first || now < VOL_SETTLE_MS) return;
    // Not over the notes while playing (a run, a Beetles round, a course task; its pause
    // panel is fine): the level still changes, the status bar shows it
    bool playing = (s_cur == SCR_PLAY || s_cur == SCR_BEETLES || s_cur == SCR_COURSE) && !s_modal;
    if (playing) {
        if (s_vol) {
            lv_obj_delete(s_vol);
            s_vol = NULL;
        }
        return;
    }
    s_vol_ms = now;
    if (!s_vol) {
        s_vol = theme_rect(lv_layer_top(), 50, 26, 220, 62, COL_SURFACE2, 10);
        lv_obj_set_style_border_color(s_vol, COL_LINE, 0);
        lv_obj_set_style_border_width(s_vol, 1, 0);
        char nm[32];
        snprintf(nm, sizeof(nm), LV_SYMBOL_VOLUME_MAX " %s", tr(S_KNOB));
        vol_row(s_vol, 0, 10, nm, COL_SKY);
        snprintf(nm, sizeof(nm), LV_SYMBOL_KEYBOARD " %s", tr(S_SLIDER));
        vol_row(s_vol, 1, 34, nm, COL_LILAC);
    }
    char buf[16];
    snprintf(buf, sizeof(buf), "%d%%", knob);
    vol_set(0, knob, buf);
    if (slider >= 0) snprintf(buf, sizeof(buf), "%d%%", slider);
    else snprintf(buf, sizeof(buf), "--");
    vol_set(1, slider < 0 ? 0 : slider, buf);
    bool slider_wins = slider > knob;
    theme_set_text_color(s_vol_val[0], slider_wins ? COL_DIM : COL_TEXT);
    theme_set_text_color(s_vol_val[1], slider_wins ? COL_TEXT : COL_DIM);
}

// Shown (it and every parent not hidden) and usable (not disabled)
static bool reachable(lv_obj_t *o)
{
    if (lv_obj_has_state(o, LV_STATE_DISABLED)) return false;
    for (lv_obj_t *p = o; p; p = lv_obj_get_parent(p)) {
        if (lv_obj_has_flag(p, LV_OBJ_FLAG_HIDDEN)) return false;
    }
    return true;
}

// The arrows, the same on every screen: the focus moves to the nearest control in their
// direction, as the screen looks. Up/down: the nearest row above/below (the same column
// first); left/right: along the same row only, stopping at its ends. Nothing that way:
// the focus stays. (Objects scrolled out of a list count by where they are: focusing
// one scrolls it in.)
static void focus_toward(lv_group_t *g, uint32_t key)
{
    lv_obj_t *f = lv_group_get_focused(g);
    uint32_t n = lv_group_get_obj_count(g);
    if (!f) {
        for (uint32_t i = 0; i < n; i++) {
            lv_obj_t *o = lv_group_get_obj_by_index(g, i);
            if (reachable(o)) {
                lv_group_focus_obj(o);
                return;
            }
        }
        return;
    }
    lv_area_t fa;
    lv_obj_get_coords(f, &fa);
    int32_t fx = (fa.x1 + fa.x2) / 2, fy = (fa.y1 + fa.y2) / 2;
    bool vertical = key == LV_KEY_UP || key == LV_KEY_DOWN;
    lv_obj_t *best = NULL;
    int32_t best_score = INT32_MAX;
    for (uint32_t i = 0; i < n; i++) {
        lv_obj_t *o = lv_group_get_obj_by_index(g, i);
        if (o == f || !reachable(o)) continue;
        lv_area_t a;
        lv_obj_get_coords(o, &a);
        int32_t cx = (a.x1 + a.x2) / 2, cy = (a.y1 + a.y2) / 2;
        int32_t along = key == LV_KEY_UP ? fy - cy : key == LV_KEY_DOWN ? cy - fy : key == LV_KEY_LEFT ? fx - cx : cx - fx;
        if (along <= 2) continue;                       // not that way
        bool overlap = vertical ? a.x1 <= fa.x2 && a.x2 >= fa.x1 : a.y1 <= fa.y2 && a.y2 >= fa.y1;
        if (!vertical && !overlap) continue;            // left/right: this row only
        // The nearest row (or column) first, by the gap between the edges; in it, one
        // that overlaps the focused, then the nearest centre (a wide button above two
        // half ones goes to the left one, not past the row)
        int32_t gap = key == LV_KEY_UP ? fa.y1 - a.y2 : key == LV_KEY_DOWN ? a.y1 - fa.y2
                    : key == LV_KEY_LEFT ? fa.x1 - a.x2 : a.x1 - fa.x2;
        if (gap < 0) gap = 0;
        int32_t side = vertical ? LV_MAX(a.x1 - fa.x2, fa.x1 - a.x2) : LV_MAX(a.y1 - fa.y2, fa.y1 - a.y2);
        if (side < 0) side = 0;
        int32_t across = vertical ? LV_ABS(cx - fx) : LV_ABS(cy - fy);
        int32_t score = 8 * gap + 4 * side + across;
        if (score < best_score) {
            best_score = score;
            best = o;
        }
    }
    if (best) lv_group_focus_obj(best);
}

// A navigation key: the screen gets the first chance, then the common handling (the
// arrows move the focus, the center button presses, Stop goes back)
static void nav_key(uint32_t key)
{
    if (s_nokbd) {
        nokbd_dismiss();
        return;
    }
    lv_group_t *g = lv_group_get_default();
    lv_obj_t *f = g ? lv_group_get_focused(g) : NULL;
    bool on_keyboard = f && lv_obj_check_type(f, &lv_keyboard_class);
    if (dialog_open()) {
        // A dialog takes the keys: Stop closes it, the arrows move and the center picks in it
        if (key == LV_KEY_ESC) {
            dialog_close();
            return;
        }
    } else if (s_cur < SCR_COUNT && s_screens[s_cur]->key && s_screens[s_cur]->key(key)) {
        return;
    }
    if (key == LV_KEY_ESC) {
        if (s_cur != SCR_HOME) gui_show(SCR_HOME);
        return;
    }
    // Arrows move the focus; on an on-screen keyboard (Wi-Fi) they move between its keys
    bool arrow = key == LV_KEY_LEFT || key == LV_KEY_RIGHT || key == LV_KEY_UP || key == LV_KEY_DOWN;
    if (arrow && !on_keyboard) {
        if (g) focus_toward(g, key);
        return;
    }
    if (!s_pending_key && !s_key_down) s_pending_key = key;
}

#if GUI_PERF
static lv_obj_t *s_btn_toast;
static uint32_t s_btn_toast_ms;

static void unknown_button(uint8_t note)
{
    if (!s_btn_toast) {
        s_btn_toast = theme_rect(lv_layer_top(), 200, 2, 116, 16, COL_SURFACE2, 8);
        lv_obj_center(theme_label(s_btn_toast, FONT_10, COL_DIM, ""));
    }
    char buf[24];
    snprintf(buf, sizeof(buf), "button %d", note);
    theme_set_text(lv_obj_get_child(s_btn_toast, 0), buf);
    lv_obj_remove_flag(s_btn_toast, LV_OBJ_FLAG_HIDDEN);
    s_btn_toast_ms = gui_now_ms();
}

static void unknown_button_frame(uint32_t now)
{
    if (s_btn_toast && !lv_obj_has_flag(s_btn_toast, LV_OBJ_FLAG_HIDDEN) && now - s_btn_toast_ms > 2000) {
        lv_obj_add_flag(s_btn_toast, LV_OBJ_FLAG_HIDDEN);
    }
}

#endif

static void transport_button(uint8_t status, uint8_t d1, uint8_t d2)
{
    bool on = (status & 0xF0) == 0x90 && d2 > 0;
    if (!on) {
        if ((status & 0xF0) != 0x80 && (status & 0xF0) != 0x90) {
            ESP_LOGI(TAG, "keyboard button message %02x %02x %02x (not Mackie)", status, d1, d2);
        }
        return;
    }
    switch (d1) {
    case MCU_LEFT: case MCU_REWIND: nav_key(LV_KEY_LEFT); break;
    case MCU_RIGHT: case MCU_FFWD: nav_key(LV_KEY_RIGHT); break;
    case MCU_UP: nav_key(LV_KEY_UP); break;
    case MCU_DOWN: nav_key(LV_KEY_DOWN); break;
    case MCU_ZOOM: case MCU_SCRUB: nav_key(LV_KEY_ENTER); break;   // confirm: the arrows' center
    case MCU_STOP: nav_key(LV_KEY_ESC); break;
    case MCU_PLAY:
        // Play: pause and go on while a song (or a Beetles round) plays; elsewhere the same
        // as the button between the arrows (confirm)
        if ((s_cur == SCR_PLAY || s_cur == SCR_BEETLES) && !s_nokbd && s_screens[s_cur]->key &&
            s_screens[s_cur]->key(GUI_KEY_PLAY)) {
            break;
        }
        nav_key(LV_KEY_ENTER);
        break;
    case MCU_RECORD:
        break;
    default:
        // Not mapped: logged (and shown in debug builds, so a new mapping is easy)
        ESP_LOGI(TAG, "keyboard button note %d", d1);
#if GUI_PERF
        unknown_button(d1);
#endif
        break;
    }
}

// --------------------------------------------------------------------------- screens

void gui_show(scr_id_t id)
{
    if (id >= SCR_COUNT) return;
    library_settings_flush();          // what was kept in RAM while playing
    dialog_close();
    // Kept for the next start (only a loaded song: a failed load keeps the old choice)
    if (g_gui.song_loaded) library_set_last_choice(g_gui.song_name, (uint8_t)g_gui.mode);
    gui_modal_end();
    if (s_cur < SCR_COUNT && s_screens[s_cur]->leave) s_screens[s_cur]->leave();
    // A key press in progress must not release onto the new screen (it would click there)
    if (s_keypad) lv_indev_reset(s_keypad, NULL);

    lv_obj_t *old = lv_screen_active();
    lv_group_t *old_group = s_group;
    s_group = lv_group_create();
    lv_group_set_default(s_group);
    lv_indev_set_group(s_keypad, s_group);

    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_remove_style_all(scr);
    // Inherited by widgets that set no font (text areas): ours has Cyrillic and č ć đ š ž
    lv_obj_set_style_text_font(scr, FONT_12, 0);
    lv_obj_set_style_bg_color(scr, COL_BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    s_cur = id;
    s_screens[id]->create(scr);
    lv_screen_load(scr);
    if (old) lv_obj_delete(old);
    if (old_group) lv_group_delete(old_group);
    s_pending_key = 0;
    s_key_down = false;
}

bool gui_select_song(int idx)
{
    song_t s;
    song_status_t st;
    if (library_load(idx, &s, &st) != SONG_OK) {
        ESP_LOGW(TAG, "cannot load song %d: %s", idx, st.msg);
        return false;
    }
    if (g_gui.run_valid) {          // the run points into the old song
        practice_free(&g_gui.run);
        g_gui.run_valid = false;
    }
    if (g_gui.song_loaded) song_free(&g_gui.song);
    g_gui.song = s;
    g_gui.song_loaded = true;
    g_gui.song_idx = idx;
    strlcpy(g_gui.song_name, library_get(idx)->name, sizeof(g_gui.song_name));
    return true;
}

void gui_start_mode(practice_mode_t mode)
{
    g_gui.mode = mode;
    if (mode != PRACTICE_FREE && !g_gui.song_loaded) {
        g_gui.after_songs = SCR_PLAY;
        gui_show(SCR_SONGS);
        return;
    }
    gui_show(SCR_PLAY);
}

void gui_open_wifi_settings(void)
{
    g_gui.open_wifi = true;
    gui_show(SCR_SETTINGS);
}

bool gui_song_in_use(const char *name)
{
    return (s_cur == SCR_PLAY || s_cur == SCR_NAME) && g_gui.song_loaded && strcmp(g_gui.song_name, name) == 0;
}

bool gui_playing(void)
{
    return s_cur == SCR_PLAY;
}

void gui_progress_reset(void)
{
    g_gui.prev_best = -1;
    g_gui.prev_record = 0;
    g_gui.prev_holder[0] = '\0';
    g_gui.new_record = false;
    if (s_cur == SCR_SUMMARY || s_cur == SCR_BEETLES) gui_show(s_cur);   // drawn again without them
    else gui_library_changed();
}

scr_id_t gui_current(void)
{
    return s_cur;
}

void gui_set_instrument(int idx)
{
    midi_post(0xC0, (uint8_t)idx, 0);
    app_settings_t s = *library_settings();
    if (s.instrument != idx) {
        s.instrument = (uint8_t)idx;
        // Where something plays (a song, a Beetles round, the course): kept in RAM and
        // written when the screen changes (gui_show), as a flash write now gaps the audio
        if (s_cur == SCR_PLAY || s_cur == SCR_BEETLES || s_cur == SCR_COURSE) library_settings_save_later(&s);
        else library_settings_save(&s);
    }
}

// --------------------------------------------------------------------------- task

static void gui_task(void *arg)
{
    uint32_t last_frame = 0;
    s_kbd_lost_ms = gui_now_ms();
    // The song and mode of last time (also after the restart that applies Wi-Fi)
    char last[LIBRARY_NAME_LEN];
    uint8_t mode;
    library_last_choice(last, sizeof(last), &mode);
    g_gui.mode = (practice_mode_t)mode;
    // Not after a crash: if that song is what crashes, the next start must not again
    esp_reset_reason_t why = esp_reset_reason();
    bool crashed = why == ESP_RST_PANIC || why == ESP_RST_INT_WDT || why == ESP_RST_TASK_WDT || why == ESP_RST_WDT;
    int idx = last[0] && !crashed ? library_find(last) : -1;
    if (idx >= 0) gui_select_song(idx);
    gui_show(SCR_SPLASH);                // the start-up check, then Home
    while (1) {
        uint32_t now = gui_now_ms();
        gui_event_t e;
        while (xQueueReceive(s_events, &e, 0) == pdTRUE) {
            if (e.type == EV_CALL) {
                e.fn(e.arg);
                xSemaphoreGive(e.done);
            } else if (e.type == EV_KEY) {
                nav_key(e.key);
            } else if (e.cable == 1) {
                transport_button(e.status, e.d1, e.d2);
            } else if (s_nokbd && (e.status & 0xF0) == 0x90 && e.d2 > 0) {
                nokbd_dismiss();                 // someone plays (web page keys): let them
            } else if (s_cur < SCR_COUNT && s_screens[s_cur]->midi) {
                s_screens[s_cur]->midi(e.status, e.d1, e.d2, e.t_ms);
            }
        }
        if (now - last_frame >= FRAME_MS) {
            last_frame = now;
            nokbd_frame(now);
            vol_frame(now);
            toast_frame(now);
            dialog_frame(now);
#if GUI_PERF
            unknown_button_frame(now);
#endif
#if GUI_PERF
            perf_frame(now);
#endif
#if MIDI_MONITOR
            monitor_frame();
#endif
            if (s_cur < SCR_COUNT && s_screens[s_cur]->frame) s_screens[s_cur]->frame(now);
        }
        lv_timer_handler();
        if (s_shot_req) take_screenshot();
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

// Without a display: the web page's requests for the song library and settings
// (gui_run) are still served here (the instrument plays on its own)
static void fallback_task(void *arg)
{
    while (1) {
        gui_event_t e;
        if (xQueueReceive(s_events, &e, portMAX_DELAY) == pdTRUE && e.type == EV_CALL) {
            e.fn(e.arg);
            xSemaphoreGive(e.done);
        }
    }
}

// The event queue in PSRAM (3.6 KB that internal RAM can spare less): only tasks use it
// (USB, timers, the web server), never an interrupt
static QueueHandle_t events_create(void)
{
    QueueHandle_t q = xQueueCreateWithCaps(EVENT_QUEUE_LEN, sizeof(gui_event_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return q ? q : xQueueCreate(EVENT_QUEUE_LEN, sizeof(gui_event_t));
}

static void start_fallback(void)
{
    if (!s_events) s_events = events_create();
    xTaskCreatePinnedToCore(fallback_task, "gui_jobs", 6144, NULL, 3, NULL, 0);
}

esp_err_t gui_start(void)
{
#if GUI_NO_DISPLAY
    // A diagnostic build: the display stays unused (powered, never set up: white), as
    // if it had failed; the instrument plays on
    ESP_LOGW(TAG, "GUI_NO_DISPLAY: no display this build");
    start_fallback();
    return ESP_ERR_NOT_SUPPORTED;
#endif
    esp_err_t err = lcd_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "display init failed: %s (instrument still plays)", esp_err_to_name(err));
        start_fallback();
        return err;
    }
    if (touch_init() != ESP_OK) ESP_LOGW(TAG, "no touch controller");
    touch_cal_t cal;
    if (library_touch_cal(&cal)) touch_set_calibration(&cal);
    i18n_set_lang((i18n_lang_t)library_lang());

    lv_init();
    lv_tick_set_cb(tick_cb);
    s_disp = lv_display_create(LCD_W, LCD_H);
    lv_display_set_color_format(s_disp, LV_COLOR_FORMAT_RGB565);
    size_t buf_bytes = LCD_W * DRAW_LINES * 2;
    void *b1 = heap_caps_malloc(buf_bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    void *b2 = heap_caps_malloc(buf_bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!b1 || !b2) {
        heap_caps_free(b1);
        heap_caps_free(b2);
        buf_bytes = LCD_W * DRAW_LINES_MIN * 2;
        b1 = heap_caps_malloc(buf_bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
        b2 = heap_caps_malloc(buf_bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    }
    ESP_LOGI(TAG, "draw buffers 2 x %u lines, internal RAM left %u KB", (unsigned)(buf_bytes / (LCD_W * 2)),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
    if (!b1 || !b2) {
        ESP_LOGE(TAG, "no memory for draw buffers");
        start_fallback();
        return ESP_ERR_NO_MEM;
    }
    lv_display_set_buffers(s_disp, b1, b2, buf_bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(s_disp, flush_cb);
    lv_display_set_flush_wait_cb(s_disp, flush_wait_cb);
#if GUI_PERF
    lv_display_add_event_cb(s_disp, render_event_cb, LV_EVENT_RENDER_START, NULL);
    lv_display_add_event_cb(s_disp, render_event_cb, LV_EVENT_RENDER_READY, NULL);
#endif

    s_touch = lv_indev_create();
    lv_indev_set_type(s_touch, LV_INDEV_TYPE_POINTER);
    // Long presses (the key strip's hints toggle) need a deliberate hold, not a resting palm
    lv_indev_set_long_press_time(s_touch, 900);
    lv_indev_set_read_cb(s_touch, touch_cb);
    s_keypad = lv_indev_create();
    lv_indev_set_type(s_keypad, LV_INDEV_TYPE_KEYPAD);
    lv_indev_set_read_cb(s_keypad, keypad_cb);

    s_events = events_create();
    s_shot_done = xSemaphoreCreateBinary();
    s_shot_lock = xSemaphoreCreateMutex();
    // A stored instrument that no longer exists (no piano bank now): the first one
    int instr = library_settings()->instrument;
    midi_post(0xC0, (uint8_t)(instr < synth_patch_count() ? instr : 0), 0);

    xTaskCreatePinnedToCore(gui_task, "gui", 8192, NULL, 4, NULL, 0);
    ESP_LOGI(TAG, "GUI started");
    return ESP_OK;
}
