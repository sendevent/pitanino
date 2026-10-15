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
    lv_obj_clean(lv_screen_active());
}
