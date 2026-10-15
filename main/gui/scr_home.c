// Home: pick a mode (Free play, Follow, Train, Game), the song, or settings.

#include <stdio.h>
#include <string.h>

#include "app_state.h"
#include "library.h"
#include "synth.h"
#include "gui_internal.h"
#include "theme.h"
#include "widgets.h"

static status_bar_t s_bar;
static lv_obj_t *s_song_label;

typedef struct {
    practice_mode_t mode;
    const char *name;
    const char *hint;
    const char *symbol;
} tile_t;

static const tile_t s_tiles[] = {
    {PRACTICE_FREE, "Free play", "Paper score, just play", LV_SYMBOL_AUDIO},
    {PRACTICE_FOLLOW, "Follow", "Notes scroll on screen", LV_SYMBOL_LIST},
    {PRACTICE_TRAIN, "Train", "Hold each note right", LV_SYMBOL_EYE_OPEN},
    {PRACTICE_GAME, "Game", "Catch notes, keep lives", LV_SYMBOL_PLAY},
};

static void tile_clicked(lv_event_t *e)
{
    const tile_t *t = lv_event_get_user_data(e);
    gui_start_mode(t->mode);
}

static void songs_clicked(lv_event_t *e)
{
    g_gui.after_songs = SCR_HOME;
    gui_show(SCR_SONGS);
}

static void settings_clicked(lv_event_t *e)
{
    gui_show(SCR_SETTINGS);
}

static void create(lv_obj_t *scr)
{
    status_bar_create(&s_bar, scr, "PYTANYANO", COL_AMBER, g_state.usb_state == USB_STATE_CONNECTED ?
                      g_state.device_name : "Plug in keyboard");

    // Title row: question + instrument + settings
    lv_obj_t *row = theme_box(scr);
    lv_obj_set_pos(row, 10, 24);
    lv_obj_set_size(row, 300, 24);
    theme_label(row, FONT_XL, COL_TEXT, "What shall we play?");
    lv_obj_t *gear = theme_button(row, COL_CARD);
    lv_obj_set_size(gear, 40, 22);
    lv_obj_align(gear, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_t *gl = theme_label(gear, FONT_L, COL_DIM, LV_SYMBOL_SETTINGS);
    lv_obj_center(gl);
    lv_obj_add_event_cb(gear, settings_clicked, LV_EVENT_CLICKED, NULL);

    // 2x2 mode tiles
    for (int i = 0; i < 4; i++) {
        const tile_t *t = &s_tiles[i];
        lv_obj_t *b = theme_button(scr, i == 3 ? lv_color_hex(0x2A1F3D) : COL_CARD);
        lv_obj_set_pos(b, 10 + (i % 2) * 154, 52 + (i / 2) * 76);
        lv_obj_set_size(b, 146, 70);
        lv_obj_set_style_pad_all(b, 8, 0);
        lv_obj_t *ic = theme_label(b, FONT_H2, theme_mode_color(t->mode), t->symbol);
        lv_obj_align(ic, LV_ALIGN_TOP_LEFT, 0, 0);
        lv_obj_t *nm = theme_label(b, FONT_L, COL_TEXT, t->name);
        lv_obj_align(nm, LV_ALIGN_BOTTOM_LEFT, 0, -12);
        lv_obj_t *hn = theme_label(b, FONT_S, COL_DIM, t->hint);
        lv_obj_align(hn, LV_ALIGN_BOTTOM_LEFT, 0, 0);
        lv_obj_add_event_cb(b, tile_clicked, LV_EVENT_CLICKED, (void *)t);
    }

    // Bottom: chosen song (tap to change) and its best result
    lv_obj_t *bottom = theme_button(scr, COL_BAR);
    lv_obj_set_style_radius(bottom, 0, 0);
    lv_obj_set_pos(bottom, 0, 210);
    lv_obj_set_size(bottom, 320, 30);
    lv_obj_set_style_pad_hor(bottom, 10, 0);
    s_song_label = theme_label(bottom, FONT_M, COL_DIM, "");
    lv_obj_align(s_song_label, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_set_width(s_song_label, 300);
    lv_label_set_long_mode(s_song_label, LV_LABEL_LONG_DOT);
    const library_song_t *e = library_get(g_gui.song_idx);
    char buf[96];
    if (e) {
        int best = -1;
        for (int m = 1; m < 4; m++) {
            if (e->best[m] > best) best = e->best[m];
        }
        if (best >= 0) snprintf(buf, sizeof(buf), LV_SYMBOL_LIST "  %s   best %d%%", e->title, best);
        else snprintf(buf, sizeof(buf), LV_SYMBOL_LIST "  %s", e->title);
    } else {
        snprintf(buf, sizeof(buf), LV_SYMBOL_LIST "  Choose a song (%d available)", library_count());
    }
    lv_label_set_text(s_song_label, buf);
    lv_obj_add_event_cb(bottom, songs_clicked, LV_EVENT_CLICKED, NULL);

    char info[40];
    snprintf(info, sizeof(info), "%s", synth_patch_name(g_state.instrument));
    status_bar_set_info(&s_bar, info);
}

static void frame(uint32_t now)
{
    status_bar_update(&s_bar);
    const char *dev = g_state.usb_state == USB_STATE_CONNECTED ? g_state.device_name : "Plug in keyboard";
    if (strcmp(lv_label_get_text(s_bar.title), dev) != 0) lv_label_set_text(s_bar.title, dev);
}

const gui_screen_t scr_home = {.create = create, .frame = frame};
