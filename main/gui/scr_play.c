// Play screen for every mode. Free play shows the instrument and live numbers; Follow
// a scrolling score; Train the roll with filling bars; Game the runner. All modes run
// the practice engine, so every run ends in a summary and the history.
//
// Keys: BOOT short / arrows = instrument, BOOT long / Play / Stop / tap the top bar = end.

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "app_state.h"
#include "library.h"
#include "midi.h"
#include "synth.h"
#include "notation.h"
#include "gui_internal.h"
#include "theme.h"
#include "views.h"
#include "widgets.h"

#define AUTO_VEL 64

static const char *TAG = "PLAY";

static status_bar_t s_bar;
static lv_obj_t *s_view;
static keystrip_t s_keys;
static lv_obj_t *s_bottom;
static lv_obj_t *s_countdown;
static lv_obj_t *s_free_instr, *s_free_time, *s_free_notes, *s_free_rate, *s_free_dyn;
static uint8_t *s_auto;              // accompaniment: 0 not started, 1 sounding, 2 done
static uint32_t s_seen_missed;
static bool s_ending;

static practice_t *run(void) { return &g_gui.run; }

// --------------------------------------------------------------------------- run lifecycle

static void stop_accompaniment(void)
{
    if (!s_auto || !run()->song) return;
    for (uint32_t i = 0; i < run()->song->n_notes; i++) {
        if (s_auto[i] == 1) midi_post(0x80, run()->song->notes[i].pitch, 0);
        s_auto[i] = 2;
    }
}

static void end_run(void)
{
    if (s_ending) return;
    s_ending = true;
    if (!practice_finished(run())) practice_stop(run(), gui_now_ms());
    stop_accompaniment();
    const practice_t *r = run();
    ESP_LOGI(TAG, "run end: mode %d, %s, engine %lu ms, t0 %lld, lives %d, hit %lu, missed %lu, wrong %lu, len %lu",
             r->cfg.mode, r->stopped ? "stopped" : "finished", (unsigned long)r->now_ms, (long long)r->t0_ms,
             r->stats.lives, (unsigned long)r->stats.hit, (unsigned long)r->stats.missed, (unsigned long)r->stats.wrong,
             r->song ? (unsigned long)r->song->length : 0UL);

    const library_song_t *e = run()->song ? library_get(g_gui.song_idx) : NULL;
    int mode = run()->cfg.mode;
    g_gui.prev_best = e ? e->best[mode] : -1;
    history_from_run(&g_gui.last, 0, e ? e->name : "", run());
    library_history_add(&g_gui.last);
    gui_show(SCR_SUMMARY);
}

static void start_run(void)
{
    const app_settings_t *set = library_settings();
    practice_mode_t mode = g_gui.mode;
    practice_cfg_t cfg = practice_default_cfg(mode);
    const song_t *song = mode == PRACTICE_FREE ? NULL : &g_gui.song;
    cfg.tempo_scale = set->tempo_pct / 100.0f;
    if (mode == PRACTICE_FOLLOW || mode == PRACTICE_TRAIN) cfg.wait_for_notes = set->wait_for_notes;
    const library_song_t *e = library_get(g_gui.song_idx);
    cfg.hands = (e && e->two_hands) ? set->hands : PRACTICE_HANDS_BOTH;
    if (song) {
        // Count in one bar (at the chosen tempo), or a short pause
        uint32_t bar_ms = song_ticks_to_ms(song, song_ticks_per_bar(song), cfg.tempo_scale);
        cfg.lead_in_ms = set->count_in ? (bar_ms < 1500 ? 1500 : bar_ms > 4000 ? 4000 : bar_ms) : 800;
    }
    if (g_gui.run_valid) practice_free(run());
    if (!practice_start(run(), song, &cfg, gui_now_ms())) {
        // Out of memory: the run is empty and finished (safe), so it goes to the summary
        ESP_LOGE(TAG, "not enough memory to start the run");
    }
    ESP_LOGI(TAG, "run start: mode %d, lead-in %u ms, tempo x%.2f, wait %d, hands %d, ms/tick %.4f", mode,
             cfg.lead_in_ms, cfg.tempo_scale, cfg.wait_for_notes, cfg.hands, run()->ms_per_tick);
    g_gui.run_valid = true;
    s_seen_missed = 0;
    s_ending = false;
}

