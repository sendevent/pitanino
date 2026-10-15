// The song list and the card after picking a song: how to play it
#include "sim.h"
#include "../../main/gui/scr_songs.c"

void sim_songs(const char *tag)
{
    char n[64];
    g_gui.after_songs = SCR_HOME;
    lv_obj_clean(lv_screen_active());
    create(lv_screen_active());
    snprintf(n, sizeof(n), "%s_songs1", tag);
    sim_shot(n);
    show_modes(library_get(0));
    snprintf(n, sizeof(n), "%s_songs2", tag);
    sim_shot(n);
    card_close();
    lv_obj_clean(lv_screen_active());
    leave();
}
