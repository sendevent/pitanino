// Small dialogs over any screen, from the status bar: the instrument (pick one) and
// Wi-Fi (how it is, and a way to its settings). A card on the top layer with its own
// focus group; Stop or a tap beside it closes it.

#include <stdio.h>
#include <string.h>

#include "app_state.h"
#include "library.h"
#include "net_log.h"
#include "netutil.h"
#include "synth.h"
#include "gui_internal.h"
#include "theme.h"
#include "views.h"
#include "widgets.h"

static lv_obj_t *s_dlg;                  // the backdrop (the card is its child)
static lv_obj_t *s_wifi_lines[3];        // Wi-Fi: network, state, why / signal
static uint32_t s_wifi_shown = UINT32_MAX;

bool dialog_open(void)
{
    return s_dlg != NULL;
}

void dialog_close(void)
{
    if (!s_dlg) return;
    gui_modal_end();
    lv_obj_delete_async(s_dlg);          // (may be in its own click event)
    s_dlg = NULL;
    memset(s_wifi_lines, 0, sizeof(s_wifi_lines));
}

static void away_clicked(lv_event_t *e)
{
    if (lv_event_get_target(e) == s_dlg) dialog_close();     // a tap beside the card
}

static void close_clicked(lv_event_t *e)
{
    dialog_close();
}

// The backdrop (dims the screen) and a card of w x h in the middle, titled
static lv_obj_t *card(int w, int h, const char *title)
{
    dialog_close();
    gui_modal_begin();
    s_dlg = theme_rect(lv_layer_top(), 0, 0, 320, 240, COL_BG, 0);
    lv_obj_set_style_bg_opa(s_dlg, LV_OPA_70, 0);
    lv_obj_add_flag(s_dlg, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_dlg, away_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *c = theme_rect(s_dlg, (320 - w) / 2, (240 - h) / 2, w, h, COL_SURFACE, 12);
    lv_obj_set_style_border_color(c, COL_SKY, 0);
    lv_obj_set_style_border_width(c, 2, 0);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);                       // taps don't fall through
    lv_obj_set_pos(theme_label(c, FONT_16, COL_TEXT, title), 12, 8);
    return c;
}

static lv_obj_t *pill(lv_obj_t *parent, int x, int y, int w, const char *text, lv_color_t bg, lv_color_t fg,
                      lv_event_cb_t cb, void *user)
{
    lv_obj_t *b = theme_button(parent, bg);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, 34);
    lv_obj_set_style_radius(b, 17, 0);
    // Longer languages: a size smaller, then cut with dots (one line)
    const lv_font_t *f = view_text_width(text, FONT_14) + 2 > w - 16 ? FONT_12 : FONT_14;
    lv_obj_t *l = theme_label(b, f, fg, text);
    if (view_text_width(text, f) + 2 > w - 16) {
        lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
        lv_obj_set_size(l, w - 16, f->line_height);
    }
    lv_obj_center(l);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user);
    return b;
}

// --------------------------------------------------------------------------- instrument

static void instrument_clicked(lv_event_t *e)
{
    gui_set_instrument((int)(intptr_t)lv_event_get_user_data(e));
    dialog_close();
}

