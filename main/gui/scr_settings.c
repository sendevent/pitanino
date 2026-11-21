// Settings: practice options (stored in NVS), instrument, Wi-Fi network, credits.
//
// Switch rows toggle on select. Stepper and segmented rows enter an edit mode on
// select: the arrows change the value, select or back leave it.
// The key hint chips (one per mode) work the same, except that next/prev move a
// cursor over the chips, select toggles the one under it, and moving past either
// end (or back) leaves.
// Touch works directly on the -/+ buttons and segments. Wi-Fi opens an editor with
// an on-screen keyboard (touch only; the web page can set it too) and a list of the
// networks around to pick the name from.

#include <stdio.h>
#include <string.h>
#include "esp_system.h"

#include "app_state.h"
#include "library.h"
#include "net_log.h"
#include "synth.h"
#include "gui_internal.h"
#include "theme.h"
#include "views.h"
#include "widgets.h"
#include "uiutil.h"

typedef enum {
    ROW_TEMPO, ROW_HANDS, ROW_PATIENCE, ROW_METRO, ROW_METRO_BPM, ROW_VIEW, ROW_COUNTIN, ROW_AUTOPLAY, ROW_HINTS, ROW_GAME_LEVEL, ROW_GAME_SOUNDS,
    ROW_SPEEDUP, ROW_INSTRUMENT, ROW_PLAYER, ROW_LANG, ROW_NOTES,
    ROW_WIFI_ON, ROW_WIFI, ROW_TOUCH,
    ROW_COUNT
} row_t;
typedef enum { KIND_STEPPER, KIND_SEGMENTS, KIND_SWITCH, KIND_CHIPS, KIND_LINK } kind_t;

static const struct {
    i18n_str_t label;
    kind_t kind;
} s_rows[ROW_COUNT] = {
    [ROW_TEMPO] = {S_TEMPO, KIND_STEPPER},
    [ROW_HANDS] = {S_HANDS, KIND_SEGMENTS},
    [ROW_PATIENCE] = {S_TRAIN_WAITS, KIND_STEPPER},
    [ROW_METRO] = {S_METRONOME, KIND_SEGMENTS},
    [ROW_METRO_BPM] = {S_METRO_TEMPO, KIND_STEPPER},
    [ROW_VIEW] = {S_NOTES_AS, KIND_SEGMENTS},
    [ROW_COUNTIN] = {S_COUNT_IN, KIND_SWITCH},
    [ROW_AUTOPLAY] = {S_OTHER_HAND, KIND_SWITCH},
    [ROW_HINTS] = {S_KEY_HINTS, KIND_CHIPS},
    [ROW_GAME_LEVEL] = {S_GAME_LEVEL, KIND_SEGMENTS},
    [ROW_GAME_SOUNDS] = {S_GAME_SOUNDS, KIND_SWITCH},
    [ROW_SPEEDUP] = {S_SPEED_UP, KIND_SWITCH},
    [ROW_INSTRUMENT] = {S_SOUND_ROW, KIND_STEPPER},
    [ROW_PLAYER] = {S_PLAYER_NAME, KIND_LINK},
    [ROW_LANG] = {S_LANGUAGE, KIND_SEGMENTS},
    [ROW_NOTES] = {S_NOTE_NAMES, KIND_SEGMENTS},
    [ROW_WIFI_ON] = {S_USE_WIFI, KIND_SWITCH},
    [ROW_WIFI] = {S_WIFI, KIND_LINK},
    [ROW_TOUCH] = {S_TOUCH_SCREEN, KIND_LINK},
};

// After a language change the screen is built again (every text), with the focus
// (and the edit mode, when it came from keys) back on this row
static int s_rebuild_row = -1;
static bool s_rebuild_editing;

static void rebuild_async(void *arg)
{
    gui_show(SCR_SETTINGS);
}

static void set_language(int lang, bool editing)
{
    if (lang == (int)i18n_lang()) return;
    library_set_lang((uint8_t)lang);
    i18n_set_lang((i18n_lang_t)lang);
    s_rebuild_row = ROW_LANG;
    s_rebuild_editing = editing;
    lv_async_call(rebuild_async, NULL);
}