// --------------------------------------------------------------------------- input

static void bar_clicked(lv_event_t *e)
{
    end_run();
}

static void midi(uint8_t status, uint8_t d1, uint8_t d2, uint32_t t)
{
    if (s_ending || practice_finished(run())) return;
    uint8_t type = status & 0xF0;
    if (type == 0x90 && d2 > 0) {
        uint32_t hits = run()->stats.hit;
        practice_note_on(run(), d1, d2, t);
        if (s_view && run()->cfg.mode == PRACTICE_GAME) {
            uint32_t idx = run()->held_note[d1 & 0x7F];
            if (run()->stats.hit > hits && idx) game_view_feedback(s_view, true, run()->notes[idx - 1].timing_ms);
        }
    } else if (type == 0x80 || type == 0x90) {
        practice_note_off(run(), d1, t);
    }
}

static bool key(uint32_t k)
{
    int n = synth_patch_count();
    switch (k) {
    case LV_KEY_ESC:
    case LV_KEY_ENTER:
        end_run();
        break;
    case LV_KEY_NEXT:
    case LV_KEY_RIGHT:
        gui_set_instrument((g_state.instrument + 1) % n);
        break;
    case LV_KEY_PREV:
    case LV_KEY_LEFT:
        gui_set_instrument((g_state.instrument + n - 1) % n);
        break;
    default:
        break;
    }
    return true;
}

// --------------------------------------------------------------------------- layout

static void key_range(const song_t *s, uint8_t *low, int *whites)
{
    int lo = 127, hi = 0;
    for (uint32_t i = 0; s && i < s->n_notes; i++) {
        if (s->notes[i].pitch < lo) lo = s->notes[i].pitch;
        if (s->notes[i].pitch > hi) hi = s->notes[i].pitch;
    }
    if (lo > hi) {
        lo = 48;
        hi = 84;
    }
    lo -= lo % 12;                       // from a C
    if (hi - lo < 24) hi = lo + 24;      // at least two octaves
    if (hi > 127) hi = 127;
    int w = 0;
    for (int n = lo; n <= hi + (11 - hi % 12); n++) {
        int pc = n % 12;
        if (!(pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10)) w++;
    }
    *low = (uint8_t)lo;
    *whites = w > KEYSTRIP_MAX_WHITE ? KEYSTRIP_MAX_WHITE : w;
}

