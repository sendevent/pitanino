// The start-up check in its states: the sweep, the checklist filling in, ready (all
// fine: the countdown; something red: waiting)
#include <string.h>
#include "sim.h"
#include "../../main/gui/scr_splash.c"

static bool s_lcd = true, s_touch = true;
bool lcd_id_ok(void) { return s_lcd; }
bool touch_answers(void) { return s_touch; }

static void at(uint32_t ms, const char *name)
{
    sim_now_ms = s_open_ms + ms;
    frame(sim_now_ms);
    sim_shot(name);
}

void sim_splash(const char *tag)
{
    char n[64];
    static const struct { bool lcd, touch; wifi_state_t wifi; usb_state_t usb; const char *name; } cases[] = {
        {true, true, WIFI_STATE_UP, USB_STATE_CONNECTED, "green"},
        {true, false, WIFI_STATE_SKIPPED, USB_STATE_WAITING, "red"},
    };
    for (int c = 0; c < 2; c++) {
        s_lcd = cases[c].lcd;
        s_touch = cases[c].touch;
        g_state.volume_pct = 45;
        g_state.wifi_state = WIFI_STATE_CONNECTING;
        g_state.usb_state = USB_STATE_WAITING;
        strcpy(g_state.device_name, "Keystation 49 MK3");
        lv_obj_clean(lv_screen_active());
        create(lv_screen_active());
        if (c == 0) {
            snprintf(n, sizeof(n), "%s_splash1_sweep", tag);
            at(200, n);
            snprintf(n, sizeof(n), "%s_splash2_checking", tag);
            at(1500, n);
        }
        g_state.wifi_state = cases[c].wifi;
        g_state.usb_state = cases[c].usb;
        snprintf(n, sizeof(n), "%s_splash3_%s", tag, cases[c].name);
        at(4600, n);
    }
    leave();
}