static lv_obj_t *s_row[ROW_COUNT];
static lv_obj_t *s_right[ROW_COUNT];      // value area of each row, rebuilt by refresh()
static int s_editing = -1;
static int s_cursor;                      // chip under the cursor while editing the hints
static lv_obj_t *s_scr;                   // this screen (not yet active while create() runs)
static lv_obj_t *s_wifi_panel, *s_ssid_ta, *s_pass_ta, *s_kb, *s_wifi_ok, *s_wifi_cancel, *s_nets_btn;
// The networks around (over the Wi-Fi editor): scanned in the background
#define NETS_MAX 16
static lv_obj_t *s_nets_panel, *s_nets_list, *s_nets_status;
static net_ap_t s_nets[NETS_MAX];
static bool s_nets_waiting;

static void change(row_t row, int dir, bool wrap);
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

// A tap on another row's control ends the edit mode of the row being edited
static void touched_row(int row)
{
    if (s_editing >= 0 && s_editing != row) s_editing = -1;
}

static void minus_clicked(lv_event_t *e)
{
    touched_row((int)(intptr_t)lv_event_get_user_data(e));
    change((row_t)(intptr_t)lv_event_get_user_data(e), -1, false);
    refresh_later();
}

static void plus_clicked(lv_event_t *e)
{
    touched_row((int)(intptr_t)lv_event_get_user_data(e));
    change((row_t)(intptr_t)lv_event_get_user_data(e), 1, false);
    refresh_later();
}

static void segment_clicked(lv_event_t *e)
{
    int v = (int)(intptr_t)lv_event_get_user_data(e);
    row_t row = (row_t)(v >> 4);
    touched_row(row);
    int idx = v & 15;
    app_settings_t s = *library_settings();
    if (row == ROW_LANG) {
        set_language(idx, false);
        return;
    }
    if (row == ROW_NOTES) {
        library_set_note_names((uint8_t)idx);
        refresh_later();
        return;
    }
    if (row == ROW_GAME_LEVEL) {
        library_set_game((uint8_t)((library_game() & ~0x03) | idx));
        refresh_later();
        return;
    }
    if (row == ROW_METRO) {
        library_set_metronome((uint8_t)idx, library_metronome_bpm());
        refresh_later();
        return;
    }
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
    touched_row(ROW_HINTS);
    toggle_hint((int)(intptr_t)lv_event_get_user_data(e));
    refresh_later();
}

