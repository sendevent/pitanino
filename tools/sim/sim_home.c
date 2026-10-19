// The Home screen (the Beetles tile: a level, "new level")
#include "sim.h"
#include "../../main/gui/scr_home.c"

void sim_home(const char *tag)
{
    char n[64];
    library_beetles_t *b = library_beetles();
    memset(b, 0, sizeof(*b));
    memset(b->best, 255, sizeof(b->best));
    b->unlocked = 4;
    b->best[0] = 100;
    for (int i = 0; i < 2; i++) {
        if (i) b->best[4] = 70;                         // the new level played: no "new level"
        lv_obj_clean(lv_screen_active());
        create(lv_screen_active());
        snprintf(n, sizeof(n), "%s_home%d", tag, i + 1);
        sim_shot(n);
    }
    // A course under way: today's lesson in Pyta's bubble
    library_learner_t *me = &library_course()->l[library_profile()];
    uint8_t was = me->lessons_done;
    me->lessons_done = 13;
    lv_obj_clean(lv_screen_active());
    create(lv_screen_active());
    snprintf(n, sizeof(n), "%s_home_today", tag);
    sim_shot(n);
    me->lessons_done = was;
    // The status bar's dialogs
    lv_obj_clean(lv_screen_active());
    create(lv_screen_active());
    dialog_instrument();
    snprintf(n, sizeof(n), "%s_dlg_instrument", tag);
    sim_shot(n);
    strcpy(g_state.wifi_ssid, "Home Wi-Fi");
    g_state.wifi_state = WIFI_STATE_CONNECTING;
    g_state.wifi_reason = 201;
    g_state.wifi_attempts = 3;
    lv_timer_handler();
    dialog_wifi();
    lv_timer_handler();
    snprintf(n, sizeof(n), "%s_dlg_wifi_fail", tag);
    sim_shot(n);
    g_state.wifi_state = WIFI_STATE_SKIPPED;
    dialog_wifi();
    lv_timer_handler();
    snprintf(n, sizeof(n), "%s_dlg_wifi_skipped", tag);
    sim_shot(n);
    g_state.wifi_state = WIFI_STATE_DISABLED;
    dialog_wifi();
    lv_timer_handler();
    snprintf(n, sizeof(n), "%s_dlg_wifi_disabled", tag);
    sim_shot(n);
    g_state.wifi_state = WIFI_STATE_UP;
    strcpy(g_state.wifi_ip, "192.168.2.57");
    dialog_wifi();
    lv_timer_handler();
    snprintf(n, sizeof(n), "%s_dlg_wifi_up", tag);
    sim_shot(n);
    dialog_close();
    lv_timer_handler();                                  // (the async delete)
    g_state.wifi_state = WIFI_STATE_OFF;
    lv_obj_clean(lv_screen_active());
}
