// Summary after every run: the main result in a ring, a cheer, progress over the last
// runs, timing and note-length breakdowns, tempo and streak. Again / Next song / Home.

#include <stdio.h>
#include <string.h>

#include "app_state.h"
#include "library.h"
#include "synth.h"
#include "gui_internal.h"
#include "theme.h"
#include "views.h"
#include "widgets.h"

#define HISTORY_BARS 6

static void again_clicked(lv_event_t *e)
{
    gui_start_mode(g_gui.mode);   // goes to the song list if the song is gone
}

static void next_clicked(lv_event_t *e)
{
    // The next song that opens (one that can't be read is skipped)
    int n = library_count();
    for (int k = 1; k <= n; k++) {
        if (gui_select_song((g_gui.song_idx + k) % n)) {
            gui_show(SCR_PLAY);
            return;
        }
    }
    gui_toast(tr(S_CANT_OPEN));
}

// (handed over by the course: back to it)
static void home_clicked(lv_event_t *e)
{
    gui_show(g_gui.course_handoff ? SCR_COURSE : SCR_HOME);
}

static lv_obj_t *button(lv_obj_t *parent, int x, int w, const char *text, lv_color_t bg, lv_color_t fg,
                        const lv_font_t *font, lv_event_cb_t cb)
{
    lv_obj_t *b = theme_button(parent, bg);
    lv_obj_set_pos(b, x, 192);
    lv_obj_set_size(b, w, 38);
    lv_obj_set_style_radius(b, 19, 0);
    lv_obj_center(theme_label(b, font, fg, text));
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    return b;
}

// Label "timing" with coloured counts on the right, and a stacked bar under it
static void stacked(lv_obj_t *scr, int y, const char *title, const char *const names[3], const uint32_t n[3],
                    const lv_color_t col[3], const char *note)
{
    const int x = 8, w = 196;
    lv_obj_set_pos(theme_label(scr, FONT_10, COL_DIM, title), x, y);
    uint32_t total = n[0] + n[1] + n[2];
    if (note) {
        // Nothing to count (it waited for each note): say why
        lv_obj_t *l = theme_label(scr, FONT_10, COL_MUTE, note);
        lv_obj_set_pos(l, x, y);
        lv_obj_update_layout(l);
        lv_obj_set_x(l, x + w - lv_obj_get_width(l));
        theme_rect(scr, x, y + 15, w, 10, COL_SURFACE2, 5);
        return;
    }
    lv_obj_t *row = theme_box(scr);
    lv_obj_set_size(row, LV_SIZE_CONTENT, 14);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, 6, 0);
    for (int i = 0; i < 3; i++) {
        char buf[40];
        snprintf(buf, sizeof(buf), "%s %lu", names[i], (unsigned long)n[i]);
        theme_label(row, FONT_10, col[i], buf);
    }
    lv_obj_update_layout(row);
    lv_obj_set_pos(row, x + w - lv_obj_get_width(row), y);
    lv_obj_t *track = theme_rect(scr, x, y + 15, w, 10, COL_SURFACE2, 5);
    if (!total) return;
    // Segments from the left; the track's rounded ends clip them
    lv_obj_set_style_clip_corner(track, true, 0);
    int px = 0;
    for (int i = 0; i < 3; i++) {
        int sw = i == 2 ? w - px : (int)((uint64_t)w * n[i] / total);
        if (n[i] && sw < 3) sw = 3;
        if (sw > w - px) sw = w - px;
        if (sw > 0 && n[i]) theme_rect(track, px, 0, sw, 10, col[i], 0);
        px += sw;
    }
}

static lv_obj_t *small_tile(lv_obj_t *scr, int y, const char *icon, const char *value, const char *unit)
{
    lv_obj_t *t = theme_rect(scr, 212, y, 100, 30, COL_SURFACE, 8);
    lv_obj_t *row = theme_box(t);
    lv_obj_set_size(row, LV_SIZE_CONTENT, 30);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 5, 0);
    lv_obj_set_pos(row, 8, 0);
    if (icon) theme_label(row, FONT_12, COL_DIM, icon);
    theme_label(row, FONT_16, COL_TEXT, value);
    theme_label(row, FONT_10, COL_DIM, unit);
    return t;
}

