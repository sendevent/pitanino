// The note names with their signs (♯ ♭ ♮ merged into the UI fonts) at every size,
// in letters and in Do Re Mi
#include <stdio.h>
#include <string.h>
#include "sim.h"
#include "i18n.h"
#include "theme.h"

void sim_fonts(const char *tag)
{
    lv_obj_t *scr = lv_screen_active();
    lv_obj_clean(scr);
    const lv_font_t *fonts[] = {FONT_10, FONT_12, FONT_14, FONT_16, FONT_20};
    int y = 4;
    for (int f = 0; f < 5; f++) {
        for (int sol = 0; sol < 2; sol++) {
            char line[128] = "", nm[24];
            static const char *const sp[] = {"C#4", "Db", "Eb5", "F#", "Gb", "Ab3", "Bb", "Ebb"};
            for (size_t i = 0; i < sizeof(sp) / sizeof(sp[0]); i++) {
                i18n_note_name(sp[i], sol, true, true, nm, sizeof(nm));
                strlcat(line, nm, sizeof(line));
                strlcat(line, " ", sizeof(line));
            }
            strlcat(line, "\xE2\x99\xAE", sizeof(line));   // natural
            lv_obj_t *l = lv_label_create(scr);
            lv_obj_set_style_text_font(l, fonts[f], 0);
            lv_obj_set_style_text_color(l, COL_TEXT, 0);
            lv_label_set_text(l, line);
            lv_obj_set_pos(l, 4, y);
            y += lv_font_get_line_height(fonts[f]) + 2;
        }
    }
    char n[48];
    snprintf(n, sizeof(n), "%s_fonts_signs", tag);
    lv_timer_handler();
    sim_shot(n);
}
