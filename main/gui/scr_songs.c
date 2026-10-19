// Song list: built-in demo songs and uploaded ones, with level, best result and
// medals for the chosen mode. The footer leads to "Add songs".

#include <stdio.h>
#include <string.h>

#include "app_state.h"
#include "library.h"
#include "gui_internal.h"
#include "theme.h"
#include "widgets.h"

static lv_obj_t *s_list;
static lv_obj_t *s_mode_label;
static practice_mode_t s_mode;       // results shown for this mode

static void back_clicked(lv_event_t *e)
{
    gui_show(SCR_HOME);
}

static lv_obj_t *s_footer;
static lv_obj_t *s_scr, *s_card;     // the card: how to play the song just picked

static void card_close(void)
{
    if (!s_card) return;
    gui_modal_end();
    lv_obj_delete_async(s_card);         // (may be in its own click event)
    s_card = NULL;
}

static void card_mode_clicked(lv_event_t *e)
{
    gui_start_mode((practice_mode_t)(intptr_t)lv_event_get_user_data(e));
}

static void card_away_clicked(lv_event_t *e)
{
    if (lv_event_get_target(e) == s_card) card_close();      // a tap beside the card
}

// The song is chosen: the three ways to play it, right here (Back: the list again;
// Home then has it too)
static void show_modes(const library_song_t *e)
{
    static const struct {
        practice_mode_t mode;
        i18n_str_t hint;
        const char *symbol;
    } modes[] = {
        {PRACTICE_FOLLOW, S_MODE_FOLLOW_SUB, LV_SYMBOL_LIST},
        {PRACTICE_TRAIN, S_MODE_TRAIN_SUB, LV_SYMBOL_BELL},
        {PRACTICE_GAME, S_MODE_GAME_SUB, LV_SYMBOL_PLAY},
    };
    gui_modal_begin();
    s_card = theme_rect(s_scr, 0, 0, 320, 240, COL_BG, 0);           // dims the list
    lv_obj_set_style_bg_opa(s_card, LV_OPA_70, 0);
    lv_obj_add_flag(s_card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_card, card_away_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *p = theme_rect(s_card, 16, 28, 288, 184, COL_SURFACE, 12);
    lv_obj_set_style_border_color(p, COL_SKY, 0);
    lv_obj_set_style_border_width(p, 2, 0);
    lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);                        // taps don't fall through
    lv_obj_t *t = theme_label(p, FONT_16, COL_TEXT, e->title);
    lv_obj_set_pos(t, 12, 8);
    lv_obj_set_width(t, 260);
    lv_label_set_long_mode(t, LV_LABEL_LONG_DOT);
    lv_obj_set_pos(theme_label(p, FONT_12, COL_DIM, tr(S_HOW_TO_PLAY)), 12, 30);
    lv_obj_t *focus = NULL;
    for (int i = 0; i < 3; i++) {
        lv_obj_t *b = theme_button(p, COL_SURFACE2);
        lv_obj_set_pos(b, 10, 54 + i * 42);
        lv_obj_set_size(b, 264, 36);
        lv_obj_set_style_radius(b, 18, 0);
        lv_obj_t *disc = theme_rect(b, 6, 5, 26, 26, theme_mode_color(modes[i].mode), LV_RADIUS_CIRCLE);
        lv_obj_center(theme_label(disc, FONT_14, COL_BG, modes[i].symbol));
        lv_obj_t *nm = theme_label(b, FONT_14, COL_TEXT, theme_mode_name(modes[i].mode));
        lv_obj_align(nm, LV_ALIGN_LEFT_MID, 40, 0);
        lv_obj_t *hn = theme_label(b, FONT_12, COL_DIM, tr(modes[i].hint));
        lv_obj_align(hn, LV_ALIGN_RIGHT_MID, -14, 0);
        lv_obj_add_event_cb(b, card_mode_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)modes[i].mode);
        if (modes[i].mode == g_gui.mode || !focus) focus = b;
    }
    lv_group_focus_obj(focus);
}

static void song_clicked(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (!gui_select_song(idx)) {
        gui_toast(tr(S_CANT_OPEN));
        return;
    }
    // On the way to playing (a mode was picked first): straight there
    if (g_gui.after_songs == SCR_PLAY) gui_show(SCR_PLAY);
    else show_modes(library_get(idx));
}

