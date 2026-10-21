// Home: greeting, the week's practice days, the four modes and the chosen song.

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "app_state.h"
#include "beetles.h"
#include "library.h"
#include "synth.h"
#include "course.h"
#include "gui_internal.h"
#include "theme.h"
#include "views.h"
#include "widgets.h"

static status_bar_t s_bar;
static lv_obj_t *s_week;
static lv_obj_t *s_gear, *s_tile[6], *s_song_row;     // for up/down: 2x2 tiles, Beetles and the course below
static lv_obj_t *s_bar_items[4];                      // the bar's focusable items, left to right
static int s_bar_n;
static int s_week_shown;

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

// The Beetles tile: the newest open level ("new level" in sun until it is played)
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

// The course tile: the lesson its last learner is at; false: nobody has started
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

// "3 days this week" and a dot per day: teal = practised, sun ring = today
static void build_week(void)
{
    lv_obj_clean(s_week);
    int mask = library_week_mask();
    s_week_shown = mask;
    if (!library_storage_ok()) {
        // No storage partition: say so instead of an empty week that never fills
        lv_obj_t *l = theme_label(s_week, FONT_10, COL_DIM, tr(S_NOT_SAVED));
        lv_obj_set_width(l, 104);
        lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_align(l, LV_ALIGN_TOP_RIGHT, 0, 2);
        return;
    }
    if (mask < 0) {
        // No clock (no network): which day it is is unknown, count the runs instead
        char buf[48];
        uint32_t runs = library_run_count();
        snprintf(buf, sizeof(buf), trn(S_RUNS_SO_FAR, (long)runs), (long)runs);
        lv_obj_t *l = theme_label(s_week, FONT_10, COL_DIM, buf);
        lv_obj_align(l, LV_ALIGN_TOP_RIGHT, 0, 4);
        return;
    }
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    int today = (tm.tm_wday + 6) % 7;          // Monday first
    int days = 0;
    for (int d = 0; d < 7; d++) days += (mask >> d) & 1;
    char buf[48];
    snprintf(buf, sizeof(buf), trn(S_DAYS_THIS_WEEK, days), (long)days);
    lv_obj_t *l = theme_label(s_week, FONT_10, COL_DIM, buf);
    lv_obj_align(l, LV_ALIGN_TOP_RIGHT, 0, 0);
    for (int d = 0; d < 7; d++) {
        int x = 102 - (6 - d) * 13 - 10;   // right-aligned in the box
        bool done = (mask >> d) & 1;
        lv_obj_t *dot = theme_rect(s_week, x, 16, 10, 10, done ? COL_TEAL : COL_LINE, LV_RADIUS_CIRCLE);
        if (d == today && done) {
            lv_obj_set_style_outline_color(dot, COL_SUN, 0);       // around the fill, not over it
            lv_obj_set_style_outline_width(dot, 2, 0);
        } else if (d == today) {
            lv_obj_set_style_border_color(dot, COL_SUN, 0);
            lv_obj_set_style_border_width(dot, 2, 0);
            lv_obj_set_style_bg_opa(dot, LV_OPA_TRANSP, 0);
        }
        lv_obj_t *n = theme_label(s_week, FONT_10, d == today ? COL_SUN : COL_MUTE, tr_part(S_WEEKDAYS, d));
        lv_obj_set_width(n, 14);
        lv_obj_set_style_text_align(n, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(n, x - 2, 27);
    }
}

// The player's initial (or the mascot's bubble): who's playing
static void who_clicked(lv_event_t *e)
{
    g_gui.who_next = SCR_HOME;
    gui_show(SCR_WHO);
}

static void create(lv_obj_t *scr)
{
    g_gui.course_handoff = CO_HANDOFF_NONE;   // (a lesson's Beetles / song left for Home)
    status_bar_create(&s_bar, scr, "PYTANYANO", COL_SUN, "");
    status_bar_show_keyboard(&s_bar, true);

    // The bar's instrument, settings and Wi-Fi are buttons here (arrows: up from the tiles)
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

    // Pyta says hello: a speech bubble (an outline, not a button)
    mascot_create(scr, 10, 27, 30);
    lv_obj_t *bubble = theme_rect(scr, 50, 24, 154, 38, COL_BG, 12);
    lv_obj_add_flag(bubble, LV_OBJ_FLAG_CLICKABLE);    // (a tap: who's playing)
    lv_obj_add_event_cb(bubble, who_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_set_style_bg_opa(bubble, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(bubble, COL_LINE, 0);
    lv_obj_set_style_border_width(bubble, 1, 0);
    for (int i = 0; i < 2; i++) {                      // the bubble's dots towards Pyta
        lv_obj_t *d = theme_rect(scr, 42 + i * 4, 46 - i * 4, 4 + i * 2, 4 + i * 2, COL_LINE, LV_RADIUS_CIRCLE);
        (void)d;
    }
    const char *name = library_settings()->name;
    char hi[96];
    if (name[0]) snprintf(hi, sizeof(hi), tr(S_HI_NAME), name);
    else snprintf(hi, sizeof(hi), "%s", tr(S_HI));
    strlcat(hi, " ", sizeof(hi));
    // A course under way: today's lesson, else what shall we play
    const library_learner_t *me = &library_course()->l[library_profile()];
    if (me->name[0] && me->lessons_done > 0 && me->lessons_done < cs_lesson_count()) {
        char title[64], today[96];
        course_text(cs_lesson(me->lessons_done)->title, title, sizeof(title));
        snprintf(today, sizeof(today), tr(S_CO_TODAY), title);
        strlcat(hi, today, sizeof(hi));
    } else {
        strlcat(hi, tr(S_WHAT_TO_PLAY), sizeof(hi));
    }
    lv_obj_t *h = theme_label(bubble, FONT_12, COL_TEXT, hi);
    lv_obj_set_width(h, 142);
    lv_label_set_long_mode(h, LV_LABEL_LONG_DOT);
    lv_obj_set_style_max_height(h, 2 * FONT_12->line_height, 0);
    lv_obj_set_style_text_align(h, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(h);

    s_week = theme_box(scr);
    lv_obj_set_pos(s_week, 210, 23);
    lv_obj_set_size(s_week, 104, 40);
    build_week();

    // 2x2 mode tiles, Beetles and the course under them; the last mode used has the focus
    lv_obj_t *focus = NULL;
    for (int i = 0; i < 6; i++) {
        const tile_t *t = &s_tiles[i];
        bool low = i >= 4;                             // the lower row: a bit flatter
        lv_obj_t *b = theme_button(scr, COL_SURFACE);
        s_tile[i] = b;
        lv_obj_set_pos(b, 8 + (i % 2) * 156, low ? 158 : 66 + (i / 2) * 46);
        lv_obj_set_size(b, 148, low ? 40 : 42);
        lv_obj_t *disc = theme_rect(b, 8, low ? 7 : 8, 26, 26, theme_mode_color(t->mode), LV_RADIUS_CIRCLE);
        if (t->symbol) {
            lv_obj_center(theme_label(disc, FONT_14, COL_BG, t->symbol));
        } else {
            beetle_icon_create(disc, 4, 7, COL_BG);
        }
        // Long names (other languages) a size smaller, then cut with dots
        int nw = 100;
        const char *name_t = tr(t->name);
        const lv_font_t *nf = view_text_width(name_t, FONT_16) > nw ? FONT_14 : FONT_16;
        lv_obj_t *nm = theme_label(b, nf, COL_TEXT, name_t);
        lv_obj_set_pos(nm, 42, 2);
        lv_obj_set_width(nm, nw);
        lv_label_set_long_mode(nm, LV_LABEL_LONG_DOT);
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
        lv_obj_t *hn = theme_label(b, FONT_12, hint_col, hint);
        lv_obj_set_pos(hn, 42, 21);
        lv_obj_set_width(hn, nw);
        lv_label_set_long_mode(hn, LV_LABEL_LONG_DOT);
        lv_obj_add_event_cb(b, tile_clicked, LV_EVENT_CLICKED, (void *)t);
        if (t->mode == g_gui.mode) focus = b;
    }

    // The chosen song (tap to change) with its best result
    lv_obj_t *row = theme_button(scr, COL_SURFACE);
    s_song_row = row;
    lv_obj_set_pos(row, 8, 202);
    lv_obj_set_size(row, 304, 33);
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
    if (focus) lv_group_focus_obj(focus);
}

static void frame(uint32_t now)
{
    status_bar_update(&s_bar);
    // The clock arrives with Wi-Fi a little after start
    static uint32_t last;
    if (now - last > 2000) {
        last = now;
        if (library_week_mask() != s_week_shown) build_week();
    }
}

// Up and down move through the tiles as they look (2 x 2), not along the focus order; on the
// status bar, left and right walk its items (left is not "back" there) and up stays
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
    if (k != LV_KEY_UP && k != LV_KEY_DOWN) return false;
    int i = -1;
    for (int t = 0; t < 6; t++) {
        if (s_tile[t] == f) i = t;
    }
    lv_obj_t *to = NULL;
    bool on_bar = b >= 0;
    if (i >= 0) to = k == LV_KEY_UP ? (i >= 2 ? s_tile[i - 2] : s_bar.kbd) : (i < 4 ? s_tile[i + 2] : s_song_row);
    else if (on_bar && k == LV_KEY_DOWN) to = s_tile[0];
    else if (f == s_song_row && k == LV_KEY_UP) to = s_tile[4];
    if (!to) return false;                  // elsewhere: the usual previous / next
    lv_group_focus_obj(to);
    return true;
}

const gui_screen_t scr_home = {.create = create, .frame = frame, .key = key};