void dialog_instrument(void)
{
    int n = synth_patch_count();
    lv_obj_t *c = card(240, 204, tr(S_SOUND_ROW));
    lv_obj_t *list = theme_box(c);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(list, 0, 36);
    lv_obj_set_size(list, 240, 164);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, 4, 0);
    lv_obj_set_style_pad_hor(list, 10, 0);
    lv_obj_set_style_pad_ver(list, 4, 0);
    lv_obj_t *focus = NULL;
    for (int i = 0; i < n; i++) {
        bool cur = i == g_state.instrument;
        lv_obj_t *b = theme_button(list, cur ? COL_SKY : COL_SURFACE2);
        lv_obj_set_size(b, 220, 32);
        lv_obj_set_style_radius(b, 16, 0);
        lv_obj_add_flag(b, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
        char t[48];
        snprintf(t, sizeof(t), "%s%s", cur ? LV_SYMBOL_OK "  " : "", theme_patch_name(i));
        lv_obj_center(theme_label(b, FONT_14, cur ? COL_BG : COL_TEXT, t));
        lv_obj_add_event_cb(b, instrument_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        if (cur || !focus) focus = b;
    }
    if (focus) {
        lv_group_focus_obj(focus);
        lv_obj_scroll_to_view(focus, LV_ANIM_OFF);
    }
}

// --------------------------------------------------------------------------- Wi-Fi

static void turn_on_clicked(lv_event_t *e)
{
    library_set_wifi_off(false);
    library_set_wifi_auto_off(false);
    dialog_close();
    net_log_start_now();
    dialog_wifi();
}

static void try_again_clicked(lv_event_t *e)
{
    dialog_close();
    net_log_start_now();
    dialog_wifi();                       // (now: connecting, and why not)
}

static void wifi_settings_clicked(lv_event_t *e)
{
    dialog_close();
    gui_open_wifi_settings();
}

// The lines as things are now (they change while it is open: connecting, up)
static void wifi_fill(void)
{
    char buf[3][64];
    int state = g_state.wifi_state;
    const char *ssid = g_state.wifi_ssid;
    snprintf(buf[0], sizeof(buf[0]), tr(S_WIFI_NETWORK), ssid[0] ? ssid : tr(S_NOT_SET));
    buf[1][0] = buf[2][0] = '\0';
    lv_color_t c1 = COL_DIM;
    if (state == WIFI_STATE_UP) {
        snprintf(buf[1], sizeof(buf[1]), tr(S_WIFI_CONNECTED), g_state.wifi_ip);
        c1 = COL_TEAL;
        int rssi = net_log_rssi();
        if (rssi) strlcpy(buf[2], tr_part(S_WIFI_SIGNAL, nu_wifi_signal(rssi)), sizeof(buf[2]));
    } else if (state == WIFI_STATE_CONNECTING) {
        snprintf(buf[1], sizeof(buf[1]), tr(S_WIFI_TRYING), g_state.wifi_attempts + 1);
        int reason = g_state.wifi_reason;
        if (reason) {
            nu_wifi_why_t why = nu_wifi_why(reason);
            if (why == NU_WIFI_NOT_FOUND) strlcpy(buf[2], tr(S_WIFI_NOT_FOUND), sizeof(buf[2]));
            else if (why == NU_WIFI_BAD_PASSWORD) strlcpy(buf[2], tr(S_WIFI_BAD_PASS), sizeof(buf[2]));
            else snprintf(buf[2], sizeof(buf[2]), tr(S_WIFI_FAIL_CODE), reason);
        }
    } else if (state == WIFI_STATE_DISABLED) {
        strlcpy(buf[1], tr(S_WIFI_DISABLED), sizeof(buf[1]));
        if (library_wifi_auto_off()) strlcpy(buf[2], tr(S_WIFI_AUTO_OFF), sizeof(buf[2]));
    } else if (state == WIFI_STATE_SKIPPED) {
        strlcpy(buf[1], tr(S_OFF_POWER), sizeof(buf[1]));
        strlcpy(buf[2], tr(S_WIFI_DIPPED), sizeof(buf[2]));
    } else {
        strlcpy(buf[1], tr(ssid[0] ? S_SET_NOT_RUNNING : S_NOT_SET), sizeof(buf[1]));
    }
    for (int i = 0; i < 3; i++) theme_set_text(s_wifi_lines[i], buf[i]);
    theme_set_text_color(s_wifi_lines[1], c1);
}

void dialog_wifi(void)
{
    lv_obj_t *c = card(280, 168, tr(S_WIFI));
    for (int i = 0; i < 3; i++) {
        s_wifi_lines[i] = theme_label(c, FONT_12, i == 2 ? COL_SUN : COL_TEXT, "");
        lv_obj_set_width(s_wifi_lines[i], 256);
        lv_label_set_long_mode(s_wifi_lines[i], LV_LABEL_LONG_DOT);
        lv_obj_set_pos(s_wifi_lines[i], 12, 36 + i * 22);
    }
    s_wifi_shown = UINT32_MAX;
    wifi_fill();
    lv_obj_t *set;
    if (g_state.wifi_state == WIFI_STATE_DISABLED) {
        set = pill(c, 10, 120, 120, tr(S_TURN_ON), COL_SKY, COL_BG, turn_on_clicked, NULL);
        pill(c, 138, 120, 130, tr(S_WIFI_SETTINGS), COL_SURFACE2, COL_TEXT, wifi_settings_clicked, NULL);
    } else if (g_state.wifi_state == WIFI_STATE_SKIPPED) {
        // Off after a brownout: start it now (if the power dips again, the board
        // restarts and stays without Wi-Fi)
        set = pill(c, 10, 120, 120, tr(S_TRY_AGAIN_BTN), COL_SKY, COL_BG, try_again_clicked, NULL);
        pill(c, 138, 120, 130, tr(S_WIFI_SETTINGS), COL_SURFACE2, COL_TEXT, wifi_settings_clicked, NULL);
    } else {
        set = pill(c, 10, 120, 150, tr(S_WIFI_SETTINGS), COL_SKY, COL_BG, wifi_settings_clicked, NULL);
        pill(c, 168, 120, 100, tr(S_CLOSE), COL_SURFACE2, COL_TEXT, close_clicked, NULL);
    }
    lv_group_focus_obj(set);
}

void dialog_frame(uint32_t now)
{
    if (!s_dlg || !s_wifi_lines[0]) return;
    uint32_t sig = (uint32_t)g_state.wifi_state | (uint32_t)g_state.wifi_reason << 4 |
                   (uint32_t)g_state.wifi_attempts << 20 | (now / 2000) << 28;   // (the signal now and then)
    if (sig == s_wifi_shown) return;
    s_wifi_shown = sig;
    wifi_fill();
}