static void add_clicked(lv_event_t *e)
{
    gui_show(SCR_ADD_SONGS);
}

// The best result in the mode shown
static int best_of(const library_song_t *e)
{
    return library_best(e, s_mode, LIBRARY_GAME_LEVEL(library_game()));
}

static void fill_list(void)
{
    lv_obj_clean(s_list);
    lv_obj_t *focus = NULL;
    for (int i = 0; i < library_count(); i++) {
        const library_song_t *e = library_get(i);
        lv_obj_t *row = theme_button(s_list, COL_SURFACE);
        lv_obj_set_size(row, 304, 40);
        lv_obj_set_style_outline_pad(row, 1, LV_STATE_FOCUSED);
        lv_obj_add_flag(row, LV_OBJ_FLAG_SCROLL_ON_FOCUS);

        static const uint32_t level_col[4] = {0, 0x2EC4A6, 0xFFC23D, 0xFF7AA8};   // hard: pink (coral means late/long)
        int lv = e->level >= 1 && e->level <= 3 ? e->level : 1;
        lv_obj_t *badge = theme_rect(row, 8, 8, 24, 24, COL_SURFACE2, 6);
        char num[4];
        snprintf(num, sizeof(num), "%d", lv);
        lv_obj_center(theme_label(badge, FONT_14, lv_color_hex(level_col[lv]), num));

        lv_obj_t *title = theme_label(row, FONT_14, COL_TEXT, e->title);
        lv_obj_set_width(title, 200);
        lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
        lv_obj_set_pos(title, 42, 4);
        char meta[96];
        snprintf(meta, sizeof(meta), "%s   %d/%d   " LV_SYMBOL_BELL " %d%s%s", tr(e->two_hands ? S_BOTH_HANDS : e->left_only ? S_LEFT_HAND : S_RIGHT_HAND),
                 e->ts_num, e->ts_den, e->bpm, e->builtin ? "" : "   ", e->builtin ? "" : tr(S_UPLOADED));
        lv_obj_set_pos(theme_label(row, FONT_10, COL_DIM, meta), 42, 23);

        int best = best_of(e);
        if (best >= 0) {
            char b[16];
            snprintf(b, sizeof(b), "%d%%", best);
            lv_obj_t *bl = theme_label(row, FONT_12, COL_TEAL, b);
            lv_obj_align(bl, LV_ALIGN_TOP_RIGHT, -10, 5);
            lv_obj_t *md = medals_create(row, history_medals(best));
            lv_obj_align(md, LV_ALIGN_BOTTOM_RIGHT, -10, -7);
        } else {
            lv_obj_t *nb = chip_create(row, tr(S_NEW), FONT_12, COL_SUN, COL_BG, 18);
            lv_obj_align(nb, LV_ALIGN_RIGHT_MID, -8, 0);
        }
        lv_obj_add_event_cb(row, song_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        if (i == g_gui.song_idx || !focus) focus = row;
    }
    if (focus) lv_group_focus_obj(focus);
}

static void mode_text(void)
{
    char buf[64];
    snprintf(buf, sizeof(buf), tr(S_FOR_MODE), theme_mode_name(s_mode));
    if (s_mode == PRACTICE_GAME) {
        // Game bests are per level: say which
        static const i18n_str_t lv[3] = {S_SEG_EASY, S_SEG_NORMAL, S_SEG_HARD};
        strlcat(buf, " - ", sizeof(buf));
        strlcat(buf, tr(lv[LIBRARY_GAME_LEVEL(library_game())]), sizeof(buf));
    }
    strlcat(buf, " " LV_SYMBOL_DOWN, sizeof(buf));
    lv_label_set_text(s_mode_label, buf);
    lv_obj_set_style_text_color(s_mode_label, theme_mode_color(s_mode), 0);
    lv_obj_set_style_border_color(lv_obj_get_parent(s_mode_label), theme_mode_color(s_mode), 0);
}

// The chip cycles the mode the results are shown for (and, on the way to playing,
// the mode that will start)
static void mode_clicked(lv_event_t *e)
{
    // Which results the list shows (the mode that starts stays the one picked on Home)
    s_mode = (practice_mode_t)((s_mode % 3) + 1);           // Follow -> Train -> Game -> Follow
    mode_text();
    fill_list();
    // The rows were added again at the end of the focus order: the footer goes after them
    if (s_footer) {
        lv_group_remove_obj(s_footer);
        lv_group_add_obj(lv_group_get_default(), s_footer);
    }
    lv_group_focus_obj(lv_event_get_target(e));
}

static void create(lv_obj_t *scr)
{
    s_footer = NULL;
    s_scr = scr;
    s_card = NULL;
    lv_obj_t *back;
    lv_obj_t *hdr = header_create(scr, tr(S_SONGS), back_clicked, &back);
    s_mode = g_gui.mode == PRACTICE_FREE ? PRACTICE_FOLLOW : g_gui.mode;
    lv_obj_t *chip = theme_button(hdr, COL_BAR);
    lv_obj_set_size(chip, LV_SIZE_CONTENT, 20);
    lv_obj_set_style_radius(chip, 10, 0);
    lv_obj_set_style_border_width(chip, 1, 0);
    lv_obj_set_style_pad_hor(chip, 8, 0);
    lv_obj_align(chip, LV_ALIGN_RIGHT_MID, -6, 0);
    s_mode_label = theme_label(chip, FONT_12, COL_SKY, "");
    lv_obj_center(s_mode_label);
    lv_obj_add_event_cb(chip, mode_clicked, LV_EVENT_CLICKED, NULL);
    mode_text();

    // Scrolling list
    s_list = theme_box(scr);
    lv_obj_add_flag(s_list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(s_list, 0, HEADER_H + 2);
    lv_obj_set_size(s_list, 320, 212 - HEADER_H - 2);
    lv_obj_set_style_pad_left(s_list, 8, 0);
    lv_obj_set_style_pad_ver(s_list, 4, 0);
    lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s_list, 4, 0);
    lv_obj_set_scrollbar_mode(s_list, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_style_width(s_list, 3, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(s_list, COL_SCROLL, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(s_list, LV_OPA_COVER, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(s_list, 2, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_right(s_list, 2, LV_PART_SCROLLBAR);
    fill_list();

    // Footer: how to add songs (opens the Add songs screen)
    lv_obj_t *ft = theme_button(scr, COL_BAR);
    s_footer = ft;
    lv_obj_set_style_radius(ft, 0, 0);
    lv_obj_set_style_outline_pad(ft, -2, LV_STATE_FOCUSED);
    lv_obj_set_pos(ft, 0, 214);
    lv_obj_set_size(ft, 320, 26);
    lv_obj_add_event_cb(ft, add_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *row = theme_box(ft);
    lv_obj_set_size(row, LV_SIZE_CONTENT, 26);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 6, 0);
    lv_obj_set_pos(row, 8, 0);
    theme_label(row, FONT_14, COL_SKY, LV_SYMBOL_UPLOAD);
    theme_label(row, FONT_12, COL_TEXT, tr(S_ADD_SONGS_COLON));
    bool up = g_state.wifi_state == WIFI_STATE_UP;
    theme_label(row, FONT_12, up ? COL_SKY : COL_DIM, up ? g_state.wifi_ip : tr(S_WIFI_OFF));
    char cnt[48];
    snprintf(cnt, sizeof(cnt), trn(S_N_SONGS, library_count()), (long)library_count());
    strlcat(cnt, "  ", sizeof(cnt));
    lv_obj_t *cr = theme_box(ft);
    lv_obj_set_size(cr, LV_SIZE_CONTENT, 26);
    lv_obj_set_flex_flow(cr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(cr, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    theme_label(cr, FONT_10, COL_DIM, cnt);
    theme_label(cr, FONT_12, wifi_color(), LV_SYMBOL_WIFI);
    lv_obj_align(cr, LV_ALIGN_RIGHT_MID, -8, 0);
}

// Back on the card: the list again
static bool key(uint32_t k)
{
    if (k != LV_KEY_ESC || !s_card) return false;
    card_close();
    return true;
}

static void leave(void)
{
    s_scr = s_card = NULL;
}

const gui_screen_t scr_songs = {.create = create, .key = key, .leave = leave};
