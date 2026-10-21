// Home: one big scrollable list: the four modes, Beetles, the course and the chosen song.

#include <stdio.h>
#include <string.h>

#include "app_state.h"
#include "beetles.h"
#include "library.h"
#include "synth.h"
#include "course.h"
#include "gui_internal.h"
#include "theme.h"
#include "views.h"
#include "widgets.h"

// The list (Claude Design, "Home v2", with the song row kept out of it at the bottom): rows
// 294 x 46, radius 12, 6 apart, 8 from the left, 18 from the right (focus ring, gap, the
// 4 px scrollbar, edge); 3 fit, the fourth cut by the list's bottom edge, which with the
// always-on scrollbar says "more below". Under the list the chosen song, fixed.
#define HOME_LIST_Y   STATUS_H
#define SONG_Y        204
#define SONG_H        33
#define HOME_LIST_H   (SONG_Y - 2 - STATUS_H)
#define ROW_H         46
#define ROW_GAP       6
#define ROW_PAD_X     8
#define ROW_PAD_R     18
#define N_ROWS        6

static status_bar_t s_bar;
static lv_obj_t *s_gear, *s_list, *s_row[N_ROWS], *s_song_row;
static lv_obj_t *s_bar_items[4];                      // the bar's focusable items, left to right
static int s_bar_n;

typedef struct {
    practice_mode_t mode;
    i18n_str_t name;
    i18n_str_t hint;
    const char *symbol;
} tile_t;

static const tile_t s_tiles[] = {
    {PRACTICE_FREE, S_MODE_FREE, S_MODE_FREE_SUB, LV_SYMBOL_AUDIO},
    {PRACTICE_FOLLOW, S_MODE_FOLLOW, S_MODE_FOLLOW_SUB, LV_SYMBOL_LIST},
    {PRACTICE_TRAIN, S_MODE_TRAIN, S_MODE_TRAIN_SUB, LV_SYMBOL_BELL},
    {PRACTICE_GAME, S_MODE_GAME, S_MODE_GAME_SUB, LV_SYMBOL_PLAY},
    {4, S_MODE_BEETLES, S_MODE_BEETLES_SUB, NULL},       // not a song mode: its own screen
    {5, S_MODE_COURSE, S_MODE_COURSE_SUB, LV_SYMBOL_EDIT},   // the course: its own screen too
};

// The Beetles row: the newest open level ("new level" in sun until it is played)
static void beetles_where(char *out, size_t len, lv_color_t *col)
{
    const library_beetles_t *bt = library_beetles();
    int newest = LV_MIN(bt->unlocked, bt_level_count() - 1);   // (all passed: the last)
    bool fresh = bt->unlocked > 0 && bt->unlocked < bt_level_count() && bt->best[bt->unlocked] == 255;
    snprintf(out, len, tr(S_BT_LEVEL), newest + 1);
    if (fresh) {
        strlcat(out, " \xC2\xB7 ", len);                // " · "
        strlcat(out, tr(S_BT_NEW_LEVEL), len);
        *col = COL_SUN;
    } else {
        *col = COL_LILAC;
    }
}

// The course row: the lesson its last learner is at; false: nobody has started
static bool course_where(char *out, size_t len)
{
    const library_course_t *c = library_course();
    const library_learner_t *l = &c->l[c->current < LIBRARY_LEARNERS ? c->current : 0];
    if (!l->name[0]) return false;
    int next = l->lessons_done < cs_lesson_count() ? l->lessons_done + 1 : cs_lesson_count();
    snprintf(out, len, tr(S_CO_LESSON_N), next);
    return true;
}