static void create(lv_obj_t *scr)
{
    const history_rec_t *r = &g_gui.last;
    const practice_t *run = &g_gui.run;
    practice_mode_t mode = (practice_mode_t)r->mode;
    bool free_play = mode == PRACTICE_FREE;
    const library_song_t *song = free_play ? NULL : library_get(g_gui.song_idx);
    const practice_stats_t *st = &run->stats;
    practice_summary_t sum = practice_summarize(run);
    char buf[96];

    status_bar_t bar;
    snprintf(buf, sizeof(buf), "%s - %s", song ? song->title : "", tr(run->stopped && !free_play ? S_STOPPED : S_DONE));
    status_bar_create(&bar, scr, theme_mode_caps(mode), theme_mode_color(mode), free_play ? tr(S_DONE) : buf);
    snprintf(buf, sizeof(buf), "%lu:%02lu", (unsigned long)(r->elapsed_s / 60), (unsigned long)(r->elapsed_s % 60));
    status_bar_set_info(&bar, buf);
    lv_obj_remove_flag(bar.wifi, LV_OBJ_FLAG_CLICKABLE);   // a stray tap must not leave the results

    // Ring: right notes for songs, notes per minute for free play
    lv_obj_t *arc = lv_arc_create(scr);
    lv_obj_set_pos(arc, 10, 26);
    lv_obj_set_size(arc, 76, 76);
    lv_arc_set_bg_angles(arc, 0, 360);
    lv_arc_set_rotation(arc, 270);
    lv_obj_remove_style(arc, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_color(arc, COL_SURFACE2, LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, COL_TEAL, LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(arc, 7, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, 7, LV_PART_INDICATOR);
    int value = free_play ? (int)(sum.notes_per_min + 0.5f) : (r->accuracy < 0 ? 0 : r->accuracy);
    lv_arc_set_range(arc, 0, 100);
    // Free play: notes per minute is no percentage, so the ring stays empty around it
    lv_arc_set_value(arc, free_play ? 0 : value > 100 ? 100 : value);
    snprintf(buf, sizeof(buf), free_play ? "%d" : "%d%%", value);
    lv_obj_t *v = theme_label(arc, FONT_20, COL_TEXT, buf);
    lv_obj_align(v, LV_ALIGN_CENTER, 0, -5);
    lv_obj_t *vc = theme_label(arc, FONT_10, COL_DIM, tr(free_play ? S_PER_MIN : S_RIGHT_NOTES));
    lv_obj_align(vc, LV_ALIGN_CENTER, 0, 12);

    // Cheer and how it compares
    const char *name = library_settings()->name;
    const char *cheer = tr(S_CHEER_PLAYED);
    const char *sub = NULL;
    bool best_now = false;
    if (!free_play) {
        int acc = r->accuracy;
        cheer = tr(acc >= 95 ? S_CHEER_EXCELLENT : acc >= 80 ? S_CHEER_SUPER : acc >= 60 ? S_CHEER_WELL_DONE
                   : acc >= 35 ? S_CHEER_NICE_TRY : S_CHEER_KEEP_GOING);
        if (acc >= 0 && (g_gui.prev_best < 0 || acc > g_gui.prev_best)) {
            best_now = true;
            sub = tr(g_gui.prev_best < 0 ? S_FIRST_TIME : S_YOUR_BEST);
        }
        if (!sub && g_gui.prev_best >= 0) {
            snprintf(buf, sizeof(buf), tr(S_BEST_SO_FAR), g_gui.prev_best);
            sub = buf;
        }
        // Game: the score record of this level, and who holds it
        if (mode == PRACTICE_GAME) {
            if (g_gui.new_record) {
                best_now = true;
                snprintf(buf, sizeof(buf), tr(S_NEW_RECORD), (unsigned long)st->score);
                sub = buf;
            } else if (g_gui.prev_record > 0) {
                if (g_gui.prev_holder[0]) {
                    snprintf(buf, sizeof(buf), tr(S_RECORD_BY), (unsigned long)g_gui.prev_record, g_gui.prev_holder);
                } else {
                    snprintf(buf, sizeof(buf), tr(S_RECORD), (unsigned long)g_gui.prev_record);
                }
                best_now = false;
                sub = buf;
            }
        }
    }
    mascot_create(scr, 96, 26, 26);
    char cheer_buf[80];
    if (name[0]) snprintf(cheer_buf, sizeof(cheer_buf), "%s, %s!", cheer, name);
    else snprintf(cheer_buf, sizeof(cheer_buf), "%s!", cheer);
    // Too long with the name (other languages): a size smaller, the name stays
    lv_obj_t *h = theme_label(scr, view_text_width(cheer_buf, FONT_20) > 186 ? FONT_16 : FONT_20, COL_SUN, cheer_buf);
    lv_obj_set_pos(h, 128, 26);
    lv_obj_set_width(h, 186);
    lv_label_set_long_mode(h, LV_LABEL_LONG_DOT);
    if (sub) {
        char line[112];
        snprintf(line, sizeof(line), "%s%s", best_now ? LV_SYMBOL_OK " " : "", sub);
        lv_obj_set_pos(theme_label(scr, FONT_12, best_now ? COL_TEAL : COL_DIM, line), 98, 54);
    }

    // Last runs of this song and mode
    history_rec_t hist[HISTORY_BARS];
    int n = library_history_recent(song ? song->name : "", mode, library_profile(), hist, HISTORY_BARS);
    if (n > 1) {
        snprintf(buf, sizeof(buf), trn(S_LAST_RUNS, n), (long)n);
        lv_obj_set_pos(theme_label(scr, FONT_10, COL_DIM, buf), 98, 74);
    }
    if (n > 0) theme_rect(scr, 98, 104, 144, 1, COL_LINE, 0);
    for (int i = 0; i < n; i++) {
        int metric = free_play ? (int)(hist[i].elapsed_s ? hist[i].keys * 60 / hist[i].elapsed_s : 0)
                               : (hist[i].accuracy < 0 ? 0 : hist[i].accuracy);
        if (metric > 100) metric = 100;
        int bh = 2 + metric * 26 / 100;
        theme_rect(scr, 160 + i * 14, 104 - bh, 10, bh, i == n - 1 ? COL_TEAL : COL_LINE, 2);
    }

    // Right column: score (game), notes hit (others)
    if (mode == PRACTICE_GAME) {
        lv_obj_t *sl = theme_label(scr, FONT_10, COL_DIM, tr(S_SCORE));
        lv_obj_align(sl, LV_ALIGN_TOP_RIGHT, -8, 70);
        snprintf(buf, sizeof(buf), "%lu", (unsigned long)st->score);
        lv_obj_t *sv = theme_label(scr, FONT_20, COL_TEXT, buf);
        lv_obj_align(sv, LV_ALIGN_TOP_RIGHT, -8, 82);
    } else if (!free_play) {
        lv_obj_t *sl = theme_label(scr, FONT_10, COL_DIM, tr(S_NOTES));
        lv_obj_align(sl, LV_ALIGN_TOP_RIGHT, -8, 70);
        snprintf(buf, sizeof(buf), "%lu/%lu", (unsigned long)st->hit, (unsigned long)st->expected);
        lv_obj_t *sv = theme_label(scr, FONT_20, COL_TEXT, buf);
        lv_obj_align(sv, LV_ALIGN_TOP_RIGHT, -8, 82);
    }
    if (!free_play && r->accuracy >= 0) {
        lv_obj_t *md = medals_create(scr, history_medals(r->accuracy));
        lv_obj_align(md, LV_ALIGN_TOP_RIGHT, -8, 106);
    }

    if (free_play) {
        // Free play: how much, how loud
        snprintf(buf, sizeof(buf), "%lu", (unsigned long)st->keys);
        stat_tile(scr, 8, 116, 96, 48, buf, tr(S_NOTES), NULL);
        snprintf(buf, sizeof(buf), "%d-%d", st->keys ? st->vel_min : 0, st->vel_max);
        stat_tile(scr, 110, 116, 96, 48, buf, tr(S_SOFT_LOUD), NULL);
        lv_obj_t *sv;
        stat_tile(scr, 212, 116, 100, 48, theme_patch_name(g_state.instrument), tr(S_SOUND), &sv);
        lv_obj_set_style_text_font(sv, FONT_14, 0);
        lv_obj_set_width(sv, 86);
        lv_label_set_long_mode(sv, LV_LABEL_LONG_DOT);
    } else {
        const char *const tnames[3] = {tr(S_EARLY), tr(S_ON_TIME), tr(S_LATE)};
        const char *const lnames[3] = {tr(S_SHORT), tr(S_OK), tr(S_LONG)};
        const lv_color_t tcol[3] = {COL_SKY, COL_TEAL, COL_CORAL};
        const lv_color_t lcol[3] = {COL_SUN, COL_TEAL, COL_CORAL};
        uint32_t tn[3] = {st->early, st->on_time, st->late};
        uint32_t ln[3] = {st->dur_short, st->dur_good, st->dur_long};
        stacked(scr, 116, tr(S_TIMING), tnames, tn, tcol, run->cfg.wait_for_notes ? tr(S_IT_WAITED) : NULL);
        stacked(scr, 152, tr(S_NOTE_LENGTH), lnames, ln, lcol, NULL);
        // Tempo played (of the written one) and the best streak
        char tv[12], tu[32];
        // The tempo set at the start (a sped-up game ends faster than that)
        int written = song ? (int)(song->bpm * run->start_scale + 0.5f) : 0;
        snprintf(tv, sizeof(tv), "%d", r->tempo_bpm >= 0 ? r->tempo_bpm : 0);
        snprintf(tu, sizeof(tu), tr(S_OF_N), written);
        small_tile(scr, 116, LV_SYMBOL_BELL, tv, tu);
        snprintf(tv, sizeof(tv), "%lu", (unsigned long)st->best_streak);
        small_tile(scr, 152, NULL, tv, tr(S_BEST_STREAK));
    }

    // Buttons
    snprintf(buf, sizeof(buf), LV_SYMBOL_REFRESH "  %s", tr(S_AGAIN));
    lv_obj_t *again = button(scr, 8, 116, buf, COL_TEAL, COL_BG, FONT_16, again_clicked);
    if (g_gui.course_handoff == CO_HANDOFF_SONG) {
        // The course asked for this run: it hears how it went; on is back to it
        g_gui.course_result = true;
        if (r->accuracy > g_gui.course_pct) g_gui.course_pct = r->accuracy;
        snprintf(buf, sizeof(buf), "%s  " LV_SYMBOL_NEXT, tr(S_CO_BACK_TO_COURSE));
        lv_obj_t *back = button(scr, 134, 178, buf, COL_SKY, COL_BG, FONT_14, home_clicked);
        lv_group_focus_obj(back);
        return;
    }
    snprintf(buf, sizeof(buf), "%s  " LV_SYMBOL_NEXT, tr(S_NEXT_SONG));
    if (!free_play) button(scr, 134, 124, buf, COL_SURFACE2, COL_TEXT, FONT_14, next_clicked);
    button(scr, 268, 44, LV_SYMBOL_HOME, COL_SURFACE2, COL_TEXT, FONT_16, home_clicked);
    lv_group_focus_obj(again);
}

const gui_screen_t scr_summary = {.create = create};