static void hint_chips(lv_obj_t *box, bool editing)
{
    const char *const names[3] = {tr(S_MODE_FOLLOW), tr(S_MODE_TRAIN), tr(S_MODE_GAME)};
    uint8_t mask = library_hint_modes();
    // Longer mode names (Russian) a size smaller, so the chips don't run over the label
    int need = 3 * 14 + 2 * 6, avail = 304 - 10 - view_text_width(tr(S_KEY_HINTS), FONT_14) - 22;
    for (int i = 0; i < 3; i++) need += view_text_width(names[i], FONT_12);
    const lv_font_t *font = need > avail ? FONT_10 : FONT_12;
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
        lv_obj_center(theme_label(o, font, on ? COL_BG : COL_DIM, names[i]));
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
            const char *const names[3] = {tr(S_SEG_LEFT), tr(S_SEG_BOTH), tr(S_SEG_RIGHT)};
            int sel = s->hands == PRACTICE_HAND_LEFT ? 0 : s->hands == PRACTICE_HAND_RIGHT ? 2 : 1;
            segments(box, ROW_HANDS, names, 3, sel);
            break;
        }
        case ROW_METRO: {
            const char *const names[3] = {tr(S_SEG_OFF), tr(S_SEG_SOFT), tr(S_SEG_LOUD)};
            segments(box, ROW_METRO, names, 3, library_metronome());
            break;
        }
        case ROW_METRO_BPM:
            // (Free play's: a song keeps its own tempo)
            snprintf(buf, sizeof(buf), tr(S_METRO_BPM), (int)library_metronome_bpm());
            stepper(box, ROW_METRO_BPM, buf, 72);
            break;
        case ROW_PATIENCE: {
            static const i18n_str_t names[] = {S_PATIENCE_NONE, S_PATIENCE_HALF_BEAT, S_PATIENCE_BEAT,
                                               S_PATIENCE_2_BEATS, S_PATIENCE_ALWAYS};
            stepper(box, ROW_PATIENCE, tr(names[s->train_patience - LIBRARY_PATIENCE_NONE]), 96);
            break;
        }
        case ROW_WIFI_ON: toggle(box, !library_wifi_off()); break;
        case ROW_VIEW: {
            const char *const names[3] = {tr(S_SEG_AUTO), tr(S_SEG_SCORE), tr(S_SEG_ROLL)};
            segments(box, ROW_VIEW, names, 3, s->view);
            break;
        }
        case ROW_GAME_LEVEL: {
            const char *const names[3] = {tr(S_SEG_EASY), tr(S_SEG_NORMAL), tr(S_SEG_HARD)};
            segments(box, ROW_GAME_LEVEL, names, 3, LIBRARY_GAME_LEVEL(library_game()));
            break;
        }
        case ROW_GAME_SOUNDS: toggle(box, library_game() & LIBRARY_GAME_SOUNDS); break;
        case ROW_SPEEDUP: toggle(box, library_game() & LIBRARY_GAME_SPEEDUP); break;
        case ROW_LANG: {
            const char *const names[LANG_COUNT] = {i18n_lang_tag(LANG_EN), i18n_lang_tag(LANG_RU),
                                                   i18n_lang_tag(LANG_ME)};
            segments(box, ROW_LANG, names, LANG_COUNT, i18n_lang());
            break;
        }
        case ROW_NOTES: {
            const char *const names[3] = {tr(S_SEG_AUTO), tr(S_SEG_LETTERS), tr(S_SEG_SOLFEGE)};
            segments(box, ROW_NOTES, names, 3, library_note_names());
            break;
        }
        case ROW_COUNTIN: toggle(box, s->count_in); break;
        case ROW_AUTOPLAY: toggle(box, s->autoplay_other_hand); break;
        case ROW_HINTS: hint_chips(box, s_editing == ROW_HINTS); break;
        case ROW_INSTRUMENT: stepper(box, ROW_INSTRUMENT, theme_patch_name(g_state.instrument), 96); break;
        case ROW_WIFI: {
            switch (g_state.wifi_state) {
            case WIFI_STATE_UP: snprintf(buf, sizeof(buf), "%s", g_state.wifi_ip); break;
            case WIFI_STATE_CONNECTING: snprintf(buf, sizeof(buf), "%s", tr(S_CONNECTING)); break;
            case WIFI_STATE_SKIPPED: snprintf(buf, sizeof(buf), "%s", tr(S_OFF_POWER)); break;
            case WIFI_STATE_DISABLED: snprintf(buf, sizeof(buf), "%s", tr(S_WIFI_DISABLED)); break;
            default: snprintf(buf, sizeof(buf), "%s", tr(s->wifi_ssid[0] ? S_SET_NOT_RUNNING : S_NOT_SET)); break;
            }
            theme_label(box, FONT_14, g_state.wifi_state == WIFI_STATE_UP ? COL_TEAL : COL_DIM, buf);
            theme_label(box, FONT_14, COL_DIM, LV_SYMBOL_RIGHT);
            break;
        }
        case ROW_PLAYER: {
            const char *nm = s->name[0] ? s->name : tr(S_NOBODY);
            lv_obj_t *l = theme_label(box, FONT_14, s->name[0] ? COL_TEAL : COL_DIM, nm);
            lv_obj_set_width(l, 120);
            lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_RIGHT, 0);
            lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
            theme_label(box, FONT_14, COL_DIM, LV_SYMBOL_RIGHT);
            break;
        }
        case ROW_TOUCH: {
            touch_cal_t cal;
            theme_label(box, FONT_14, COL_DIM, tr(library_touch_cal(&cal) ? S_CALIBRATE : S_NOT_CALIBRATED));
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

static void change(row_t row, int dir, bool wrap)
{
    app_settings_t s = *library_settings();
    switch (row) {
    case ROW_TEMPO: {
        // With keys it wraps around at the ends; the -/+ buttons stop there
        if (wrap) {
            s.tempo_pct = (uint8_t)uu_step_wrap(s.tempo_pct, dir, 10, 40, 150);
        } else {
            int t = s.tempo_pct + dir * 10;
            s.tempo_pct = (uint8_t)(t < 40 ? 40 : t > 150 ? 150 : t);
        }
        break;
    }
    case ROW_HANDS: {
        static const uint8_t order[3] = {PRACTICE_HAND_LEFT, PRACTICE_HANDS_BOTH, PRACTICE_HAND_RIGHT};
        int i = s.hands == PRACTICE_HAND_LEFT ? 0 : s.hands == PRACTICE_HAND_RIGHT ? 2 : 1;
        s.hands = order[(i + 3 + dir) % 3];
        break;
    }
    case ROW_VIEW: s.view = (uint8_t)((s.view + 3 + dir) % 3); break;
    case ROW_METRO:
        library_set_metronome((uint8_t)((library_metronome() + 3 + dir) % 3), library_metronome_bpm());
        return;
    case ROW_METRO_BPM: {
        // Steps of 5 (like the tempo: keys wrap around, the -/+ buttons stop at the ends)
        int b = library_metronome_bpm() + dir * 5;
        if (wrap) b = b > LIBRARY_METRO_BPM_MAX ? LIBRARY_METRO_BPM_MIN : b < LIBRARY_METRO_BPM_MIN ? LIBRARY_METRO_BPM_MAX : b;
        library_set_metronome(library_metronome(), (uint8_t)b);    // (it clamps)
        return;
    }
    case ROW_PATIENCE: {
        // Like the tempo: keys wrap around at the ends, the -/+ buttons stop there
        int n = LIBRARY_PATIENCE_ALWAYS - LIBRARY_PATIENCE_NONE + 1;
        int i = s.train_patience - LIBRARY_PATIENCE_NONE + dir;
        if (wrap) i = (i + n) % n;
        else i = i < 0 ? 0 : i >= n ? n - 1 : i;
        s.train_patience = (uint8_t)(LIBRARY_PATIENCE_NONE + i);
        break;
    }
    case ROW_GAME_LEVEL:
        library_set_game((uint8_t)((library_game() & ~0x03) | ((LIBRARY_GAME_LEVEL(library_game()) + 3 + dir) % 3)));
        return;
    case ROW_LANG: set_language(((int)i18n_lang() + LANG_COUNT + dir) % LANG_COUNT, true); return;
    case ROW_NOTES: library_set_note_names((uint8_t)((library_note_names() + 3 + dir) % 3)); return;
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
    s_rebuild_row = ROW_WIFI;
    s_rebuild_editing = false;
    // Rebuild the screen: restores the rows' focus order and drops the panel's pointers
    s_wifi_panel = s_kb = s_ssid_ta = s_pass_ta = s_wifi_ok = s_wifi_cancel = s_nets_btn = NULL;
    s_nets_panel = s_nets_list = s_nets_status = NULL;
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

// The keyboard's ✓: on to the next field (the password, then Save); its close key:
// back to the field
static void kb_done(lv_event_t *e)
{
    lv_obj_t *ta = lv_keyboard_get_textarea(s_kb);
    lv_group_t *g = lv_group_get_default();
    if (g) lv_group_remove_obj(s_kb);
    if (lv_event_get_code(e) == LV_EVENT_READY) {
        if (ta == s_ssid_ta) ta = s_pass_ta;
        else ta = NULL;
    }
    if (ta) lv_keyboard_set_textarea(s_kb, ta);
    lv_group_focus_obj(ta ? ta : s_wifi_ok);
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

// --------------------------------------------------------------------------- networks around

static void close_networks(lv_obj_t *focus)
{
    if (!s_nets_panel) return;
    lv_obj_delete_async(s_nets_panel);         // (called from a click on one of its rows)
    s_nets_panel = s_nets_list = s_nets_status = NULL;
    s_nets_waiting = false;
    // The editor's own focus order again
    lv_group_t *g = lv_group_get_default();
    if (g) {
        lv_group_remove_all_objs(g);
        lv_obj_t *order[] = {s_ssid_ta, s_nets_btn, s_pass_ta, s_wifi_ok, s_wifi_cancel};
        for (size_t i = 0; i < sizeof(order) / sizeof(order[0]); i++) lv_group_add_obj(g, order[i]);
    }
    lv_group_focus_obj(focus);
}

static void net_picked(lv_event_t *e)
{
    const net_ap_t *ap = &s_nets[(int)(intptr_t)lv_event_get_user_data(e)];
    // Another network than the one typed in: its password is not this one's
    if (strcmp(lv_textarea_get_text(s_ssid_ta), ap->ssid) != 0) lv_textarea_set_text(s_pass_ta, "");
    lv_textarea_set_text(s_ssid_ta, ap->ssid);
    bool open = ap->open;
    close_networks(open ? s_wifi_ok : s_pass_ta);
    if (!open) lv_keyboard_set_textarea(s_kb, s_pass_ta);   // next: its password
}

static void nets_back_clicked(lv_event_t *e)
{
    close_networks(s_nets_btn);
}

static void nets_scan(void)
{
    lv_obj_clean(s_nets_list);
    s_nets_status = theme_label(s_nets_list, FONT_14, COL_DIM, tr(S_SEARCHING));
    net_scan_start();
    s_nets_waiting = true;
}

static void nets_again_clicked(lv_event_t *e)
{
    nets_scan();
}

// Three bars: the signal's strength
static void signal_bars(lv_obj_t *row, int rssi)
{
    int level = rssi >= -60 ? 3 : rssi >= -72 ? 2 : 1;
    for (int i = 0; i < 3; i++) {
        int h = 5 + i * 4;
        lv_obj_t *b = theme_rect(row, 0, 0, 4, h, i < level ? COL_TEAL : COL_LINE, 1);
        lv_obj_align(b, LV_ALIGN_RIGHT_MID, -10 - (2 - i) * 6, (13 - h) / 2);
    }
}

static void nets_show(int n)
{
    lv_obj_clean(s_nets_list);
    s_nets_status = NULL;
    if (n == 0) {
        s_nets_status = theme_label(s_nets_list, FONT_14, COL_DIM, tr(S_NO_NETWORKS));
        return;
    }
    lv_obj_t *first = NULL;
    for (int i = 0; i < n; i++) {
        lv_obj_t *row = theme_button(s_nets_list, COL_SURFACE);
        lv_obj_set_size(row, 300, 32);
        lv_obj_t *name = theme_label(row, FONT_14, COL_TEXT, s_nets[i].ssid);
        lv_obj_set_size(name, 220, 18);                // one line: a long name ends in "..."
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
        lv_obj_align(name, LV_ALIGN_LEFT_MID, 10, 0);
        if (!s_nets[i].open) lv_obj_align(theme_label(row, FONT_12, COL_DIM, PYT_SYMBOL_LOCK), LV_ALIGN_RIGHT_MID, -36, 0);
        signal_bars(row, s_nets[i].rssi);
        lv_obj_add_event_cb(row, net_picked, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        if (!first) first = row;
    }
    lv_group_focus_obj(first);
}

// Over the editor: the networks the board hears, strongest first; a tap fills in the name
static void open_networks(void)
{
    lv_group_t *g = lv_group_get_default();
    if (g) lv_group_remove_all_objs(g);
    s_nets_panel = theme_rect(s_wifi_panel, 0, 0, 320, 240, COL_BG, 0);
    lv_obj_add_flag(s_nets_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *title = theme_label(s_nets_panel, FONT_16, COL_TEXT, tr(S_NETWORKS_NEARBY));
    lv_obj_set_pos(title, 10, 12);

    lv_obj_t *again = theme_button(s_nets_panel, COL_SURFACE2);
    lv_obj_set_pos(again, 226, 4);
    lv_obj_set_size(again, 42, 34);
    lv_obj_center(theme_label(again, FONT_14, COL_TEXT, LV_SYMBOL_REFRESH));
    lv_obj_add_event_cb(again, nets_again_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *back = theme_button(s_nets_panel, COL_SURFACE2);
    lv_obj_set_pos(back, 272, 4);
    lv_obj_set_size(back, 42, 34);
    lv_obj_center(theme_label(back, FONT_14, COL_TEXT, LV_SYMBOL_CLOSE));
    lv_obj_add_event_cb(back, nets_back_clicked, LV_EVENT_CLICKED, NULL);

    s_nets_list = theme_box(s_nets_panel);
    lv_obj_set_pos(s_nets_list, 0, 44);
    lv_obj_set_size(s_nets_list, 320, 196);
    lv_obj_set_flex_flow(s_nets_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_nets_list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(s_nets_list, 4, 0);
    lv_obj_set_style_pad_ver(s_nets_list, 4, 0);
    lv_obj_add_flag(s_nets_list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(s_nets_list, LV_DIR_VER);
    lv_group_focus_obj(back);
    nets_scan();
}

static void nets_clicked(lv_event_t *e)
{
    open_networks();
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

    s_ssid_ta = text_area(s_wifi_panel, 4, tr(S_WIFI_NAME), s->wifi_ssid, 32);
    lv_obj_set_width(s_ssid_ta, 150);
    // The networks around: pick the name instead of typing it
    s_nets_btn = theme_button(s_wifi_panel, COL_SURFACE2);
    lv_obj_set_pos(s_nets_btn, 160, 4);
    lv_obj_set_size(s_nets_btn, 42, 34);
    lv_obj_center(theme_label(s_nets_btn, FONT_14, COL_TEXT, LV_SYMBOL_WIFI));
    lv_obj_add_event_cb(s_nets_btn, nets_clicked, LV_EVENT_CLICKED, NULL);
    s_pass_ta = text_area(s_wifi_panel, 42, tr(S_PASSWORD), s->wifi_pass, 64);
    lv_textarea_set_password_mode(s_pass_ta, true);

    lv_obj_t *ok = theme_button(s_wifi_panel, COL_TEAL);
    lv_obj_set_pos(ok, 210, 4);
    lv_obj_set_size(ok, 104, 34);
    lv_obj_center(theme_label(ok, FONT_12, COL_BG, tr(S_SAVE_RESTART)));
    lv_obj_add_event_cb(ok, wifi_save_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *cancel = theme_button(s_wifi_panel, COL_SURFACE2);
    lv_obj_set_pos(cancel, 210, 42);
    lv_obj_set_size(cancel, 104, 34);
    lv_obj_center(theme_label(cancel, FONT_12, COL_TEXT, tr(S_CANCEL)));
    lv_obj_add_event_cb(cancel, wifi_cancel_clicked, LV_EVENT_CLICKED, NULL);

    s_wifi_ok = ok;
    s_wifi_cancel = cancel;
    s_kb = lv_keyboard_create(s_wifi_panel);
    lv_obj_set_size(s_kb, 320, 156);
    lv_obj_align(s_kb, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_keyboard_set_textarea(s_kb, s_ssid_ta);
    lv_obj_add_event_cb(s_kb, kb_done, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(s_kb, kb_done, LV_EVENT_CANCEL, NULL);
    // Arrows: between the fields and the buttons; Enter on a field types into it with
    // the keyboard (arrows over its keys there; its ✓ goes on, Stop back to the field)
    lv_group_remove_obj(s_kb);
    lv_group_focus_obj(s_ssid_ta);
    if (!s->wifi_ssid[0]) open_networks();     // nothing set up yet: start with the list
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
        if (row == ROW_WIFI_ON) {
            // Off: the radio stops (a board whose supply can't take its start keeps it off);
            // on: it starts now
            bool off = !library_wifi_off();
            library_set_wifi_off(off);
            library_set_wifi_auto_off(false);
            if (off) net_log_stop();
            else net_log_start_now();
            refresh();
            break;
        }
                if (row == ROW_GAME_SOUNDS || row == ROW_SPEEDUP) {
            library_set_game(library_game() ^ (row == ROW_GAME_SOUNDS ? LIBRARY_GAME_SOUNDS : LIBRARY_GAME_SPEEDUP));
            refresh();
            break;
        }
        if (row == ROW_COUNTIN) s.count_in = !s.count_in;
        else s.autoplay_other_hand = !s.autoplay_other_hand;
        library_settings_save(&s);
        refresh();
        break;
    case KIND_LINK:
        // Back here later (another screen): the focus returns to this row. The Wi-Fi
        // editor is a panel on this screen; closing it sets the row itself.
        if (row != ROW_WIFI) {
            s_rebuild_row = row;
            s_rebuild_editing = false;
        }
        if (row == ROW_TOUCH) gui_show(SCR_TOUCH_CAL);
        else if (row == ROW_PLAYER) {
            g_gui.name_for_record = false;
            gui_show(SCR_NAME);
        }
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

// Back where Settings were opened: Home, or a song / Beetles / the course, which start
// again with the new settings
static void back_clicked(lv_event_t *e)
{
    scr_id_t to = g_gui.settings_return;
    g_gui.settings_return = SCR_HOME;
    gui_show(to);
}

static void create(lv_obj_t *scr)
{
    s_scr = scr;
    s_wifi_panel = NULL;
    s_kb = NULL;
    s_editing = -1;
    memset(s_row, 0, sizeof(s_row));
    memset(s_right, 0, sizeof(s_right));
    header_create(scr, tr(S_SETTINGS), back_clicked, NULL);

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
        lv_obj_t *l = theme_label(row, FONT_14, COL_TEXT, tr(s_rows[i].label));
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
    if (s_rebuild_row >= 0) {
        lv_group_focus_obj(s_row[s_rebuild_row]);
        if (s_rebuild_editing) s_editing = s_rebuild_row;
        s_rebuild_row = -1;
        refresh();
    } else {
        lv_group_focus_obj(s_row[ROW_TEMPO]);
    }
    if (g_gui.open_wifi) {
        g_gui.open_wifi = false;
        open_wifi();
    }
}

static bool key(uint32_t k)
{
    if (s_nets_panel) {
        if (k == LV_KEY_ESC) {
            close_networks(s_nets_btn);
            return true;
        }
        return false;                           // arrows and select: the list's buttons
    }
    if (s_wifi_panel) {
        lv_group_t *g = lv_group_get_default();
        lv_obj_t *f = g ? lv_group_get_focused(g) : NULL;
        if (f == s_kb) {
            // Typing: the arrows move over the keys (gui.c); Stop goes back to the field
            if (k != LV_KEY_ESC) return false;
            lv_obj_t *ta = lv_keyboard_get_textarea(s_kb);
            lv_group_remove_obj(s_kb);
            lv_group_focus_obj(ta);
            return true;
        }
        if (k == LV_KEY_ESC) {
            close_wifi();
            return true;
        }
        if (k == LV_KEY_ENTER && (f == s_ssid_ta || f == s_pass_ta)) {
            // Type into this field: the keyboard takes the keys
            lv_keyboard_set_textarea(s_kb, f);
            if (g) lv_group_add_obj(g, s_kb);
            lv_group_focus_obj(s_kb);
            return true;
        }
        return false;                           // arrows: the fields and the buttons
    }
    if (s_editing < 0) {
        if (k == LV_KEY_ESC) {
            back_clicked(NULL);                 // back where Settings were opened
            return true;
        }
        return false;                           // arrows: between the rows (gui.c)
    }
    // Editing a row's value (the center button on it): left/right change it; up/down end
    // the edit and move on, as everywhere; the center or Stop end it
    if (k == LV_KEY_UP || k == LV_KEY_DOWN) {
        s_editing = -1;
        refresh();
        return false;                           // (gui.c moves the focus)
    }
    if (s_rows[s_editing].kind == KIND_CHIPS) {
        int dir = k == LV_KEY_NEXT || k == LV_KEY_RIGHT ? 1 : k == LV_KEY_PREV || k == LV_KEY_LEFT ? -1 : 0;
        if (k == LV_KEY_ENTER) toggle_hint(s_cursor);
        s_cursor += dir;
        if (k == LV_KEY_ESC || s_cursor < 0 || s_cursor > 2) s_editing = -1;
        refresh();
        return true;
    }
    switch (k) {
    case LV_KEY_NEXT:
    case LV_KEY_RIGHT:
        change((row_t)s_editing, 1, true);
        refresh();
        return true;
    case LV_KEY_PREV:
    case LV_KEY_LEFT:
        change((row_t)s_editing, -1, true);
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
    if (s_nets_panel && s_nets_waiting) {
        int n = net_scan_result(s_nets, NETS_MAX);
        if (n >= 0) {
            s_nets_waiting = false;
            nets_show(n);
        }
    }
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
    lv_async_call_cancel(rebuild_async, NULL);
    memset(s_row, 0, sizeof(s_row));
    memset(s_right, 0, sizeof(s_right));
    s_wifi_panel = s_kb = s_ssid_ta = s_pass_ta = s_wifi_ok = s_wifi_cancel = s_nets_btn = NULL;
    s_nets_panel = s_nets_list = s_nets_status = NULL;
    s_nets_waiting = false;
    s_scr = NULL;
}

const gui_screen_t scr_settings = {.create = create, .frame = frame, .key = key, .leave = leave};
