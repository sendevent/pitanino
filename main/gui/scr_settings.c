// Settings: practice options (stored in NVS), instrument, Wi-Fi network, credits.
//
// Switch rows toggle on select. Stepper and segmented rows enter an edit mode on
// select: next/prev (arrows, BOOT short) change the value, select or back leave it.
// The key hint chips (one per mode) work the same, except that next/prev move a
// cursor over the chips, select toggles the one under it, and moving past either
// end (or back) leaves.
// Touch works directly on the -/+ buttons and segments. Wi-Fi opens an editor with
// an on-screen keyboard (touch only; the web page can set it too).

#include <stdio.h>
#include <string.h>
#include "esp_system.h"

#include "app_state.h"
#include "library.h"
#include "synth.h"
#include "gui_internal.h"
#include "theme.h"
#include "widgets.h"

typedef enum {
    ROW_TEMPO, ROW_HANDS, ROW_WAIT, ROW_VIEW, ROW_COUNTIN, ROW_AUTOPLAY, ROW_HINTS, ROW_INSTRUMENT, ROW_WIFI, ROW_TOUCH,
    ROW_COUNT
} row_t;
typedef enum { KIND_STEPPER, KIND_SEGMENTS, KIND_SWITCH, KIND_CHIPS, KIND_LINK } kind_t;

static const struct {
    const char *label;
    kind_t kind;
} s_rows[ROW_COUNT] = {
    [ROW_TEMPO] = {"Tempo", KIND_STEPPER},
    [ROW_HANDS] = {"Hands", KIND_SEGMENTS},
    [ROW_WAIT] = {"Wait for notes", KIND_SWITCH},
    [ROW_VIEW] = {"Notes as", KIND_SEGMENTS},
    [ROW_COUNTIN] = {"Count-in", KIND_SWITCH},
    [ROW_AUTOPLAY] = {"Other hand plays along", KIND_SWITCH},
    [ROW_HINTS] = {"Key hints", KIND_CHIPS},
    [ROW_INSTRUMENT] = {"Sound", KIND_STEPPER},
    [ROW_WIFI] = {"Wi-Fi", KIND_LINK},
    [ROW_TOUCH] = {"Touch screen", KIND_LINK},
};

static lv_obj_t *s_row[ROW_COUNT];
static lv_obj_t *s_right[ROW_COUNT];      // value area of each row, rebuilt by refresh()
static int s_editing = -1;
static int s_cursor;                      // chip under the cursor while editing the hints
static lv_obj_t *s_scr;                   // this screen (not yet active while create() runs)
static lv_obj_t *s_wifi_panel, *s_ssid_ta, *s_pass_ta, *s_kb;

static void change(row_t row, int dir);
static void refresh(void);

static void refresh_async(void *arg)
{
    refresh();
}

// From a value widget's own event: the refresh rebuilds (deletes) it, so do it later
static void refresh_later(void)
{
    lv_async_call_cancel(refresh_async, NULL);
    lv_async_call(refresh_async, NULL);
}

// --------------------------------------------------------------------------- value widgets

static void minus_clicked(lv_event_t *e)
{
    change((row_t)(intptr_t)lv_event_get_user_data(e), -1);
    refresh_later();
}

static void plus_clicked(lv_event_t *e)
{
    change((row_t)(intptr_t)lv_event_get_user_data(e), 1);
    refresh_later();
}

static void segment_clicked(lv_event_t *e)
{
    int v = (int)(intptr_t)lv_event_get_user_data(e);
    row_t row = (row_t)(v >> 4);
    int idx = v & 15;
    app_settings_t s = *library_settings();
    if (row == ROW_HANDS) {
        static const uint8_t hands[3] = {PRACTICE_HAND_LEFT, PRACTICE_HANDS_BOTH, PRACTICE_HAND_RIGHT};
        s.hands = hands[idx];
    } else {
        s.view = (uint8_t)idx;
    }
    library_settings_save(&s);
    refresh_later();
}

static lv_obj_t *small_button(lv_obj_t *parent, const char *sym, lv_event_cb_t cb, row_t row)
{
    lv_obj_t *b = theme_rect(parent, 0, 0, 22, 22, COL_SURFACE2, 6);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(b, 4);
    lv_obj_center(theme_label(b, FONT_12, COL_TEXT, sym));
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, (void *)(intptr_t)row);
    return b;
}

