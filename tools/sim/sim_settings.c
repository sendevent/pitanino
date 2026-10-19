// Settings' Wi-Fi editor with the networks around (searching, the list)
#include <string.h>
#include "sim.h"
#include "../../main/gui/scr_settings.c"

// The rest of Settings' needs: nothing stored here
uint8_t library_hint_modes(void) { return 0; }
esp_err_t library_set_hint_modes(uint8_t mask) { return 0; }
esp_err_t library_set_game(uint8_t game) { return 0; }
esp_err_t library_set_lang(uint8_t lang) { return 0; }
esp_err_t library_set_note_names(uint8_t mode) { return 0; }
esp_err_t library_settings_save(const app_settings_t *s) { return 0; }
bool library_touch_cal(touch_cal_t *out) { return false; }
bool library_wifi_off(void) { return false; }
void net_log_stop(void) {}

static int s_scan_state = -1;
static net_ap_t s_fake[] = {
    {"La Casa Grande", -48, false}, {"Neighbours 2.4G", -63, false}, {"Cafe free Wi-Fi", -71, true},
    {"A very long network name that goes on", -80, false}, {"DIRECT-printer", -86, false},
};
void net_scan_start(void) {}
int net_scan_result(net_ap_t *out, int max)
{
    if (s_scan_state < 0) return -1;
    int n = s_scan_state < max ? s_scan_state : max;
    memcpy(out, s_fake, sizeof(net_ap_t) * (size_t)n);
    return n;
}

void sim_settings(const char *tag)
{
    char n[64];
    lv_obj_clean(lv_screen_active());
    s_scr = lv_screen_active();
    lv_obj_set_style_text_font(s_scr, FONT_12, 0);     // (as gui_show sets it: text areas inherit it)
    s_scan_state = -1;
    open_wifi();
    snprintf(n, sizeof(n), "%s_wifi1_searching", tag);
    sim_shot(n);
    s_scan_state = 5;
    frame(sim_now_ms);
    snprintf(n, sizeof(n), "%s_wifi2_list", tag);
    sim_shot(n);
    close_networks(s_pass_ta);
    lv_timer_handler();
    snprintf(n, sizeof(n), "%s_wifi3_editor", tag);
    sim_shot(n);
    leave();
}
