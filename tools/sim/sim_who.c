// Who's playing: the players, a new one; Home with the player's initial
#include <string.h>
#include "sim.h"
#include "../../main/gui/scr_who.c"

void sim_who(const char *tag)
{
    char n[64];
    lv_obj_clean(lv_screen_active());
    lv_obj_set_style_text_font(lv_screen_active(), FONT_12, 0);
    create(lv_screen_active());
    snprintf(n, sizeof(n), "%s_who", tag);
    sim_shot(n);
}
