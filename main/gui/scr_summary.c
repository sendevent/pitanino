// Summary after every run: the main result in a ring, progress over the last runs,
// and the details that matter for the mode.

#include <stdio.h>
#include <string.h>

#include "app_state.h"
#include "library.h"
#include "synth.h"
#include "gui_internal.h"
#include "theme.h"
#include "widgets.h"

#define HISTORY_BARS 6

static void again_clicked(lv_event_t *e)
{
    gui_start_mode(g_gui.mode);   // goes to the song list if the song is gone
}

static void next_clicked(lv_event_t *e)
{
    int n = library_count();
    if (n > 0 && gui_select_song((g_gui.song_idx + 1) % n)) gui_show(SCR_PLAY);
}

static void home_clicked(lv_event_t *e)
{
    gui_show(SCR_HOME);
}

static lv_obj_t *button(lv_obj_t *parent, const char *text, lv_color_t bg, lv_color_t fg, int w, lv_event_cb_t cb)
{
    lv_obj_t *b = theme_button(parent, bg);
    lv_obj_set_size(b, w, 30);
    lv_obj_set_style_radius(b, 15, 0);
    lv_obj_center(theme_label(b, FONT_M, fg, text));
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    return b;
}

static void tile(lv_obj_t *grid, int col, int row, const char *value, const char *caption)
{
    lv_obj_t *t = stat_tile(grid, value, caption, NULL);
    lv_obj_set_grid_cell(t, LV_GRID_ALIGN_STRETCH, col, 1, LV_GRID_ALIGN_STRETCH, row, 1);
}