static void create(lv_obj_t *scr)
{
    start_run();
    practice_mode_t mode = run()->cfg.mode;
    const song_t *song = run()->song;
    s_view = NULL;
    s_auto = NULL;
    s_free_instr = NULL;

    char mode_name[16];
    snprintf(mode_name, sizeof(mode_name), "%s", practice_mode_name(mode));
    for (char *p = mode_name; *p; p++) {
        if (*p >= 'a' && *p <= 'z') *p -= 32;
    }
    status_bar_create(&s_bar, scr, mode_name, theme_mode_color(mode), song ? song->title : "");
    lv_obj_add_flag(s_bar.bar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_bar.bar, bar_clicked, LV_EVENT_CLICKED, NULL);

    uint8_t low;
    int whites;
    key_range(song, &low, &whites);

    if (mode == PRACTICE_FREE) {
        lv_obj_t *cap = theme_label(scr, FONT_S, COL_DIM, "INSTRUMENT");
        lv_obj_set_pos(cap, 12, 28);
        s_free_instr = theme_label(scr, FONT_H1, COL_AMBER, synth_patch_name(g_state.instrument));
        lv_obj_set_pos(s_free_instr, 12, 42);
        s_free_time = theme_label(scr, FONT_H2, COL_TEXT, "0:00");
        lv_obj_align(s_free_time, LV_ALIGN_TOP_RIGHT, -12, 30);
        lv_obj_t *tl = theme_label(scr, FONT_S, COL_DIM, "playing time");
        lv_obj_align(tl, LV_ALIGN_TOP_RIGHT, -12, 56);
        lv_obj_t *row = theme_box(scr);
        lv_obj_set_pos(row, 12, 80);
        lv_obj_set_size(row, 296, 48);
        lv_obj_set_layout(row, LV_LAYOUT_GRID);
        static const int32_t cols[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
        static const int32_t rows[] = {LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
        lv_obj_set_grid_dsc_array(row, cols, rows);
        lv_obj_set_style_pad_column(row, 6, 0);
        lv_obj_t *t1 = stat_tile(row, "0", "notes", &s_free_notes);
        lv_obj_t *t2 = stat_tile(row, "0", "notes / min", &s_free_rate);
        lv_obj_t *t3 = stat_tile(row, "-", "dynamics", &s_free_dyn);
        lv_obj_set_grid_cell(t1, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
        lv_obj_set_grid_cell(t2, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
        lv_obj_set_grid_cell(t3, LV_GRID_ALIGN_STRETCH, 2, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
        keystrip_create(&s_keys, scr, 6, 136, 308, 80, 48, 22);
    } else {
        int view_h = mode == PRACTICE_GAME ? 166 : 150;
        // Follow and Train can show the notes as a score or as a roll (Settings)
        int view = library_settings()->view;
        bool score = view == 1 || (view == 0 && mode == PRACTICE_FOLLOW);
        if (mode == PRACTICE_GAME) s_view = game_view_create(scr, 0, 20, 320, view_h, song, run());
        else if (score) s_view = staff_view_create(scr, 0, 20, 320, view_h, song, run());
        else s_view = roll_view_create(scr, 0, 20, 320, view_h, song, run());
        keystrip_create(&s_keys, scr, 6, 22 + view_h, 308, 220 - (22 + view_h), low, whites);
        if (song && song->n_notes) {
            s_auto = lv_malloc(song->n_notes);
            if (s_auto) memset(s_auto, 0, song->n_notes);
        }
        s_countdown = theme_label(scr, FONT_BIG, COL_BLUE_INK, "");
        lv_obj_align(s_countdown, LV_ALIGN_TOP_MID, 30, 70);
    }

    s_bottom = theme_label(scr, FONT_S, COL_DIM, "");
    lv_obj_set_pos(s_bottom, 0, 222);
    lv_obj_set_size(s_bottom, 320, 18);
    lv_obj_set_style_bg_color(s_bottom, COL_BAR, 0);
    lv_obj_set_style_bg_opa(s_bottom, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(s_bottom, 8, 0);
    lv_obj_set_style_pad_top(s_bottom, 3, 0);
}

// --------------------------------------------------------------------------- per frame

static void accompaniment(void)
{
    const practice_t *r = run();
    if (!s_auto || !r->song || !library_settings()->autoplay_other_hand) return;
    int32_t pos = practice_position(r);
    for (uint32_t i = 0; i < r->song->n_notes; i++) {
        const song_note_t *n = &r->song->notes[i];
        if ((int32_t)n->start > pos) break;
        if (r->notes[i].state != NOTE_SKIPPED || s_auto[i] == 2) continue;
        if (s_auto[i] == 0) {
            midi_post(0x90, n->pitch, AUTO_VEL);
            s_auto[i] = 1;
        }
        if (pos >= (int32_t)(n->start + n->dur)) {
            midi_post(0x80, n->pitch, 0);
            s_auto[i] = 2;
        }
    }
}

static void set_text(lv_obj_t *l, const char *t)
{
    if (l && strcmp(lv_label_get_text(l), t) != 0) lv_label_set_text(l, t);
}

static void frame(uint32_t now)
{
    practice_t *r = run();
    practice_tick(r, now);
    if (practice_finished(r) && !s_ending) {
        end_run();
        return;
    }
    status_bar_update(&s_bar);
    accompaniment();
    char buf[64];
    const practice_stats_t *st = &r->stats;

    // Hints on the key strip: what to play next
    uint32_t hints[4] = {0};
    if (r->song) {
        uint32_t idx[16];
        int n = view_next_notes(r, idx, 16);
        for (int k = 0; k < n; k++) {
            uint8_t p = r->song->notes[idx[k]].pitch;
            hints[p >> 5] |= 1u << (p & 31);
        }
    }
    uint32_t pressed[4];
    for (int k = 0; k < 4; k++) pressed[k] = g_state.notes_down[k];
    keystrip_update(&s_keys, pressed, hints);

    if (r->cfg.mode == PRACTICE_FREE) {
        uint32_t s = st->elapsed_ms / 1000;
        snprintf(buf, sizeof(buf), "%lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60));
        set_text(s_free_time, buf);
        set_text(s_free_instr, synth_patch_name(g_state.instrument));
        snprintf(buf, sizeof(buf), "%lu", (unsigned long)st->keys);
        set_text(s_free_notes, buf);
        practice_summary_t sum = practice_summarize(r);
        snprintf(buf, sizeof(buf), "%d", (int)(sum.notes_per_min + 0.5f));
        set_text(s_free_rate, buf);
        if (st->keys) {
            snprintf(buf, sizeof(buf), "%d-%d", st->vel_min, st->vel_max);
            set_text(s_free_dyn, buf);
        }
        snprintf(buf, sizeof(buf), "%s  voices %d  cpu %d%%   hold BOOT to finish",
                 g_state.sustain ? "PEDAL" : "", g_state.active_voices, g_state.cpu_pct);
        set_text(s_bottom, buf);
        status_bar_set_info(&s_bar, synth_patch_name(g_state.instrument));
        return;
    }

    view_update(s_view);
    int32_t pos = practice_position(r);
    uint32_t bar_len = song_ticks_per_bar(r->song);
    uint32_t bars = bar_len ? (r->song->length + bar_len - 1) / bar_len : 0;
    uint32_t cur = pos > 0 && bar_len ? (uint32_t)pos / bar_len + 1 : 1;
    if (cur > bars) cur = bars;

    // Count-in
    if (s_countdown) {
        if (pos < 0) {
            int beats = (int)((-pos + SONG_PPQ - 1) / SONG_PPQ);
            snprintf(buf, sizeof(buf), "%d", beats);
            set_text(s_countdown, buf);
        } else {
            set_text(s_countdown, "");
        }
    }

    if (r->cfg.mode == PRACTICE_GAME) {
        // Lives, score and combo multiplier in the top bar
        snprintf(buf, sizeof(buf), "lives %d   %lu   x%lu", st->lives, (unsigned long)st->score,
                 (unsigned long)(1 + st->combo / 10 > 4 ? 4 : 1 + st->combo / 10));
        status_bar_set_info(&s_bar, buf);
        if (st->missed > s_seen_missed) game_view_feedback(s_view, false, 0);
        s_seen_missed = st->missed;
        snprintf(buf, sizeof(buf), "hits %lu   missed %lu   streak %lu", (unsigned long)st->hit,
                 (unsigned long)st->missed, (unsigned long)st->streak);
    } else {
        snprintf(buf, sizeof(buf), "bar %lu/%lu  " LV_SYMBOL_BELL "%d", (unsigned long)cur, (unsigned long)bars,
                 (int)(song_bpm(r->song) * r->cfg.tempo_scale + 0.5f));
        status_bar_set_info(&s_bar, buf);
        if (r->waiting) {
            uint32_t idx[8];
            int n = view_next_notes(r, idx, 8);
            char names[40] = "";
            for (int k = 0; k < n && strlen(names) < 30; k++) {
                char nm[8];
                notation_name(r->song->notes[idx[k]].pitch, r->song->key_fifths, nm, sizeof(nm));
                strcat(names, nm);
                strcat(names, " ");
            }
            snprintf(buf, sizeof(buf), "waiting for %s", names);
        } else if (r->cfg.mode == PRACTICE_TRAIN) {
            snprintf(buf, sizeof(buf), "length: %lu short  %lu right  %lu long   streak %lu",
                     (unsigned long)st->dur_short, (unsigned long)st->dur_good, (unsigned long)st->dur_long,
                     (unsigned long)st->streak);
        } else {
            snprintf(buf, sizeof(buf), "hits %lu/%lu   streak %lu   wrong %lu", (unsigned long)st->hit,
                     (unsigned long)st->expected, (unsigned long)st->streak, (unsigned long)st->wrong);
        }
    }
    set_text(s_bottom, buf);
}

static void leave(void)
{
    stop_accompaniment();
    lv_free(s_auto);
    s_auto = NULL;
    s_view = NULL;
    s_countdown = NULL;
}

const gui_screen_t scr_play = {.create = create, .frame = frame, .midi = midi, .key = key, .leave = leave};
