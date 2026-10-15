// Song list: built-in demo songs and uploaded ones, with the best result per song.

#include <stdio.h>
#include <string.h>

#include "app_state.h"
#include "library.h"
#include "gui_internal.h"
#include "theme.h"
#include "widgets.h"

static void back_clicked(lv_event_t *e)
{
    gui_show(SCR_HOME);
}

static void song_clicked(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (!gui_select_song(idx)) return;
    gui_show(g_gui.after_songs == SCR_PLAY ? SCR_PLAY : SCR_HOME);
}

static void create(lv_obj_t *scr)
{
    // Header: back + title + which mode the song is for
    lv_obj_t *hdr = theme_box(scr);
    lv_obj_set_size(hdr, 320, 28);
    lv_obj_set_style_bg_color(hdr, COL_BAR, 0);
    lv_obj_set_style_bg_opa(hdr, LV_OPA_COVER, 0);
    lv_obj_t *back = theme_button(hdr, COL_BAR);
    lv_obj_set_size(back, 36, 26);
    lv_obj_set_pos(back, 2, 1);
    lv_obj_center(theme_label(back, FONT_L, COL_TEXT, LV_SYMBOL_LEFT));
    lv_obj_add_event_cb(back, back_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *t = theme_label(hdr, FONT_L, COL_TEXT, "Songs");
    lv_obj_align(t, LV_ALIGN_LEFT_MID, 44, 0);
    if (g_gui.after_songs == SCR_PLAY) {
        char buf[32];
        snprintf(buf, sizeof(buf), "for %s", practice_mode_name(g_gui.mode));
        lv_obj_t *m = theme_label(hdr, FONT_S, theme_mode_color(g_gui.mode), buf);
        lv_obj_align(m, LV_ALIGN_RIGHT_MID, -8, 0);
    }

    // Scrolling list
    lv_obj_t *list = theme_box(scr);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(list, 0, 30);
    lv_obj_set_size(list, 320, 192);
    lv_obj_set_style_pad_hor(list, 8, 0);
    lv_obj_set_style_pad_ver(list, 2, 0);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, 4, 0);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_ACTIVE);

    lv_obj_t *focus = NULL;
    for (int i = 0; i < library_count(); i++) {
        const library_song_t *e = library_get(i);
        lv_obj_t *row = theme_button(list, i == g_gui.song_idx ? COL_CARD_HI : COL_CARD);
        lv_obj_set_size(row, LV_PCT(100), 34);
        lv_obj_set_style_radius(row, 8, 0);
        lv_obj_set_style_pad_hor(row, 10, 0);
        lv_obj_add_flag(row, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
        lv_obj_t *title = theme_label(row, FONT_M, COL_TEXT, e->title);
        lv_obj_set_width(title, 220);
        lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
        lv_obj_align(title, LV_ALIGN_TOP_LEFT, 0, 3);
        char meta[48];
        snprintf(meta, sizeof(meta), "%s  %d/%d  " LV_SYMBOL_BELL " %d%s", e->two_hands ? "both hands" : "one hand",
                 e->ts_num, e->ts_den, e->bpm, e->builtin ? "" : "  (uploaded)");
        lv_obj_t *ml = theme_label(row, FONT_S, COL_DIM, meta);
        lv_obj_align(ml, LV_ALIGN_BOTTOM_LEFT, 0, -3);
        int best = -1;   // the chosen mode's best; from Free play, the best of the song modes
        if (g_gui.mode == PRACTICE_FREE) {
            for (int m = 1; m < 4; m++) if (e->best[m] > best) best = e->best[m];
        } else if (g_gui.mode < 4) {
            best = e->best[g_gui.mode];
        }
        char badge[16];
        if (best >= 0) snprintf(badge, sizeof(badge), "%d%%", best);
        else strcpy(badge, "new");
        lv_obj_t *bl = theme_label(row, FONT_S, best >= 0 ? COL_TEAL : COL_AMBER, badge);
        lv_obj_align(bl, LV_ALIGN_RIGHT_MID, 0, 0);
        lv_obj_add_event_cb(row, song_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        if (i == g_gui.song_idx || !focus) focus = row;
    }
    if (focus) lv_group_focus_obj(focus);

    // Footer: how to add songs
    lv_obj_t *ft = theme_box(scr);
    lv_obj_set_pos(ft, 0, 222);
    lv_obj_set_size(ft, 320, 18);
    lv_obj_set_style_bg_color(ft, COL_BAR, 0);
    lv_obj_set_style_bg_opa(ft, LV_OPA_COVER, 0);
    char foot[64];
    if (g_state.wifi_state == WIFI_STATE_UP) {
        snprintf(foot, sizeof(foot), "%d songs  -  add more at http://%s", library_count(), g_state.wifi_ip);
    } else {
        snprintf(foot, sizeof(foot), "%d songs  -  " LV_SYMBOL_LEFT LV_SYMBOL_RIGHT " move, " LV_SYMBOL_PLAY " pick",
                 library_count());
    }
    lv_obj_t *fl = theme_label(ft, FONT_S, COL_FAINT, foot);
    lv_obj_align(fl, LV_ALIGN_LEFT_MID, 8, 0);
}

const gui_screen_t scr_songs = {.create = create};