static void stepper(lv_obj_t *box, row_t row, const char *value, int value_w)
{
    small_button(box, LV_SYMBOL_MINUS, minus_clicked, row);
    lv_obj_t *v = theme_label(box, FONT_14, COL_TEAL, value);
    lv_obj_set_width(v, value_w);
    lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(v, LV_LABEL_LONG_DOT);
    small_button(box, LV_SYMBOL_PLUS, plus_clicked, row);
}

static void segments(lv_obj_t *box, row_t row, const char *const *names, int n, int selected)
{
    lv_obj_t *seg = theme_rect(box, 0, 0, LV_SIZE_CONTENT, 24, COL_BAR, 7);
    lv_obj_set_flex_flow(seg, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(seg, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(seg, 2, 0);
    for (int i = 0; i < n; i++) {
        bool on = i == selected;
        lv_obj_t *o = theme_rect(seg, 0, 0, LV_SIZE_CONTENT, 20, on ? COL_SKY : COL_BAR, 6);
        lv_obj_set_style_pad_hor(o, 8, 0);
        lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_t *l = theme_label(o, FONT_12, on ? COL_BG : COL_DIM, names[i]);
        lv_obj_center(l);
        lv_obj_add_event_cb(o, segment_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)((row << 4) | i));
    }
}

static void toggle(lv_obj_t *box, bool on)
{
    lv_obj_t *t = theme_rect(box, 0, 0, 32, 18, on ? COL_TEAL : COL_LINE, 9);
    theme_rect(t, on ? 16 : 2, 2, 14, 14, on ? COL_TEXT : COL_DIM, LV_RADIUS_CIRCLE);
}

static const practice_mode_t s_hint_mode[3] = {PRACTICE_FOLLOW, PRACTICE_TRAIN, PRACTICE_GAME};

static void toggle_hint(int i)
{
    library_set_hint_modes(library_hint_modes() ^ (uint8_t)(1 << s_hint_mode[i]));
}

static void chip_clicked(lv_event_t *e)
{
    toggle_hint((int)(intptr_t)lv_event_get_user_data(e));
    refresh_later();
}

static void hint_chips(lv_obj_t *box, bool editing)
{
    static const char *const names[3] = {"Follow", "Train", "Game"};
    uint8_t mask = library_hint_modes();
    for (int i = 0; i < 3; i++) {
        bool on = mask & (1 << s_hint_mode[i]);
        lv_color_t c = theme_mode_color(s_hint_mode[i]);
        lv_obj_t *o = theme_rect(box, 0, 0, LV_SIZE_CONTENT, 20, on ? c : COL_BAR, 10);
        lv_obj_set_style_pad_hor(o, 7, 0);
        lv_obj_set_style_border_color(o, c, 0);
        lv_obj_set_style_border_width(o, on ? 0 : 1, 0);
        lv_obj_set_style_outline_color(o, COL_SUN, 0);
        lv_obj_set_style_outline_width(o, editing && i == s_cursor ? 2 : 0, 0);
        lv_obj_set_style_outline_pad(o, 1, 0);
        lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(o, 3);
        lv_obj_center(theme_label(o, FONT_12, on ? COL_BG : COL_DIM, names[i]));
        lv_obj_add_event_cb(o, chip_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
}

static void refresh(void)
{
    const app_settings_t *s = library_settings();
    char buf[48];
    for (int r = 0; r < ROW_COUNT; r++) {
        lv_obj_t *box = s_right[r];
        if (!box) continue;
        lv_obj_clean(box);
        switch ((row_t)r) {
        case ROW_TEMPO:
            snprintf(buf, sizeof(buf), "%d%%", s->tempo_pct);
            stepper(box, ROW_TEMPO, buf, 52);
            break;
        case ROW_HANDS: {
            static const char *const names[3] = {"Left", "Both", "Right"};
            int sel = s->hands == PRACTICE_HAND_LEFT ? 0 : s->hands == PRACTICE_HAND_RIGHT ? 2 : 1;
            segments(box, ROW_HANDS, names, 3, sel);
            break;
        }
        case ROW_WAIT: toggle(box, s->wait_for_notes); break;
        case ROW_VIEW: {
            static const char *const names[3] = {"Auto", "Score", "Roll"};
            segments(box, ROW_VIEW, names, 3, s->view);
            break;
        }
        case ROW_COUNTIN: toggle(box, s->count_in); break;
        case ROW_AUTOPLAY: toggle(box, s->autoplay_other_hand); break;
        case ROW_HINTS: hint_chips(box, s_editing == ROW_HINTS); break;
        case ROW_INSTRUMENT: stepper(box, ROW_INSTRUMENT, synth_patch_name(g_state.instrument), 96); break;
        case ROW_WIFI: {
            switch (g_state.wifi_state) {
            case WIFI_STATE_UP: snprintf(buf, sizeof(buf), "%s", g_state.wifi_ip); break;
            case WIFI_STATE_CONNECTING: snprintf(buf, sizeof(buf), "connecting"); break;
            case WIFI_STATE_SKIPPED: snprintf(buf, sizeof(buf), "off: power"); break;
            default: snprintf(buf, sizeof(buf), "%s", s->wifi_ssid[0] ? "set, not running" : "not set"); break;
            }
            theme_label(box, FONT_14, g_state.wifi_state == WIFI_STATE_UP ? COL_TEAL : COL_DIM, buf);
            theme_label(box, FONT_14, COL_DIM, LV_SYMBOL_RIGHT);
            break;
        }
        case ROW_TOUCH: {
            touch_cal_t cal;
            theme_label(box, FONT_14, COL_DIM, library_touch_cal(&cal) ? "calibrate" : "not calibrated");
            theme_label(box, FONT_14, COL_DIM, LV_SYMBOL_RIGHT);
            break;
        }
        default: break;
        }
    }
    for (int r = 0; r < ROW_COUNT; r++) {
        if (!s_row[r]) continue;
        lv_obj_set_style_border_width(s_row[r], r == s_editing ? 2 : 0, 0);
    }
}

// --------------------------------------------------------------------------- changes

static void change(row_t row, int dir)
{
    app_settings_t s = *library_settings();
    switch (row) {
    case ROW_TEMPO: {
        int t = s.tempo_pct + dir * 10;
        s.tempo_pct = (uint8_t)(t < 40 ? 40 : t > 150 ? 150 : t);
        break;
    }
    case ROW_HANDS: {
        static const uint8_t order[3] = {PRACTICE_HAND_LEFT, PRACTICE_HANDS_BOTH, PRACTICE_HAND_RIGHT};
        int i = s.hands == PRACTICE_HAND_LEFT ? 0 : s.hands == PRACTICE_HAND_RIGHT ? 2 : 1;
        s.hands = order[(i + 3 + dir) % 3];
        break;
    }
    case ROW_VIEW: s.view = (uint8_t)((s.view + 3 + dir) % 3); break;
    case ROW_INSTRUMENT: {
        int n = synth_patch_count();
        gui_set_instrument((g_state.instrument + n + dir) % n);   // saves the settings itself
        return;
    }
    default: return;
    }
    library_settings_save(&s);
}

// --------------------------------------------------------------------------- Wi-Fi editor

static void close_wifi(void)
{
    // Rebuild the screen: restores the rows' focus order and drops the panel's pointers
    s_wifi_panel = s_kb = s_ssid_ta = s_pass_ta = NULL;
    gui_show(SCR_SETTINGS);
}

static void wifi_save_clicked(lv_event_t *e)
{
    app_settings_t s = *library_settings();
    strlcpy(s.wifi_ssid, lv_textarea_get_text(s_ssid_ta), sizeof(s.wifi_ssid));
    strlcpy(s.wifi_pass, lv_textarea_get_text(s_pass_ta), sizeof(s.wifi_pass));
    library_settings_save(&s);
    esp_restart();   // Wi-Fi starts at boot (with the brownout guard), so restart to apply
}

static void wifi_cancel_clicked(lv_event_t *e)
{
    close_wifi();
}

static void ta_focused(lv_event_t *e)
{
    if (s_kb) lv_keyboard_set_textarea(s_kb, lv_event_get_target(e));
}

static lv_obj_t *text_area(lv_obj_t *parent, int y, const char *placeholder, const char *text, int max)
{
    lv_obj_t *ta = lv_textarea_create(parent);
    lv_textarea_set_one_line(ta, true);
    lv_textarea_set_placeholder_text(ta, placeholder);
    lv_textarea_set_text(ta, text);
    lv_textarea_set_max_length(ta, max);
    lv_obj_set_pos(ta, 6, y);
    lv_obj_set_size(ta, 196, 34);
    lv_obj_set_style_bg_color(ta, COL_SURFACE, 0);
    lv_obj_set_style_text_color(ta, COL_TEXT, 0);
    lv_obj_set_style_border_color(ta, COL_LINE, 0);
    lv_obj_set_style_border_color(ta, COL_SUN, LV_STATE_FOCUSED);
    lv_obj_add_event_cb(ta, ta_focused, LV_EVENT_FOCUSED, NULL);
    lv_group_t *g = lv_group_get_default();
    if (g) lv_group_add_obj(g, ta);
    return ta;
}

static void open_wifi(void)
{
    const app_settings_t *s = library_settings();
    // Keys move only within the panel while it is open
    lv_group_t *g = lv_group_get_default();
    if (g) lv_group_remove_all_objs(g);
    s_editing = -1;
    s_wifi_panel = theme_rect(s_scr, 0, 0, 320, 240, COL_BG, 0);
    lv_obj_add_flag(s_wifi_panel, LV_OBJ_FLAG_CLICKABLE);

    s_ssid_ta = text_area(s_wifi_panel, 4, "Wi-Fi name (2.4 GHz)", s->wifi_ssid, 32);
    s_pass_ta = text_area(s_wifi_panel, 42, "password", s->wifi_pass, 64);
    lv_textarea_set_password_mode(s_pass_ta, true);

    lv_obj_t *ok = theme_button(s_wifi_panel, COL_TEAL);
    lv_obj_set_pos(ok, 210, 4);
    lv_obj_set_size(ok, 104, 34);
    lv_obj_center(theme_label(ok, FONT_12, COL_BG, "Save + restart"));
    lv_obj_add_event_cb(ok, wifi_save_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *cancel = theme_button(s_wifi_panel, COL_SURFACE2);
    lv_obj_set_pos(cancel, 210, 42);
    lv_obj_set_size(cancel, 104, 34);
    lv_obj_center(theme_label(cancel, FONT_12, COL_TEXT, "Cancel"));
    lv_obj_add_event_cb(cancel, wifi_cancel_clicked, LV_EVENT_CLICKED, NULL);

    s_kb = lv_keyboard_create(s_wifi_panel);
    lv_obj_set_size(s_kb, 320, 156);
    lv_obj_align(s_kb, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_keyboard_set_textarea(s_kb, s_ssid_ta);
    lv_group_focus_obj(s_ssid_ta);
}

// --------------------------------------------------------------------------- rows

static void row_clicked(lv_event_t *e)
{
    row_t row = (row_t)(intptr_t)lv_event_get_user_data(e);
    app_settings_t s = *library_settings();
    // A tap on another row ends the edit mode of the one being edited
    if (s_editing >= 0 && s_editing != (int)row) s_editing = -1;
    switch (s_rows[row].kind) {
    case KIND_SWITCH:
        if (row == ROW_WAIT) s.wait_for_notes = !s.wait_for_notes;
        else if (row == ROW_COUNTIN) s.count_in = !s.count_in;
        else s.autoplay_other_hand = !s.autoplay_other_hand;
        library_settings_save(&s);
        refresh();
        break;
    case KIND_LINK:
        if (row == ROW_TOUCH) gui_show(SCR_TOUCH_CAL);
        else open_wifi();
        break;
    case KIND_CHIPS:
        s_editing = s_editing == (int)row ? -1 : (int)row;
        s_cursor = 0;
        refresh();
        break;
    default:
        // Steppers and segments: select enters / leaves the edit mode
        s_editing = s_editing == (int)row ? -1 : (int)row;
        refresh();
        break;
    }
}

static void back_clicked(lv_event_t *e)
{
    gui_show(SCR_HOME);
}

static void create(lv_obj_t *scr)
{
    s_scr = scr;
    s_wifi_panel = NULL;
    s_kb = NULL;
    s_editing = -1;
    memset(s_row, 0, sizeof(s_row));
    memset(s_right, 0, sizeof(s_right));
    lv_obj_t *hdr = header_create(scr, "Settings", back_clicked, NULL);
    if (g_gui.song_loaded) {
        lv_obj_t *t = theme_label(hdr, FONT_12, COL_DIM, g_gui.song.title);
        lv_obj_set_width(t, 150);
        lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_RIGHT, 0);
        lv_label_set_long_mode(t, LV_LABEL_LONG_DOT);
        lv_obj_align(t, LV_ALIGN_RIGHT_MID, -8, 0);
    }

    lv_obj_t *list = theme_box(scr);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(list, 0, HEADER_H + 2);
    lv_obj_set_size(list, 320, 240 - HEADER_H - 2);
    lv_obj_set_style_pad_left(list, 8, 0);
    lv_obj_set_style_pad_ver(list, 3, 0);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, 3, 0);
    lv_obj_set_style_width(list, 3, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(list, COL_SCROLL, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(list, LV_OPA_COVER, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_right(list, 2, LV_PART_SCROLLBAR);

    for (int i = 0; i < ROW_COUNT; i++) {
        lv_obj_t *row = theme_button(list, COL_SURFACE);
        lv_obj_set_size(row, 304, 30);
        lv_obj_set_style_radius(row, 8, 0);
        lv_obj_set_style_outline_pad(row, 1, LV_STATE_FOCUSED);
        lv_obj_set_style_border_color(row, COL_SKY, 0);
        lv_obj_add_flag(row, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
        lv_obj_t *l = theme_label(row, FONT_14, COL_TEXT, s_rows[i].label);
        lv_obj_align(l, LV_ALIGN_LEFT_MID, 10, 0);
        lv_obj_t *box = theme_box(row);
        lv_obj_set_size(box, LV_SIZE_CONTENT, 26);
        lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(box, 6, 0);
        lv_obj_align(box, LV_ALIGN_RIGHT_MID, -6, 0);
        lv_obj_add_event_cb(row, row_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        s_row[i] = row;
        s_right[i] = box;
    }
    lv_obj_t *credits = theme_label(list, FONT_10, COL_MUTE,
                                    "Piano: Piano in 162 by Ivy Audio (ivyaudio.com).\n"
                                    "Music symbols: Noto Music (SIL OFL). UI: LVGL.");
    lv_obj_set_width(credits, 300);
    refresh();
    lv_group_focus_obj(s_row[ROW_TEMPO]);
    if (g_gui.open_wifi) {
        g_gui.open_wifi = false;
        open_wifi();
    }
}

static bool key(uint32_t k)
{
    if (s_wifi_panel) {
        if (k == LV_KEY_ESC) {
            close_wifi();
            return true;
        }
        return false;
    }
    if (s_editing < 0) return false;
    if (s_rows[s_editing].kind == KIND_CHIPS) {
        int dir = k == LV_KEY_NEXT || k == LV_KEY_RIGHT || k == LV_KEY_DOWN ? 1
                : k == LV_KEY_PREV || k == LV_KEY_LEFT || k == LV_KEY_UP ? -1 : 0;
        if (k == LV_KEY_ENTER) toggle_hint(s_cursor);
        s_cursor += dir;
        if (k == LV_KEY_ESC || s_cursor < 0 || s_cursor > 2) s_editing = -1;
        refresh();
        return true;
    }
    switch (k) {
    case LV_KEY_NEXT:
    case LV_KEY_RIGHT:
    case LV_KEY_UP:
        change((row_t)s_editing, 1);
        refresh();
        return true;
    case LV_KEY_PREV:
    case LV_KEY_LEFT:
    case LV_KEY_DOWN:
        change((row_t)s_editing, -1);
        refresh();
        return true;
    case LV_KEY_ENTER:
    case LV_KEY_ESC:
        s_editing = -1;
        refresh();
        return true;
    default:
        return true;
    }
}

static void frame(uint32_t now)
{
    // The instrument can change from the keyboard (Program Change), Wi-Fi can come up
    static int last_instr = -1, last_wifi = -1;
    if ((g_state.instrument != last_instr || (int)g_state.wifi_state != last_wifi) && !s_wifi_panel) {
        last_instr = g_state.instrument;
        last_wifi = g_state.wifi_state;
        refresh();
    }
}

static void leave(void)
{
    lv_async_call_cancel(refresh_async, NULL);
    memset(s_row, 0, sizeof(s_row));
    memset(s_right, 0, sizeof(s_right));
    s_wifi_panel = s_kb = s_ssid_ta = s_pass_ta = NULL;
    s_scr = NULL;
}

const gui_screen_t scr_settings = {.create = create, .frame = frame, .key = key, .leave = leave};