static void tile_clicked(lv_event_t *e)
{
    const tile_t *t = lv_event_get_user_data(e);
    if (t->mode == 4) gui_show(SCR_BEETLES);
    else if (t->mode == 5 && library_profile_count() == 0) {
        g_gui.who_next = SCR_COURSE;               // the course needs a name first
        gui_show(SCR_WHO);
    } else if (t->mode == 5) gui_show(SCR_COURSE);
    else gui_start_mode(t->mode);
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

// The player's initial in the bar: who's playing
static void who_clicked(lv_event_t *e)
{
    g_gui.who_next = SCR_HOME;
    gui_show(SCR_WHO);
}

// A list row: a disc with an icon, the name, a hint under it, a chevron at the right. Depth
// from a top-to-bottom gradient, a lighter line along the top edge and one soft shadow
static lv_obj_t *row_create(lv_color_t disc_col, const char *symbol, lv_color_t symbol_col, bool beetle,
                            const char *name, const char *hint, lv_color_t hint_col)
{
    lv_obj_t *b = theme_button(s_list, COL_SURFACE);
    lv_obj_set_size(b, 320 - ROW_PAD_X - ROW_PAD_R, ROW_H);
    lv_obj_set_style_radius(b, 12, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x232B5E), 0);
    lv_obj_set_style_bg_grad_color(b, COL_SURFACE, 0);
    lv_obj_set_style_bg_grad_dir(b, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_border_color(b, COL_LINE, 0);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_set_style_border_side(b, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_shadow_width(b, 6, 0);
    lv_obj_set_style_shadow_offset_y(b, 3, 0);
    lv_obj_set_style_shadow_color(b, lv_color_hex(0x05071A), 0);
    lv_obj_set_style_shadow_opa(b, LV_OPA_60, 0);
    lv_obj_set_style_bg_color(b, COL_SURFACE2, LV_STATE_PRESSED);
    lv_obj_set_style_bg_grad_color(b, COL_SURFACE2, LV_STATE_PRESSED);
    lv_obj_add_flag(b, LV_OBJ_FLAG_SCROLL_ON_FOCUS);     // the list follows the arrow keys

    lv_obj_t *disc = theme_rect(b, 10, 7, 32, 32, disc_col, LV_RADIUS_CIRCLE);
    if (beetle) beetle_icon_create(disc, 7, 10, symbol_col);
    else if (symbol) lv_obj_center(theme_label(disc, FONT_14, symbol_col, symbol));

    // Long names (other languages) a size smaller, then cut with dots
    int nw = 180;
    const lv_font_t *nf = view_text_width(name, FONT_16) > nw ? FONT_14 : FONT_16;
    lv_obj_t *nm = theme_label(b, nf, COL_TEXT, name);
    lv_obj_set_pos(nm, 52, nf == FONT_16 ? 4 : 6);
    lv_obj_set_width(nm, nw);
    lv_label_set_long_mode(nm, LV_LABEL_LONG_DOT);
    lv_obj_t *hn = theme_label(b, FONT_12, hint_col, hint);
    lv_obj_set_pos(hn, 52, 25);
    lv_obj_set_width(hn, nw);
    lv_label_set_long_mode(hn, LV_LABEL_LONG_DOT);

    lv_obj_t *chev = theme_label(b, FONT_12, COL_MUTE, LV_SYMBOL_RIGHT);
    lv_obj_align(chev, LV_ALIGN_RIGHT_MID, -12, 0);
    return b;
}

static void create(lv_obj_t *scr)
{
    g_gui.course_handoff = CO_HANDOFF_NONE;   // (a lesson's Beetles / song left for Home)
    status_bar_create(&s_bar, scr, "PYTANYANO", COL_SUN, "");
    status_bar_show_keyboard(&s_bar, true);

    // The bar's instrument, settings and Wi-Fi are buttons here (arrows: up from the list)
    status_bar_make_buttons(&s_bar);
    s_bar_n = 0;
    s_bar_items[s_bar_n++] = s_bar.kbd;
    // Who's playing (a player named): their initial in a disc, then the gear
    if (library_profile_count() > 0) {
        char initial[5];
        who_initial(library_settings()->name, initial);
        lv_obj_t *who = status_bar_add_icon(&s_bar, "", COL_BG, who_clicked);
        lv_obj_set_size(who, 16, 16);
        lv_obj_set_style_bg_color(who, COL_SKY, 0);
        lv_obj_set_style_bg_opa(who, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(who, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_text_align(who, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(who, FONT_10, 0);
        lv_obj_set_style_pad_top(who, 2, 0);
        theme_set_text(who, initial);
        status_bar_focusable(who);
        s_bar_items[s_bar_n++] = who;
    }
    s_gear = status_bar_add_icon(&s_bar, LV_SYMBOL_SETTINGS, COL_DIM, settings_clicked);
    status_bar_focusable(s_gear);
    s_bar_items[s_bar_n++] = s_gear;
    s_bar_items[s_bar_n++] = s_bar.wifi;
    // The bar's focus order as it looks: instrument, settings, Wi-Fi
    lv_group_t *g = lv_group_get_default();
    if (g) {
        lv_group_remove_obj(s_bar.wifi);
        lv_group_add_obj(g, s_bar.wifi);
    }

    // The scrollbar's pale track, under the list (LVGL draws only the thumb)
    theme_rect(scr, 310, HOME_LIST_Y + 4, 4, HOME_LIST_H - 8, COL_SURFACE2, 2);

    // The list: a column of rows, the thumb always shown at the right edge
    s_list = theme_box(scr);
    lv_obj_set_pos(s_list, 0, HOME_LIST_Y);
    lv_obj_set_size(s_list, 320, HOME_LIST_H);
    lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_top(s_list, 6, 0);
    lv_obj_set_style_pad_bottom(s_list, 6, 0);
    lv_obj_set_style_pad_left(s_list, ROW_PAD_X, 0);
    lv_obj_set_style_pad_right(s_list, ROW_PAD_R, 0);
    lv_obj_set_style_pad_row(s_list, ROW_GAP, 0);
    lv_obj_add_flag(s_list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(s_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(s_list, LV_SCROLLBAR_MODE_ON);
    lv_obj_set_style_width(s_list, 4, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(s_list, 2, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(s_list, COL_MUTE, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(s_list, LV_OPA_COVER, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_right(s_list, 6, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_top(s_list, 4, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_bottom(s_list, 4, LV_PART_SCROLLBAR);

    // The modes, Beetles and the course; the last mode used has the focus
    lv_obj_t *focus = NULL;
    for (int i = 0; i < 6; i++) {
        const tile_t *t = &s_tiles[i];
        // Beetles and the course: where you are in them instead of the hint
        char where[40];
        const char *hint = tr(t->hint);
        lv_color_t hint_col = COL_DIM;
        if (t->mode == 4) {
            beetles_where(where, sizeof(where), &hint_col);
            hint = where;
        } else if (t->mode == 5 && course_where(where, sizeof(where))) {
            hint = where;
        }
        lv_obj_t *b = row_create(theme_mode_color(t->mode), t->symbol, COL_BG, t->symbol == NULL, tr(t->name), hint, hint_col);
        s_row[i] = b;
        lv_obj_add_event_cb(b, tile_clicked, LV_EVENT_CLICKED, (void *)t);
        if (t->mode == g_gui.mode) focus = b;
    }

    // The chosen song (tap to change) with its best result: a fixed row under the list
    lv_obj_t *row = theme_button(scr, COL_SURFACE);
    s_song_row = row;
    lv_obj_set_pos(row, 8, SONG_Y);
    lv_obj_set_size(row, 304, SONG_H);
    lv_obj_add_event_cb(row, songs_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *ic = theme_label(row, FONT_16, COL_SKY, LV_SYMBOL_AUDIO);
    lv_obj_align(ic, LV_ALIGN_LEFT_MID, 10, 0);
    const library_song_t *e = library_get(g_gui.song_idx);
    char buf[48];
    if (e) {
        snprintf(buf, sizeof(buf), tr(S_SONG_N_OF), g_gui.song_idx + 1, library_count());
        lv_obj_set_pos(theme_label(row, FONT_10, COL_DIM, buf), 34, 2);
        lv_obj_t *t = theme_label(row, FONT_14, COL_TEXT, e->title);
        lv_obj_set_pos(t, 34, 14);
        lv_obj_set_width(t, 150);
        lv_label_set_long_mode(t, LV_LABEL_LONG_DOT);
        // The best for the mode picked here (Game: at its level); Free play has no
        // score, so it shows the best of any mode
        int best = -1;
        if (g_gui.mode == PRACTICE_FREE) {
            for (int m = 1; m < 4; m++) {
                if (e->best[m] > best) best = e->best[m];
            }
        } else {
            best = library_best(e, g_gui.mode, LIBRARY_GAME_LEVEL(library_game()));
        }
        if (best >= 0) {
            snprintf(buf, sizeof(buf), tr(S_BEST_PCT), best);
            lv_obj_t *bl = theme_label(row, FONT_12, COL_TEAL, buf);
            lv_obj_align(bl, LV_ALIGN_RIGHT_MID, -60, 0);
            lv_obj_t *md = medals_create(row, history_medals(best));
            lv_obj_align(md, LV_ALIGN_RIGHT_MID, -22, 0);
        } else {
            lv_obj_t *nl = chip_create(row, tr(S_NEW), FONT_12, COL_SUN, COL_BG, 18);
            lv_obj_align(nl, LV_ALIGN_RIGHT_MID, -24, 0);
        }
    } else {
        snprintf(buf, sizeof(buf), tr(S_CHOOSE_SONG), library_count());
        lv_obj_t *t = theme_label(row, FONT_14, COL_TEXT, buf);
        lv_obj_align(t, LV_ALIGN_LEFT_MID, 34, 0);
    }
    lv_obj_t *chev = theme_label(row, FONT_14, COL_DIM, LV_SYMBOL_RIGHT);
    lv_obj_align(chev, LV_ALIGN_RIGHT_MID, -8, 0);

    lv_obj_update_layout(s_list);               // so the focus can scroll the list to its row
    if (focus) lv_group_focus_obj(focus);
}

static void frame(uint32_t now)
{
    status_bar_update(&s_bar);
}

// On the status bar, left and right walk its items (left is not "back" there), up stays and
// down enters the list; up from the first row returns to the bar. Elsewhere the usual
// previous / next, which walks the list top to bottom and ends on the song row
static bool key(uint32_t k)
{
    lv_obj_t *f = lv_group_get_focused(lv_group_get_default());
    int b = -1;
    for (int t = 0; t < s_bar_n; t++) {
        if (s_bar_items[t] == f) b = t;
    }
    if (b >= 0 && (k == LV_KEY_LEFT || k == LV_KEY_RIGHT || k == LV_KEY_UP)) {
        int to = k == LV_KEY_LEFT ? b - 1 : k == LV_KEY_RIGHT ? b + 1 : b;
        if (to >= 0 && to < s_bar_n && to != b) lv_group_focus_obj(s_bar_items[to]);
        return true;
    }
    if (b >= 0 && k == LV_KEY_DOWN) {
        lv_group_focus_obj(s_row[0]);
        return true;
    }
    if (f == s_row[0] && k == LV_KEY_UP) {
        lv_group_focus_obj(s_bar_items[0]);
        return true;
    }
    if (f == s_song_row && k == LV_KEY_DOWN) return true;          // the end: stay
    return false;
}

const gui_screen_t scr_home = {.create = create, .frame = frame, .key = key};