static void create(lv_obj_t *scr)
{
    const history_rec_t *r = &g_gui.last;
    const practice_t *run = &g_gui.run;
    practice_mode_t mode = (practice_mode_t)r->mode;
    const library_song_t *song = mode == PRACTICE_FREE ? NULL : library_get(g_gui.song_idx);
    char buf[64];

    status_bar_t bar;
    char mode_name[16];
    snprintf(mode_name, sizeof(mode_name), "%s", practice_mode_name(mode));
    for (char *p = mode_name; *p; p++) {
        if (*p >= 'a' && *p <= 'z') *p -= 32;
    }
    snprintf(buf, sizeof(buf), "%s - %s", song ? song->title : "Free play",
             run->stopped && mode != PRACTICE_FREE ? "stopped" : "done");
    status_bar_create(&bar, scr, mode_name, theme_mode_color(mode), buf);
    snprintf(buf, sizeof(buf), "%lu:%02lu", (unsigned long)(r->elapsed_s / 60), (unsigned long)(r->elapsed_s % 60));
    status_bar_set_info(&bar, buf);
    status_bar_update(&bar);

    // Ring: accuracy for songs, notes per minute for free play
    lv_obj_t *arc = lv_arc_create(scr);
    lv_obj_set_pos(arc, 10, 26);
    lv_obj_set_size(arc, 74, 74);
    lv_arc_set_bg_angles(arc, 0, 360);
    lv_arc_set_rotation(arc, 270);
    lv_obj_remove_style(arc, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_color(arc, COL_TRACK, LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, theme_mode_color(mode), LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(arc, 8, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, 8, LV_PART_INDICATOR);
    practice_summary_t sum = practice_summarize(run);
    int value = mode == PRACTICE_FREE ? (int)(sum.notes_per_min + 0.5f) : (r->accuracy < 0 ? 0 : r->accuracy);
    lv_arc_set_range(arc, 0, 100);
    lv_arc_set_value(arc, value > 100 ? 100 : value);
    snprintf(buf, sizeof(buf), mode == PRACTICE_FREE ? "%d" : "%d%%", value);
    lv_obj_t *v = theme_label(arc, FONT_H2, COL_TEXT, buf);
    lv_obj_align(v, LV_ALIGN_CENTER, 0, -4);
    lv_obj_t *vc = theme_label(arc, FONT_S, COL_DIM, mode == PRACTICE_FREE ? "per min" : "right notes");
    lv_obj_align(vc, LV_ALIGN_CENTER, 0, 13);

    // Headline + progress bars of the last runs
    const char *headline = "Well played!";
    if (mode != PRACTICE_FREE) {
        if (r->accuracy >= 0 && g_gui.prev_best >= 0 && r->accuracy > g_gui.prev_best) headline = "New best!";
        else if (g_gui.prev_best < 0) headline = "First try done!";
        else if (r->accuracy >= 90) headline = "Excellent!";
        else if (r->accuracy < 50) headline = "Keep practising!";
    }
    lv_obj_t *h = theme_label(scr, FONT_XL, COL_AMBER, headline);
    lv_obj_set_pos(h, 96, 28);
    if (mode != PRACTICE_FREE && g_gui.prev_best >= 0 && r->accuracy >= 0) {
        int d = r->accuracy - g_gui.prev_best;
        snprintf(buf, sizeof(buf), d > 0 ? "+%d%% over your best" : d == 0 ? "same as your best" : "best so far: %d%%",
                 d > 0 ? d : g_gui.prev_best);
        lv_obj_set_pos(theme_label(scr, FONT_S, COL_DIM, buf), 96, 48);
    }
    history_rec_t hist[HISTORY_BARS];
    int n = library_history_recent(song ? song->name : "", mode, hist, HISTORY_BARS);
    for (int i = 0; i < n; i++) {
        int metric = mode == PRACTICE_FREE ? (int)(hist[i].elapsed_s ? hist[i].keys * 60 / hist[i].elapsed_s : 0)
                                           : (hist[i].accuracy < 0 ? 0 : hist[i].accuracy);
        if (metric > 100) metric = 100;
        int bh = 2 + metric * 26 / 100;
        lv_obj_t *b = theme_box(scr);
        lv_obj_set_pos(b, 96 + i * 13, 92 - bh);
        lv_obj_set_size(b, 10, bh);
        lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(b, 2, 0);
        lv_obj_set_style_bg_color(b, i == n - 1 ? theme_mode_color(mode) : lv_color_hex(0x3A4278), 0);
    }
    if (n > 1) {
        snprintf(buf, sizeof(buf), "last %d runs", n);
        lv_obj_set_pos(theme_label(scr, FONT_S, COL_DIM, buf), 96 + n * 13 + 4, 80);
    }

    // Detail tiles (2 rows of 3)
    lv_obj_t *grid = theme_box(scr);
    lv_obj_set_pos(grid, 10, 104);
    lv_obj_set_size(grid, 300, 76);
    lv_obj_set_layout(grid, LV_LAYOUT_GRID);
    static const int32_t cols[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static const int32_t rows[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    lv_obj_set_grid_dsc_array(grid, cols, rows);
    lv_obj_set_style_pad_column(grid, 6, 0);
    lv_obj_set_style_pad_row(grid, 6, 0);
    const practice_stats_t *st = &run->stats;
    char a[24], b[24], c[24], d[24], e2[24], f[24];
    if (mode == PRACTICE_FREE) {
        snprintf(a, sizeof(a), "%lu", (unsigned long)st->keys);
        snprintf(b, sizeof(b), "%lu:%02lu", (unsigned long)(r->elapsed_s / 60), (unsigned long)(r->elapsed_s % 60));
        snprintf(c, sizeof(c), "%d", (int)(sum.vel_mean + 0.5f));
        snprintf(d, sizeof(d), "%d-%d", st->keys ? st->vel_min : 0, st->vel_max);
        snprintf(e2, sizeof(e2), "%d", (int)(sum.notes_per_min + 0.5f));
        snprintf(f, sizeof(f), "%s", "");
        tile(grid, 0, 0, a, "notes");
        tile(grid, 1, 0, b, "playing time");
        tile(grid, 2, 0, e2, "notes / min");
        tile(grid, 0, 1, c, "avg loudness");
        tile(grid, 1, 1, d, "softest-loudest");
        tile(grid, 2, 1, synth_patch_name(g_state.instrument), "instrument");
    } else {
        snprintf(a, sizeof(a), "%lu/%lu", (unsigned long)st->hit, (unsigned long)st->expected);
        if (r->duration_pct >= 0) snprintf(b, sizeof(b), "%d%%", r->duration_pct);
        else strcpy(b, "-");
        if (r->tempo_bpm >= 0) snprintf(c, sizeof(c), LV_SYMBOL_BELL "%d", r->tempo_bpm);
        else strcpy(c, "-");
        snprintf(d, sizeof(d), "%lu", (unsigned long)st->wrong);
        snprintf(e2, sizeof(e2), "%lu", (unsigned long)st->best_streak);
        tile(grid, 0, 0, a, "notes hit");
        tile(grid, 1, 0, b, "right length");
        tile(grid, 2, 0, c, "your tempo");
        tile(grid, 0, 1, d, "wrong keys");
        tile(grid, 1, 1, e2, "best streak");
        if (mode == PRACTICE_GAME) {
            snprintf(f, sizeof(f), "%lu", (unsigned long)st->score);
            tile(grid, 2, 1, f, "score");
        } else if (r->timing_ms >= 0) {
            int bias = (int)sum.timing_bias_ms;
            snprintf(f, sizeof(f), "%+dms", bias);
            tile(grid, 2, 1, f, bias > 30 ? "a bit late" : bias < -30 ? "a bit early" : "on time");
        } else {
            snprintf(f, sizeof(f), "%lu", (unsigned long)st->missed);
            tile(grid, 2, 1, f, "missed");
        }
    }

    // Buttons
    lv_obj_t *btns = theme_box(scr);
    lv_obj_set_pos(btns, 10, 200);
    lv_obj_set_size(btns, 300, 32);
    lv_obj_set_flex_flow(btns, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(btns, 8, 0);
    lv_obj_t *again = button(btns, "Again", COL_TEAL, COL_BG, 110, again_clicked);
    if (mode != PRACTICE_FREE) button(btns, "Next song", COL_CARD, COL_TEXT, 120, next_clicked);
    button(btns, LV_SYMBOL_HOME, COL_CARD, COL_TEXT, 50, home_clicked);
    lv_group_focus_obj(again);
}

const gui_screen_t scr_summary = {.create = create};
