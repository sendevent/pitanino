// Settings: practice options (stored in NVS), instrument, Wi-Fi network, credits.
// Each row changes its value when tapped or selected; Wi-Fi opens an editor with an
// on-screen keyboard (touch only; the web page can set it too).

#include <stdio.h>
#include <string.h>
#include "esp_system.h"

#include "app_state.h"
#include "library.h"
#include "synth.h"
#include "gui_internal.h"
#include "theme.h"
#include "widgets.h"

typedef enum { ROW_TEMPO, ROW_HANDS, ROW_WAIT, ROW_VIEW, ROW_COUNTIN, ROW_AUTOPLAY, ROW_INSTRUMENT, ROW_WIFI, ROW_COUNT } row_t;

static lv_obj_t *s_value[ROW_COUNT];
static lv_obj_t *s_wifi_panel, *s_ssid_ta, *s_pass_ta, *s_kb;

static void refresh(void)
{
    const app_settings_t *s = library_settings();
    char buf[48];
    snprintf(buf, sizeof(buf), "%d%% of written", s->tempo_pct);
    lv_label_set_text(s_value[ROW_TEMPO], buf);
    lv_label_set_text(s_value[ROW_HANDS], s->hands == PRACTICE_HAND_RIGHT ? "Right only" :
                                          s->hands == PRACTICE_HAND_LEFT ? "Left only" : "Both");
    lv_label_set_text(s_value[ROW_WAIT], s->wait_for_notes ? "On" : "Off");
    lv_label_set_text(s_value[ROW_VIEW], s->view == 1 ? "Score" : s->view == 2 ? "Roll" : "Auto");
    lv_label_set_text(s_value[ROW_COUNTIN], s->count_in ? "One bar" : "Off");
    lv_label_set_text(s_value[ROW_AUTOPLAY], s->autoplay_other_hand ? "On" : "Off");
    lv_label_set_text(s_value[ROW_INSTRUMENT], synth_patch_name(g_state.instrument));
    switch (g_state.wifi_state) {
    case WIFI_STATE_UP: snprintf(buf, sizeof(buf), "%s " LV_SYMBOL_RIGHT, g_state.wifi_ip); break;
    case WIFI_STATE_CONNECTING: snprintf(buf, sizeof(buf), "connecting " LV_SYMBOL_RIGHT); break;
    case WIFI_STATE_SKIPPED: snprintf(buf, sizeof(buf), "off: power " LV_SYMBOL_RIGHT); break;
    default: snprintf(buf, sizeof(buf), "%s " LV_SYMBOL_RIGHT, s->wifi_ssid[0] ? "set, not running" : "not set"); break;
    }
    lv_label_set_text(s_value[ROW_WIFI], buf);
}

static void save(app_settings_t *s)
{
    library_settings_save(s);
    refresh();
}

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

static void open_wifi(void)
{
    const app_settings_t *s = library_settings();
    // Keys move only within the panel while it is open
    lv_group_t *g = lv_group_get_default();
    if (g) lv_group_remove_all_objs(g);
    s_wifi_panel = theme_box(lv_screen_active());
    lv_obj_set_size(s_wifi_panel, 320, 240);
    lv_obj_set_style_bg_color(s_wifi_panel, COL_BG, 0);
    lv_obj_set_style_bg_opa(s_wifi_panel, LV_OPA_COVER, 0);
    lv_obj_add_flag(s_wifi_panel, LV_OBJ_FLAG_CLICKABLE);

    s_ssid_ta = lv_textarea_create(s_wifi_panel);
    lv_textarea_set_one_line(s_ssid_ta, true);
    lv_textarea_set_placeholder_text(s_ssid_ta, "Wi-Fi name (2.4 GHz)");
    lv_textarea_set_text(s_ssid_ta, s->wifi_ssid);
    lv_textarea_set_max_length(s_ssid_ta, 32);
    lv_obj_set_pos(s_ssid_ta, 6, 4);
    lv_obj_set_size(s_ssid_ta, 196, 34);
    lv_obj_add_event_cb(s_ssid_ta, ta_focused, LV_EVENT_FOCUSED, NULL);
    if (g) lv_group_add_obj(g, s_ssid_ta);

    s_pass_ta = lv_textarea_create(s_wifi_panel);
    lv_textarea_set_one_line(s_pass_ta, true);
    lv_textarea_set_password_mode(s_pass_ta, true);
    lv_textarea_set_placeholder_text(s_pass_ta, "password");
    lv_textarea_set_text(s_pass_ta, s->wifi_pass);
    lv_textarea_set_max_length(s_pass_ta, 64);
    lv_obj_set_pos(s_pass_ta, 6, 42);
    lv_obj_set_size(s_pass_ta, 196, 34);
    lv_obj_add_event_cb(s_pass_ta, ta_focused, LV_EVENT_FOCUSED, NULL);
    if (g) lv_group_add_obj(g, s_pass_ta);

    lv_obj_t *ok = theme_button(s_wifi_panel, COL_TEAL);
    lv_obj_set_pos(ok, 210, 4);
    lv_obj_set_size(ok, 104, 34);
    lv_obj_center(theme_label(ok, FONT_M, COL_BG, "Save + restart"));
    lv_obj_add_event_cb(ok, wifi_save_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *cancel = theme_button(s_wifi_panel, COL_CARD);
    lv_obj_set_pos(cancel, 210, 42);
    lv_obj_set_size(cancel, 104, 34);
    lv_obj_center(theme_label(cancel, FONT_M, COL_TEXT, "Cancel"));
    lv_obj_add_event_cb(cancel, wifi_cancel_clicked, LV_EVENT_CLICKED, NULL);

    s_kb = lv_keyboard_create(s_wifi_panel);
    lv_obj_set_size(s_kb, 320, 156);
    lv_obj_align(s_kb, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_keyboard_set_textarea(s_kb, s_ssid_ta);
}

static void row_clicked(lv_event_t *e)
{
    row_t row = (row_t)(intptr_t)lv_event_get_user_data(e);
    app_settings_t s = *library_settings();
    switch (row) {
    case ROW_TEMPO:
        s.tempo_pct = s.tempo_pct >= 120 ? 50 : s.tempo_pct + 10;
        save(&s);
        break;
    case ROW_HANDS:
        s.hands = s.hands == PRACTICE_HANDS_BOTH ? PRACTICE_HAND_RIGHT :
                  s.hands == PRACTICE_HAND_RIGHT ? PRACTICE_HAND_LEFT : PRACTICE_HANDS_BOTH;
        save(&s);
        break;
    case ROW_WAIT:
        s.wait_for_notes = !s.wait_for_notes;
        save(&s);
        break;
    case ROW_VIEW:
        s.view = (uint8_t)((s.view + 1) % 3);
        save(&s);
        break;
    case ROW_COUNTIN:
        s.count_in = !s.count_in;
        save(&s);
        break;
    case ROW_AUTOPLAY:
        s.autoplay_other_hand = !s.autoplay_other_hand;
        save(&s);
        break;
    case ROW_INSTRUMENT:
        gui_set_instrument((g_state.instrument + 1) % synth_patch_count());
        break;
    case ROW_WIFI:
        open_wifi();
        break;
    default:
        break;
    }
}

static void back_clicked(lv_event_t *e)
{
    gui_show(SCR_HOME);
}

static void create(lv_obj_t *scr)
{
    s_wifi_panel = NULL;
    s_kb = NULL;
    lv_obj_t *hdr = theme_box(scr);
    lv_obj_set_size(hdr, 320, 28);
    lv_obj_set_style_bg_color(hdr, COL_BAR, 0);
    lv_obj_set_style_bg_opa(hdr, LV_OPA_COVER, 0);
    lv_obj_t *back = theme_button(hdr, COL_BAR);
    lv_obj_set_size(back, 36, 26);
    lv_obj_set_pos(back, 2, 1);
    lv_obj_center(theme_label(back, FONT_L, COL_TEXT, LV_SYMBOL_LEFT));
    lv_obj_add_event_cb(back, back_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_align(theme_label(hdr, FONT_L, COL_TEXT, "Settings"), LV_ALIGN_LEFT_MID, 44, 0);

    lv_obj_t *list = theme_box(scr);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(list, 0, 30);
    lv_obj_set_size(list, 320, 192);
    lv_obj_set_style_pad_hor(list, 8, 0);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, 4, 0);

    static const char *const labels[ROW_COUNT] = {"Tempo", "Hands", "Wait for notes", "Notes as",
                                                  "Count-in", "Other hand plays along", "Instrument", "Wi-Fi"};
    for (int i = 0; i < ROW_COUNT; i++) {
        lv_obj_t *row = theme_button(list, COL_CARD);
        lv_obj_set_size(row, LV_PCT(100), 28);
        lv_obj_set_style_radius(row, 8, 0);
        lv_obj_set_style_pad_hor(row, 10, 0);
        lv_obj_add_flag(row, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
        lv_obj_align(theme_label(row, FONT_M, COL_TEXT, labels[i]), LV_ALIGN_LEFT_MID, 0, 0);
        s_value[i] = theme_label(row, FONT_M, COL_TEAL, "");
        lv_obj_align(s_value[i], LV_ALIGN_RIGHT_MID, 0, 0);
        lv_obj_add_event_cb(row, row_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
    lv_obj_t *credits = theme_label(list, FONT_S, COL_FAINT,
                                    "Piano: Salamander Grand Piano by Alexander Holm (CC-BY 3.0).\n"
                                    "Music symbols: Noto Music (SIL OFL). UI: LVGL.");
    lv_obj_set_width(credits, LV_PCT(100));
    refresh();
}

static bool key(uint32_t k)
{
    if (k == LV_KEY_ESC && s_wifi_panel) {
        close_wifi();
        return true;
    }
    return false;
}

static void frame(uint32_t now)
{
    // The instrument can change from the keyboard (Program Change) while we are here
    static int last_instr = -1;
    if (g_state.instrument != last_instr && !s_wifi_panel) {
        last_instr = g_state.instrument;
        refresh();
    }
}

const gui_screen_t scr_settings = {.create = create, .frame = frame, .key = key};
