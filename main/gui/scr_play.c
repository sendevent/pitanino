// Play screen for every mode. Free play shows the instrument, live numbers and the
// last notes; Follow a scrolling score; Train the roll with filling bars; Game the
// runner. Song modes start with a count-in. All modes run the practice engine, so
// every run ends in a summary and the history.
//
// Keys, as on every screen: the arrows move the focus (the bar's pause, hints and sound,
// the restart ↻ at the bottom, Free play's sound picker), the center button presses (the
// pause is focused at the start), Stop pauses. Play: pause / go on, twice quickly the song
// from the start. The pause panel: Go on / Restart / Finish / Songs / Settings.

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "app_state.h"
#include "library.h"
#include "midi.h"
#include "synth.h"
#include "notation.h"
#include "gui_internal.h"
#include "theme.h"
#include "uiutil.h"
#include "runctl.h"
#include "views.h"
#include "widgets.h"

#define AUTO_VEL     64
#define LAST_NOTES   9
#define VIEW_Y       STATUS_H
#define VIEW_H       (STRIP_Y - STATUS_H)

static const char *TAG = "PLAY";

static status_bar_t s_bar;
static bottom_bar_t s_bottom;
static keystrip_t s_keys;
static lv_obj_t *s_view;
static uint8_t *s_auto;              // accompaniment: 0 not started, 1 sounding, 2 done
static uint32_t s_seen_missed;
static bool s_ending;
static bool s_down[128];             // the player's keys (not the accompaniment)
static uint32_t s_down_ms[128];      // when they went down (for the lost note-off check)
static bool s_hints;                 // mark the keys to press next on the strip (per mode)
static lv_obj_t *s_hint_toast;       // "key hints on/off" after a tap on the strip, the sound's name
static int s_shown_instr;             // the sound named last (a change shows the new name)
static uint32_t s_hint_toast_ms;
static lv_obj_t *s_oct_toast;        // "1 octave too high: press OCTAVE -"
static uint32_t s_oct_toast_ms;
static uint32_t s_seen_lives, s_seen_speedups;

// Free play
static lv_obj_t *s_instr_name, *s_instr_count, *s_time, *s_notes, *s_rate, *s_vel_lo, *s_vel_hi, *s_vel_bar;
static lv_obj_t *s_chip[LAST_NOTES], *s_chip_label[LAST_NOTES];
static uint8_t s_last[LAST_NOTES];
static int s_n_last;
static bool s_last_dirty;

// Count-in
static lv_obj_t *s_countin;
static lv_obj_t *s_disc[6], *s_disc_num[6];
static int s_beats;
static int32_t s_lead_ticks;
static int s_shown_beat;
static int s_countin_bars;

static practice_t *run(void) { return &g_gui.run; }

// Accompaniment pitches sounding now (their key bit in the synth is not the player's)
static uint8_t s_auto_pitch[128];

// The other hand's note ends; not while the player holds that same key (the shared
// key bit would read as the player letting go)
static void auto_off(uint8_t pitch)
{
    s_auto_pitch[pitch] = 0;
    if (!s_down[pitch]) midi_post(0x80, pitch, 0);
}

static lv_obj_t *s_pause_panel, *s_pause_why, *s_hint_icon, *s_pause_icon;
// The start: the leftmost white key tells the keyboard's OCTAVE shift (it doesn't report
// it), which is then undone for the run (g_state.key_offset: sound and judging alike)
static run_gate_t s_gate;            // waiting for the leftmost key (the run is held paused)
static bool s_restart;               // Restart from the pause: the shift is known already
static uint32_t s_play_ms;           // the last Play press (double press: restart)
static int s_restart_offset;
static bool s_kbd_was_on;            // the keyboard was there last frame (unplugging pauses)
static bool s_why_away;              // the pause says the keyboard was taken away
static int64_t s_metro_anchor_us;    // the metronome: a beat's time (esp_timer), its period
static uint32_t s_metro_period_us;
static bool s_metro_started;         // ticking: from the first key (or the song moving without one)
static bool s_metro_synced;          // lined up with the song's beats (once, when it starts moving)
static void pause_run(const char *why);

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
    // The game ends on the last life: that miss still gets its sound (the summary
    // comes right away, so there is no frame for it)
    if (r->cfg.mode == PRACTICE_GAME && r->stats.lives == 0 && !r->cfg.endless && !r->stopped && (library_game() & LIBRARY_GAME_SOUNDS)) {
        synth_sfx(SFX_MISS);
    }
    ESP_LOGI(TAG, "run end: mode %d, %s, engine %lu ms, t0 %lld, lives %d, hit %lu, missed %lu, wrong %lu, len %lu",
             r->cfg.mode, r->stopped ? "stopped" : "finished", (unsigned long)r->now_ms, (long long)r->t0_ms,
             r->stats.lives, (unsigned long)r->stats.hit, (unsigned long)r->stats.missed, (unsigned long)r->stats.wrong,
             r->song ? (unsigned long)r->song->length : 0UL);

    // Nothing played (stopped in the count-in, or straight away): not a practice run,
    // nothing to show or keep
    if (r->stats.keys == 0 && r->stopped) {
        gui_show(g_gui.course_handoff ? SCR_COURSE : r->cfg.mode == PRACTICE_FREE ? SCR_HOME : SCR_SONGS);
        return;
    }
    const library_song_t *e = run()->song ? library_get(g_gui.song_idx) : NULL;
    int mode = run()->cfg.mode;
    int level = mode == PRACTICE_GAME ? LIBRARY_GAME_LEVEL(library_game()) : -1;
    g_gui.prev_best = library_best(e, mode, level);
    g_gui.prev_record = e && level >= 0 ? e->game_record[level] : 0;
    strlcpy(g_gui.prev_holder, e && level >= 0 ? e->game_holder[level] : "", sizeof(g_gui.prev_holder));
    history_from_run(&g_gui.last, 0, e ? e->name : "", run());
    g_gui.last.level = (int8_t)level;
    history_set_player(&g_gui.last, library_settings()->name);
    // A new Game record (for its level) is signed with a name first, then saved
    g_gui.new_record = e && level >= 0 && g_gui.last.score > g_gui.prev_record;
    if (g_gui.new_record) {
        g_gui.last_saved = false;
        g_gui.name_for_record = true;
        gui_show(SCR_NAME);
        return;
    }
    library_history_add(&g_gui.last);
    g_gui.last_saved = true;
    gui_show(SCR_SUMMARY);
}

// Train's patience setting in song ticks: beats of the time signature (an eighth in 3/8)
static uint32_t patience_ticks(const song_t *song, uint8_t setting)
{
    uint32_t beat = song_ticks_per_bar(song) / (song->ts_num ? song->ts_num : 4);
    if (!beat) beat = SONG_PPQ;
    switch (setting) {
    case LIBRARY_PATIENCE_NONE: return 0;
    case LIBRARY_PATIENCE_HALF_BEAT: return beat / 2;
    case LIBRARY_PATIENCE_2_BEATS: return beat * 2;
    case LIBRARY_PATIENCE_ALWAYS: return PRACTICE_PATIENCE_ALWAYS;
    default: return beat;
    }
}

static void start_run(void)
{
    const app_settings_t *set = library_settings();
    practice_mode_t mode = g_gui.mode;
    practice_cfg_t cfg = practice_default_cfg(mode);
    const song_t *song = mode == PRACTICE_FREE ? NULL : &g_gui.song;
    cfg.tempo_scale = set->tempo_pct / 100.0f;
    if (mode == PRACTICE_TRAIN && song) cfg.patience_ticks = patience_ticks(song, set->train_patience);
    const library_song_t *e = library_get(g_gui.song_idx);
    cfg.hands = (e && e->two_hands) ? set->hands : PRACTICE_HANDS_BOTH;
    if (mode == PRACTICE_GAME) {
        // Level: the timing window, the lives and the speed
        uint8_t g = library_game();
        practice_game_level(&cfg, LIBRARY_GAME_LEVEL(g));
        cfg.speed_up = g & LIBRARY_GAME_SPEEDUP;
    }
    if (song) {
        // Count in whole bars at the chosen tempo (two when one is very short), or a short pause
        uint32_t bar_ms = song_ticks_to_ms(song, song_ticks_per_bar(song), cfg.tempo_scale);
        s_countin_bars = bar_ms < 1500 ? 2 : 1;
        uint32_t lead = bar_ms * s_countin_bars;
        cfg.lead_in_ms = set->count_in ? (uint16_t)(lead > 60000 ? 60000 : lead) : 800;
    }
    if (g_gui.run_valid) practice_free(run());
    if (!practice_start(run(), song, &cfg, gui_now_ms())) {
        // Out of memory: the run is empty and finished (safe), so it goes to the summary
        ESP_LOGE(TAG, "not enough memory to start the run");
    }
    ESP_LOGI(TAG, "run start: mode %d, lead-in %u ms, tempo x%.2f, wait %d, patience %ld ticks, hands %d, ms/tick %.4f",
             mode, cfg.lead_in_ms, cfg.tempo_scale, cfg.wait_for_notes,
             cfg.patience_ticks == PRACTICE_PATIENCE_ALWAYS ? -1L : (long)cfg.patience_ticks, cfg.hands,
             run()->ms_per_tick);
    g_gui.run_valid = true;
    s_seen_missed = 0;
    s_ending = false;
}

// --------------------------------------------------------------------------- input

static void bar_clicked(lv_event_t *e)
{
    pause_run(NULL);
}

// --------------------------------------------------------------------------- pause

// Sounding accompaniment notes stop for the pause (they don't come back: the next ones
// play on as the song continues)
static void silence_accompaniment(void)
{
    if (!s_auto || !run()->song) return;
    for (uint32_t i = 0; i < run()->song->n_notes; i++) {
        if (s_auto[i] == 1) {
            auto_off(run()->song->notes[i].pitch);
            s_auto[i] = 2;
        }
    }
}

static void resume_run(void)
{
    if (!s_pause_panel) return;
    lv_obj_delete(s_pause_panel);
    s_pause_panel = s_pause_why = NULL;
    s_why_away = false;
    gui_modal_end();
    if (!s_gate.waiting) practice_resume(run(), gui_now_ms());   // (before the first key it stays held)
}

static void go_on_clicked(lv_event_t *e)
{
    resume_run();
}

static void finish_clicked(lv_event_t *e)
{
    end_run();
}

// The same song and mode from the start (this run isn't kept); the keyboard's shift is
// known already
static void restart_run(void)
{
    s_restart_offset = g_state.key_offset;
    s_restart = !s_gate.waiting;                // (still waiting for the first key: wait again)
    gui_show(SCR_PLAY);
}

static void restart_clicked(lv_event_t *e)
{
    restart_run();
}

// The song list for this mode (this run isn't kept); a pick starts it here
static void songs_clicked(lv_event_t *e)
{
    g_gui.after_songs = SCR_PLAY;
    gui_show(SCR_SONGS);
}

// Settings (this run isn't kept); their Back starts this song and mode again with them
static void settings_clicked(lv_event_t *e)
{
    g_gui.settings_return = SCR_PLAY;
    gui_show(SCR_SETTINGS);
}

// A panel over the play area: Go on (focused) or Finish. Stop, the status bar, the
// pause icon and the center button come here; so do unplugging the keyboard and a
// shifted keyboard (why: what to do about it, or NULL).
static void pause_run(const char *why)
{
    if (s_pause_panel || s_ending) return;
    practice_pause(run(), gui_now_ms());
    silence_accompaniment();
    // What to do about it, or (song modes) how to restart from the keyboard; another
    // song is offered except in Free play and when the course chose it
    bool song = run()->song != NULL;
    bool songs = song && g_gui.course_handoff == CO_HANDOFF_NONE;
    static const run_button_t go = {LV_SYMBOL_PLAY, S_GO_ON, go_on_clicked, NULL};
    run_button_t more[4];
    int n = 0;
    more[n++] = (run_button_t){LV_SYMBOL_REFRESH, S_RESTART, restart_clicked, NULL};
    more[n++] = (run_button_t){LV_SYMBOL_STOP, S_FINISH, finish_clicked, NULL};
    if (songs) more[n++] = (run_button_t){LV_SYMBOL_LIST, S_SONGS, songs_clicked, NULL};
    more[n++] = (run_button_t){LV_SYMBOL_SETTINGS, S_SETTINGS, settings_clicked, NULL};
    lv_obj_t *p = run_pause_panel(lv_screen_active(), COL_TEAL, why, tr(S_PLAY_TWICE_RESTART), &go,
                                  more, n, &s_pause_why);
    s_pause_panel = p;
}

static void pause_icon_clicked(lv_event_t *e)
{
    pause_run(NULL);
}

// A short note in the chip above the key strip (hints on/off, the sound's name)
static void hint_toast(const char *t)
{
    if (!s_hint_toast) return;
    theme_set_text(lv_obj_get_child(s_hint_toast, 0), t);
    lv_obj_set_width(s_hint_toast, view_text_width(t, FONT_12) + 24);
    lv_obj_align(s_hint_toast, LV_ALIGN_TOP_MID, 0, STRIP_Y - 26);
    lv_obj_remove_flag(s_hint_toast, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_hint_toast);
    s_hint_toast_ms = gui_now_ms();
}

static void set_hints(bool on)
{
    s_hints = on;
    view_set_hints(s_view, s_hints);
    if (s_hint_icon) {
        // The bar's eye: open while the keys to play are shown, crossed (and yellow) when not
        theme_set_text(s_hint_icon, on ? LV_SYMBOL_EYE_OPEN : LV_SYMBOL_EYE_CLOSE);
        theme_set_text_color(s_hint_icon, on ? COL_TEXT : COL_SUN);
    }
    char t[48];
    snprintf(t, sizeof(t), "%s  %s", on ? LV_SYMBOL_EYE_OPEN : LV_SYMBOL_EYE_CLOSE, tr(on ? S_HINTS_ON : S_HINTS_OFF));
    hint_toast(t);
}

static void hint_icon_clicked(lv_event_t *e)
{
    set_hints(!s_hints);
}

// The status bar's note icon: the next sound, the run goes on
static void instr_icon_clicked(lv_event_t *e)
{
    run_sound_step(1);
}

// The status bar's drum: the metronome off / soft / loud (the player's setting, as in
// Settings; kept in RAM now, written when the run ends). Dim while off.
static lv_obj_t *s_metro_icon;

static void metro_icon_show(void)
{
    if (s_metro_icon) theme_set_text_color(s_metro_icon, library_metronome() ? COL_TEXT : COL_DIM);
}

static void metro_icon_clicked(lv_event_t *e)
{
    uint8_t level = (library_metronome() + 1) % (LIBRARY_METRO_LOUD + 1);
    library_set_metronome(level, library_metronome_bpm());
    metro_icon_show();
    static const i18n_str_t names[] = {S_SEG_OFF, S_SEG_SOFT, S_SEG_LOUD};
    // Its tempo: the song's (as played now), or the one set for playing without a song
    const song_t *song = run()->song;
    int bpm = song ? (int)(song_beat_bpm(song) * run()->cfg.tempo_scale + 0.5f) : library_metronome_bpm();
    char t[80], b[16];
    snprintf(b, sizeof(b), tr(S_METRO_BPM), bpm);
    if (level) snprintf(t, sizeof(t), PYT_SYMBOL_DRUM "  %s: %s, %s", tr(S_METRONOME), tr(names[level]), b);
    else snprintf(t, sizeof(t), PYT_SYMBOL_DRUM "  %s: %s", tr(S_METRONOME), tr(names[level]));
    hint_toast(t);
}

static void metro_icon_create(void)
{
    s_metro_icon = status_bar_add_icon(&s_bar, PYT_SYMBOL_DRUM, COL_TEXT, metro_icon_clicked);
    status_bar_focusable(s_metro_icon);
    metro_icon_show();
}

// The chip above the key strip for short notes (hints, the sound, the metronome)
static void hint_toast_create(lv_obj_t *scr)
{
    s_hint_toast = theme_rect(scr, 100, STRIP_Y - 26, 120, 22, COL_SURFACE2, 11);
    lv_obj_center(theme_label(s_hint_toast, FONT_12, COL_TEXT, ""));
    lv_obj_add_flag(s_hint_toast, LV_OBJ_FLAG_HIDDEN);
}

static void prev_clicked(lv_event_t *e)
{
    run_sound_step(-1);
}

static void next_clicked(lv_event_t *e)
{
    run_sound_step(1);
}

// A message in the chip above the key strip for a few seconds (octave advice, game)
static void toast(const char *text, lv_color_t bg)
{
    if (!s_oct_toast) return;
    theme_set_color(s_oct_toast, bg);
    theme_set_text(lv_obj_get_child(s_oct_toast, 0), text);
    lv_obj_remove_flag(s_oct_toast, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_oct_toast);
    s_oct_toast_ms = gui_now_ms();
}

// The next note with the name of pitch in another octave: the offset in octaves
// (pressed minus wanted), 0 none
static int octave_off(const practice_t *r, uint8_t pitch)
{
    uint32_t idx[16];
    int n = view_next_notes(r, idx, 16);
    for (int k = 0; k < n; k++) {
        int want = r->song->notes[idx[k]].pitch;
        if (want % 12 == pitch % 12 && want != pitch) return (pitch - want) / 12;
    }
    return 0;
}

// The right note in the wrong octave: the key strip is the keyboard, say where the
// note is ("hand to the right"). Never "press OCTAVE": shifting the keyboard in the
// middle of a song moves every key under the hands (a song that needs keys beyond the
// keyboard just says so). pitch was just pressed.
static void octave_advice(uint8_t pitch)
{
    const practice_t *r = run();
    if (!s_oct_toast || !r->song || r->held_note[pitch]) return;
    int oct = octave_off(r, pitch);
    if (!oct) return;
    char name[24], buf[128];
    long n = oct < 0 ? -oct : oct;
    int want = pitch - oct * 12;
    theme_note_name((uint8_t)want, r->song->key_fifths, true, false, name, sizeof(name));
    if (want < s_keys.low || want >= s_keys.low + KEYSTRIP_KEYS) {
        snprintf(buf, sizeof(buf), tr(S_OCT_BEYOND), name);
        toast(buf, COL_CORAL);
        return;
    }
    snprintf(buf, sizeof(buf), trn(oct > 0 ? S_OCT_LOWER : S_OCT_HIGHER, n), name, n);
    toast(buf, COL_SUN);
}

static void metro_start(void);

static void gate_open(void)
{
    metro_start();                              // (the keyboard's Play opens it too)
    run_gate_open(&s_gate);
    if (!s_pause_panel) practice_resume(run(), gui_now_ms());
}

static void midi(uint8_t status, uint8_t d1, uint8_t d2, uint32_t t)
{
    if (s_ending || practice_finished(run())) return;
    if (s_pause_panel) {
        // Paused: new keys count for nothing (and aren't shown as wrong ones later);
        // keys let go end their notes at the pause
        if ((status & 0xF0) == 0x80 || ((status & 0xF0) == 0x90 && d2 == 0)) {
            s_down[d1 & 0x7F] = false;
            practice_note_off(run(), d1 & 0x7F, t);   // a held note ends at the pause
        }
        return;
    }
    uint8_t type = status & 0xF0;
    d1 &= 0x7F;
    if (type == 0x90 && d2 > 0) {
        s_down[d1] = true;
        s_down_ms[d1] = t;
        metro_start();                          // the first key (the start gate's too)
        uint32_t hits = run()->stats.hit;
        if (s_gate.waiting) {
            // The leftmost white key starts the run and tells the keyboard's shift
            s_down[d1] = false;
            if (run_gate_note(&s_gate, d1) == RUN_GATE_OPENED) gate_open();
            return;
        }
        if (run()->cfg.mode == PRACTICE_FREE) {
            keystrip_saw_key(&s_keys, d1);      // the strip follows the keyboard's shift
        } else {
            // Shifted meanwhile (a key beyond the keyboard as it was): the next keys follow
            g_state.key_offset = uu_offset_follow(g_state.key_offset, d1);
        }
        practice_note_on(run(), d1, d2, t);
        if (run()->cfg.mode != PRACTICE_FREE) octave_advice(d1);
        if (s_view && run()->cfg.mode == PRACTICE_GAME) {
            uint32_t idx = run()->held_note[d1];
            if (run()->stats.hit > hits && idx) {
                game_view_feedback(s_view, true, run()->notes[idx - 1].timing_ms, d1);
                if (library_game() & LIBRARY_GAME_SOUNDS) synth_sfx(SFX_CATCH);
            }
        }
        if (run()->cfg.mode == PRACTICE_FREE) {
            if (s_n_last == LAST_NOTES) memmove(s_last, s_last + 1, LAST_NOTES - 1);
            else s_n_last++;
            s_last[s_n_last - 1] = d1;
            s_last_dirty = true;
        }
    } else if (type == 0x80 || type == 0x90) {
        s_down[d1] = false;
        practice_note_off(run(), d1, t);
    }
}

// The keys, as on every screen: the arrows move the focus (over the bar's pause, hints
// and sound, the restart at the bottom; the pause panel's buttons), the center button
// presses (the pause is focused at the start), Stop pauses (in the pause: finishes).
// The keyboard's Play: pause / go on, twice quickly the song from the start; before the
// first key it starts without it.
static bool key(uint32_t k)
{
    if (k == GUI_KEY_PLAY && !s_ending) {
        // Twice quickly: the song from the start (the first press paused it a moment)
        if (run_play_twice(&s_play_ms)) {
            restart_run();
            return true;
        }
    }
    if (s_gate.waiting && !s_pause_panel && k == GUI_KEY_PLAY) {
        gate_open();                            // (no key to show: the shift stays as it was)
        return true;
    }
    if (k == GUI_KEY_PLAY) {                    // the keyboard's Play: pause / go on
        if (s_pause_panel) resume_run();
        else pause_run(NULL);
        return true;
    }
    if (k == LV_KEY_ESC) {
        if (s_pause_panel) end_run();           // Stop again: finish
        else pause_run(NULL);
        return true;
    }
    return false;                               // arrows and the center: the focus (gui.c)
}

// --------------------------------------------------------------------------- layout

// Holding the key strip turns the hints for this mode on or off; kept for the mode
// when the run ends (no flash write while playing: it would stall the audio)
static void strip_long_pressed(lv_event_t *e)
{
    set_hints(!s_hints);
}

static void song_range(const song_t *s, int *lo, int *hi)
{
    *lo = 127;
    *hi = 0;
    for (uint32_t i = 0; s && i < s->n_notes; i++) {
        if (s->notes[i].pitch < *lo) *lo = s->notes[i].pitch;
        if (s->notes[i].pitch > *hi) *hi = s->notes[i].pitch;
    }
}

static void create_free(lv_obj_t *scr)
{
    // Instrument picker: a press (the center button when focused) is the next sound
    lv_obj_t *pick = theme_button(scr, COL_SURFACE);
    lv_obj_set_pos(pick, 6, 24);
    lv_obj_set_size(pick, 182, 46);
    lv_obj_add_event_cb(pick, next_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *l = theme_label(pick, FONT_16, COL_DIM, LV_SYMBOL_LEFT);
    lv_obj_align(l, LV_ALIGN_LEFT_MID, 10, 0);
    lv_obj_add_flag(l, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(l, 10);
    lv_obj_add_event_cb(l, prev_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *r = theme_label(pick, FONT_16, COL_DIM, LV_SYMBOL_RIGHT);
    lv_obj_align(r, LV_ALIGN_RIGHT_MID, -10, 0);
    s_instr_count = theme_label(pick, FONT_10, COL_DIM, "");
    lv_obj_align(s_instr_count, LV_ALIGN_TOP_MID, 0, 4);
    s_instr_name = theme_label(pick, FONT_20, COL_TEXT, "");
    lv_obj_set_width(s_instr_name, 130);
    lv_obj_set_style_text_align(s_instr_name, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_instr_name, LV_LABEL_LONG_DOT);
    lv_obj_align(s_instr_name, LV_ALIGN_BOTTOM_MID, 0, -3);

    s_time = theme_label(scr, FONT_24, COL_TEXT, "0:00");
    lv_obj_align(s_time, LV_ALIGN_TOP_RIGHT, -6, 24);
    lv_obj_t *tl = theme_label(scr, FONT_10, COL_DIM, tr(S_PLAYING_TIME));
    lv_obj_align(tl, LV_ALIGN_TOP_RIGHT, -6, 54);

    // Tiles: notes, notes per minute, soft-loud range
    stat_tile(scr, 6, 76, 99, 48, "0", tr(S_NOTES), &s_notes);
    stat_tile(scr, 111, 76, 99, 48, "0", tr(S_NOTES_PER_MIN), &s_rate);
    lv_obj_t *t3 = theme_rect(scr, 216, 76, 98, 48, COL_SURFACE, 8);
    s_vel_lo = theme_label(t3, FONT_10, COL_DIM, "");
    lv_obj_set_pos(s_vel_lo, 8, 5);
    s_vel_hi = theme_label(t3, FONT_10, COL_DIM, "");
    lv_obj_align(s_vel_hi, LV_ALIGN_TOP_RIGHT, -8, 5);
    theme_rect(t3, 8, 20, 82, 5, COL_LINE, 3);
    s_vel_bar = theme_rect(t3, 8, 20, 0, 5, COL_TEAL, 3);
    lv_obj_add_flag(s_vel_bar, LV_OBJ_FLAG_HIDDEN);
    lv_obj_t *cap = theme_label(t3, FONT_12, COL_DIM, tr(S_SOFT_LOUD));
    lv_obj_align(cap, LV_ALIGN_BOTTOM_LEFT, 8, -4);

    // Last notes, newest on the right
    lv_obj_set_pos(theme_label(scr, FONT_10, COL_DIM, tr(S_LAST_NOTES)), 8, 128);
    for (int i = 0; i < LAST_NOTES; i++) {
        lv_obj_t *c = theme_rect(scr, 9 + i * 34, 143, 30, 26, COL_SURFACE, 7);
        lv_obj_set_style_outline_color(c, COL_TEXT, 0);
        lv_obj_set_style_outline_pad(c, 1, 0);
        lv_obj_set_style_outline_width(c, i == LAST_NOTES - 1 ? 2 : 0, 0);
        s_chip[i] = c;
        s_chip_label[i] = theme_label(c, FONT_12, COL_BG, "");
        lv_obj_center(s_chip_label[i]);
    }
    s_n_last = 0;
    s_last_dirty = true;

    keystrip_create(&s_keys, scr);
    bottom_bar_create(&s_bottom, scr);
    for (int i = 0; i < 3; i++) lv_obj_set_style_text_font(s_bottom.l[i], FONT_10, 0);
    for (int i = 0; i < 3; i++) lv_obj_set_style_text_color(s_bottom.l[i], COL_DIM, 0);
    lv_obj_set_style_text_font(s_bottom.right, FONT_12, 0);
    lv_obj_set_style_text_color(s_bottom.right, COL_TEXT, 0);
    lv_label_set_text(s_bottom.right, tr(S_STOP_PAUSE));
    run_restart_chip(&s_bottom, restart_clicked, NULL);   // from the start: cleared counters
}

static void create_countin(lv_obj_t *scr, const song_t *song)
{
    s_countin = theme_rect(scr, 0, VIEW_Y, 320, VIEW_H, COL_BG, 0);
    lv_obj_t *row = theme_box(s_countin);
    lv_obj_set_size(row, LV_SIZE_CONTENT, 30);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 10, 0);
    mascot_create(row, 0, 0, 26);
    theme_label(row, FONT_20, COL_TEXT, tr(S_GET_READY));
    lv_obj_align(row, LV_ALIGN_TOP_MID, 0, 6);

    s_beats = song->ts_num < 2 ? 2 : song->ts_num > 6 ? 6 : song->ts_num;
    int size = s_beats > 4 ? 40 : 48, gap = s_beats > 4 ? 10 : 14;
    int x0 = (320 - (s_beats * size + (s_beats - 1) * gap)) / 2;
    for (int i = 0; i < s_beats; i++) {
        lv_obj_t *d = theme_rect(s_countin, x0 + i * (size + gap), 46 + (48 - size) / 2, size, size, COL_BG,
                                 LV_RADIUS_CIRCLE);
        lv_obj_set_style_outline_color(d, COL_SUN, 0);
        lv_obj_set_style_outline_pad(d, 3, 0);
        lv_obj_set_style_outline_width(d, 0, 0);
        lv_obj_set_style_border_color(d, COL_LINE, 0);
        char num[4];
        snprintf(num, sizeof(num), "%d", i + 1);
        s_disc_num[i] = theme_label(d, FONT_28, COL_MUTE, num);
        lv_obj_center(s_disc_num[i]);
        s_disc[i] = d;
    }
    s_shown_beat = -2;

    // First note and hand
    char nm[24] = "";
    for (uint32_t i = 0; i < song->n_notes; i++) {
        if (run()->notes[i].state == NOTE_SKIPPED) continue;
        theme_note_name(song->notes[i].pitch, song->key_fifths, false, false, nm, sizeof(nm));
        break;
    }
    lv_obj_t *fr = theme_box(s_countin);
    lv_obj_set_size(fr, LV_SIZE_CONTENT, 24);
    lv_obj_set_flex_flow(fr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(fr, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(fr, 8, 0);
    theme_label(fr, FONT_14, COL_DIM, tr(S_FIRST_NOTE));
    if (nm[0]) chip_create(fr, nm, FONT_14, COL_SKY, COL_TEXT, 22);
    const library_song_t *e = library_get(g_gui.song_idx);
    uint8_t hands = run()->cfg.hands;
    theme_label(fr, FONT_14, COL_TEXT, !(e && e->two_hands) ? "" : tr(hands == PRACTICE_HAND_RIGHT ? S_RIGHT_HAND :
                                       hands == PRACTICE_HAND_LEFT ? S_LEFT_HAND : S_BOTH_HANDS));
    lv_obj_align(fr, LV_ALIGN_TOP_MID, 0, 108);

    char info[96];
    snprintf(info, sizeof(info), tr(S_COUNTIN_INFO), song->ts_num, song->ts_den,
             (int)(song_beat_bpm(song) * run()->cfg.tempo_scale + 0.5f));   // (Game levels slow it)
    lv_obj_t *il = theme_label(s_countin, FONT_10, COL_DIM, info);
    lv_obj_align(il, LV_ALIGN_TOP_MID, 0, 138);
    s_lead_ticks = -practice_position(run());
    if (s_lead_ticks <= 0) s_lead_ticks = 1;
}

static void create(lv_obj_t *scr)
{
    start_run();
    practice_mode_t mode = run()->cfg.mode;
    const song_t *song = run()->song;
    s_view = NULL;
    s_auto = NULL;
    s_countin = NULL;
    s_instr_name = NULL;
    s_hint_toast = NULL;
    s_metro_icon = NULL;
    s_oct_toast = NULL;
    s_pause_panel = s_pause_why = s_hint_icon = NULL;
    s_kbd_was_on = g_state.usb_state == USB_STATE_CONNECTED;
    s_why_away = false;
    s_metro_anchor_us = 0;                      // (the metronome starts with the first key)
    s_metro_period_us = 0;
    s_metro_started = false;
    s_metro_synced = false;
    memset(s_auto_pitch, 0, sizeof(s_auto_pitch));
    s_hints = false;
    memset(s_down, 0, sizeof(s_down));

    status_bar_create(&s_bar, scr, theme_mode_caps(mode), theme_mode_color(mode), song ? song->title : "");
    lv_obj_remove_flag(s_bar.wifi, LV_OBJ_FLAG_CLICKABLE);    // a tap on the bar ends the run instead
    lv_obj_add_flag(s_bar.bar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_bar.bar, bar_clicked, LV_EVENT_CLICKED, NULL);
    // The pause: focused at the start, so the center button pauses (as Stop does)
    s_pause_icon = status_bar_add_icon(&s_bar, LV_SYMBOL_PAUSE, COL_TEXT, pause_icon_clicked);
    status_bar_focusable(s_pause_icon);

    run_gate_forget(&s_gate);
    bool restarted = s_restart;                 // (Restart from the pause)
    s_restart = false;
    if (mode == PRACTICE_FREE) {
        g_state.key_offset = 0;                 // free play: the keyboard as it is
        create_free(scr);
        metro_icon_create();
        hint_toast_create(scr);
        lv_group_focus_obj(s_pause_icon);
        return;
    }

    const app_settings_t *set = library_settings();
    int view = set->view;
    bool score = view == 1 || (view == 0 && mode == PRACTICE_FOLLOW);
    if (mode == PRACTICE_GAME) s_view = game_view_create(scr, 0, VIEW_Y, 320, VIEW_H, song, run());
    else if (score) s_view = staff_view_create(scr, 0, VIEW_Y, 320, VIEW_H, song, run());
    else s_view = roll_view_create(scr, 0, VIEW_Y, 320, VIEW_H, song, run());
    // The other hand plays along: say so
    bool skipped = false;
    for (uint32_t i = 0; song && i < song->n_notes && !skipped; i++) skipped = run()->notes[i].state == NOTE_SKIPPED;
    if (skipped && set->autoplay_other_hand && mode != PRACTICE_GAME) {
        view_set_legend(s_view, tr(run()->cfg.hands == PRACTICE_HAND_RIGHT ? S_LEFT_AUTO : S_RIGHT_AUTO));
    }

    int lo, hi;
    song_range(song, &lo, &hi);
    keystrip_create(&s_keys, scr);
    s_keys.key_fifths = song ? song->key_fifths : 0;
    // The key hints on/off: an eye, open or crossed
    s_hint_icon = status_bar_add_icon(&s_bar, LV_SYMBOL_EYE_CLOSE, COL_SUN, hint_icon_clicked);
    status_bar_focusable(s_hint_icon);
    // The sound, changed without stopping: here or the keyboard's own program buttons;
    // the new name shows above the key strip
    status_bar_focusable(status_bar_add_icon(&s_bar, LV_SYMBOL_AUDIO, COL_TEXT, instr_icon_clicked));
    s_shown_instr = g_state.instrument;
    s_hints = library_hint_modes() & (1 << mode);
    view_set_hints(s_view, s_hints);
    theme_set_text(s_hint_icon, s_hints ? LV_SYMBOL_EYE_OPEN : LV_SYMBOL_EYE_CLOSE);
    theme_set_text_color(s_hint_icon, s_hints ? COL_TEXT : COL_SUN);
    lv_obj_add_flag(s_keys.box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_keys.box, strip_long_pressed, LV_EVENT_LONG_PRESSED, NULL);
    metro_icon_create();
    hint_toast_create(scr);
    s_oct_toast = theme_rect(scr, 10, STRIP_Y - 26, 300, 22, COL_CORAL, 11);
    lv_obj_center(theme_label(s_oct_toast, FONT_12, COL_BG, ""));
    lv_obj_add_flag(s_oct_toast, LV_OBJ_FLAG_HIDDEN);
    if (song && song->n_notes) {
        s_auto = lv_malloc(song->n_notes);
        if (s_auto) memset(s_auto, 0, song->n_notes);
    }
    bottom_bar_create(&s_bottom, scr);
    run_restart_chip(&s_bottom, restart_clicked, NULL);   // restart on screen
    if (mode == PRACTICE_GAME) {
        status_bar_set_lives(&s_bar, run()->stats.lives, run()->cfg.lives);
        s_seen_lives = run()->stats.lives;
        s_seen_speedups = 0;
    } else if (song) {
        char buf[16];
        snprintf(buf, sizeof(buf), LV_SYMBOL_BELL " %d", (int)(song_beat_bpm(song) * run()->cfg.tempo_scale + 0.5f));
        status_bar_set_info(&s_bar, buf);
    }
    if (song && set->count_in && practice_position(run()) < 0) create_countin(scr, song);
    // The strip is the keyboard with its shift undone
    keystrip_set_low(&s_keys, UU_KEYBOARD_LO);
    lv_group_focus_obj(s_pause_icon);
    if (restarted) {
        g_state.key_offset = s_restart_offset;  // (Restart: the shift is known already)
        return;
    }
    // Held until the leftmost white key: it tells the keyboard's OCTAVE shift
    practice_pause(run(), gui_now_ms());
    run_gate_begin(&s_gate, scr);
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
            s_auto_pitch[n->pitch] = 1;
        }
        if (pos >= (int32_t)(n->start + n->dur)) {
            auto_off(n->pitch);
            s_auto[i] = 2;
        }
    }
}

// Toasts shown long enough (signed: one may have been shown after `now` was taken)
static void hide_toasts(uint32_t now)
{
    if (s_hint_toast && !lv_obj_has_flag(s_hint_toast, LV_OBJ_FLAG_HIDDEN) &&
        (int32_t)(now - s_hint_toast_ms) > 1200) {
        lv_obj_add_flag(s_hint_toast, LV_OBJ_FLAG_HIDDEN);
    }
    if (s_oct_toast && !lv_obj_has_flag(s_oct_toast, LV_OBJ_FLAG_HIDDEN) && (int32_t)(now - s_oct_toast_ms) > 3000) {
        lv_obj_add_flag(s_oct_toast, LV_OBJ_FLAG_HIDDEN);
    }
}

static void update_keys(const practice_t *r)
{
    uint8_t st[128] = {0};
    if (run_gate_keys(&s_gate, st)) {
        keystrip_update(&s_keys, st);
        return;
    }
    if (s_hints && r->song) {
        uint32_t idx[16];
        int n = view_after_notes(r, idx, 16);
        for (int k = 0; k < n; k++) {
            const song_note_t *nt = &r->song->notes[idx[k]];
            st[nt->pitch] = nt->staff == STAFF_BASS ? KEY_SOON_LEFT : KEY_SOON;   // faintly, in its hand's colour
        }
    }
    if (s_auto && r->song) {
        for (uint32_t i = 0; i < r->song->n_notes; i++) {
            if (s_auto[i] == 1) st[r->song->notes[i].pitch] = KEY_OTHER;
        }
    }
    if (s_hints && r->song) {
        uint32_t idx[16];
        int n = view_next_notes(r, idx, 16);
        for (int k = 0; k < n; k++) {
            const song_note_t *nt = &r->song->notes[idx[k]];
            st[nt->pitch] = nt->staff == STAFF_BASS ? KEY_NEXT_LEFT : KEY_NEXT;   // the hand by its colour
        }
    }
    for (int p = 0; p < 128; p++) {
        if (!s_down[p]) continue;
        if (r->cfg.mode == PRACTICE_FREE || r->held_note[p]) st[p] = KEY_HELD;
        else st[p] = r->song && octave_off(r, (uint8_t)p) ? KEY_WARN : KEY_WRONG;   // right name: yellow
    }
    keystrip_update(&s_keys, st);
}

static void slider_text(char *buf, size_t len)
{
    if (g_state.slider_pct >= 0) {
        snprintf(buf, len, "%s   " LV_SYMBOL_KEYBOARD " %d%%", theme_patch_name(g_state.instrument), g_state.slider_pct);
    } else {
        snprintf(buf, len, "%s", theme_patch_name(g_state.instrument));
    }
}

static void frame_free(const practice_t *r)
{
    char buf[48];
    const practice_stats_t *st = &r->stats;
    uint32_t s = st->elapsed_ms / 1000;
    snprintf(buf, sizeof(buf), "%lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60));
    theme_set_text(s_time, buf);
    theme_set_text(s_instr_name, theme_patch_name(g_state.instrument));
    snprintf(buf, sizeof(buf), tr(S_SOUND_N_OF), g_state.instrument + 1, synth_patch_count());
    theme_set_text(s_instr_count, buf);
    snprintf(buf, sizeof(buf), "%lu", (unsigned long)st->keys);
    theme_set_text(s_notes, buf);
    practice_summary_t sum = practice_summarize(r);
    snprintf(buf, sizeof(buf), "%d", (int)(sum.notes_per_min + 0.5f));
    theme_set_text(s_rate, buf);
    if (st->keys) {
        snprintf(buf, sizeof(buf), "%d", st->vel_min);
        theme_set_text(s_vel_lo, buf);
        snprintf(buf, sizeof(buf), "%d", st->vel_max);
        theme_set_text(s_vel_hi, buf);
        int x1 = st->vel_min * 82 / 127, x2 = st->vel_max * 82 / 127;
        if (x2 - x1 < 5) x2 = x1 + 5;
        lv_obj_set_x(s_vel_bar, 8 + x1);
        lv_obj_set_width(s_vel_bar, x2 - x1);
        lv_obj_remove_flag(s_vel_bar, LV_OBJ_FLAG_HIDDEN);
    }
    if (s_last_dirty) {
        s_last_dirty = false;
        // Right-aligned: the newest chip is the last one
        for (int i = 0; i < LAST_NOTES; i++) {
            int k = i - (LAST_NOTES - s_n_last);
            if (k >= 0) {
                theme_set_color(s_chip[i], theme_note_color(s_last[k]));
                theme_set_text(s_chip_label[i], theme_note_letter(s_last[k]));
            } else {
                theme_set_color(s_chip[i], COL_SURFACE);
                theme_set_text(s_chip_label[i], "");
            }
        }
    }
#if GUI_PERF
    snprintf(buf, sizeof(buf), tr(S_VOICES), g_state.active_voices);   // developer numbers
    theme_set_text(s_bottom.l[0], buf);
    snprintf(buf, sizeof(buf), "cpu %d%%", g_state.cpu_pct);
    theme_set_text(s_bottom.l[1], buf);
#endif
    if (g_state.slider_pct >= 0) snprintf(buf, sizeof(buf), LV_SYMBOL_KEYBOARD " %d%%", g_state.slider_pct);
    else buf[0] = '\0';
    theme_set_text(s_bottom.l[2], g_state.sustain ? tr(S_PEDAL) : buf);
}

// "• short 3": a bullet and a counter text
static void bullet(char *buf, size_t len, i18n_str_t id, uint32_t n)
{
    char t[48];
    snprintf(t, sizeof(t), tr(id), (unsigned long)n);
    snprintf(buf, len, LV_SYMBOL_BULLET " %s", t);
}

static void frame_countin(int32_t pos)
{
    // The lead-in is whole bars: the disc of the beat within the bar
    int32_t beat_ticks = (int32_t)(song_ticks_per_bar(run()->song) / (run()->song->ts_num ? run()->song->ts_num : 4));
    if (beat_ticks <= 0) beat_ticks = SONG_PPQ;
    int32_t elapsed = pos + s_lead_ticks;
    int beat = elapsed < 0 ? 0 : (int)(elapsed / beat_ticks) % s_beats;
    if (beat == s_shown_beat) return;
    s_shown_beat = beat;
    for (int i = 0; i < s_beats; i++) {
        lv_obj_t *d = s_disc[i];
        bool past = i < beat, cur = i == beat;
        lv_obj_set_style_bg_color(d, past ? lv_color_hex(0x2B4A80) : cur ? COL_SKY : COL_BG, 0);
        lv_obj_set_style_border_width(d, past || cur ? 0 : 2, 0);
        lv_obj_set_style_outline_width(d, cur ? 3 : 0, 0);
        lv_obj_set_style_text_color(s_disc_num[i], cur ? COL_BG : past ? COL_DIM : COL_MUTE, 0);
    }
}

// The metronome (Settings, per player), like an external one: silent until the first
// key (the one at the start gate included; a song that starts moving without a key, as
// after Restart, starts it too), its first tick on that key, then steady through the
// start gate, pauses and the song waiting at a note. A song's tempo and time signature
// set its beat; once, when the song starts moving (the count-in), it lines up with the
// song's beats. After that only a tempo change (Game's speed-ups, Free play's tempo)
// moves it, keeping its phase. The audio task clicks the beats (synth_metronome).
static void metro_retempo(uint32_t period_us)
{
    if (period_us == s_metro_period_us) return;
    // The beat just gone becomes the anchor: the next comes one new period after it
    int64_t now = esp_timer_get_time();
    if (s_metro_period_us && now > s_metro_anchor_us) {
        int64_t k = (now - s_metro_anchor_us) / s_metro_period_us;
        s_metro_anchor_us += k * (int64_t)s_metro_period_us;
    }
    s_metro_period_us = period_us;
}

// may_sync: the song's beats may take the metronome over (not in the call that starts
// it: the audio task first gets the beat at the key, to tick on it)
static void metronome_frame(const practice_t *r, bool may_sync)
{
    uint8_t level = library_metronome();
    if (!level) {
        synth_metronome(0, 0, 0);
        return;
    }
    if (!r->song) {
        metro_retempo(60000000u / library_metronome_bpm());
        synth_metronome(s_metro_anchor_us, s_metro_period_us, s_metro_started ? level : 0);
        return;
    }
    const song_t *s = r->song;
    uint32_t bar = song_ticks_per_bar(s);
    uint8_t per_bar = s->ts_num ? s->ts_num : 4;
    uint32_t beat = bar / per_bar;
    if (!bar || !beat) return;
    metro_retempo((uint32_t)llround(beat * r->ms_per_tick * 1000.0));
    if (may_sync && !s_metro_synced && !s_gate.waiting && !practice_paused(r) && !r->waiting &&
        !practice_finished(r)) {
        // The song moves: its first bar line's time on the GUI clock (wrap-safe: the
        // engine's clock is gui_now_ms() - start_raw), in esp_timer time, is a beat
        double first_ms = (double)r->t0_ms + (double)(s->bar_offset % bar) * r->ms_per_tick;
        uint32_t first_raw = r->start_raw + (uint32_t)(int64_t)llround(first_ms);
        int64_t now_us = esp_timer_get_time();
        s_metro_anchor_us = now_us + (int64_t)(int32_t)(first_raw - (uint32_t)(now_us / 1000)) * 1000;
        s_metro_synced = true;
        s_metro_started = true;
    }
    synth_metronome(s_metro_anchor_us, s_metro_period_us, s_metro_started ? level : 0);
}

// The first key of the run: the metronome ticks from it, on it
static void metro_start(void)
{
    if (s_metro_started) return;
    s_metro_started = true;
    s_metro_anchor_us = esp_timer_get_time();
    metronome_frame(run(), false);
}

static void frame(uint32_t now)
{
    practice_t *r = run();
    metronome_frame(r, true);
    // The sound changed (here, from the keyboard or the web page): its name for a moment
    if (s_hint_toast && g_state.instrument != s_shown_instr && r->cfg.mode != PRACTICE_FREE) {
        s_shown_instr = g_state.instrument;
        char t[48];
        snprintf(t, sizeof(t), LV_SYMBOL_AUDIO "  %s", theme_patch_name(s_shown_instr));
        hint_toast(t);
    }
    // Keyboard taken away mid-song: pause (the "plug in" notice covers the screen). Only
    // the change counts: playing without a keyboard (web test keys) must still work.
    run_kbd_t kbd = run_kbd_change(&s_kbd_was_on);
    if (kbd == RUN_KBD_TAKEN && !s_pause_panel && !s_ending && !practice_finished(r)) {
        pause_run(tr(S_KBD_AWAY));
        s_why_away = true;
    }
    if (s_pause_panel) {
        if (kbd == RUN_KBD_BACK && s_why_away && s_pause_why) {
            theme_set_text(s_pause_why, "");             // plugged in again
            s_why_away = false;
        }
        status_bar_update(&s_bar);
        update_keys(r);                         // keys let go during the pause show up
        hide_toasts(now);
        return;
    }
    // A key-up the GUI never heard of (its queue overflowed while it was busy): the
    // synth knows the key is up, so let go of it here too
    for (int p = 0; p < 128; p++) {
        // (signed: a key that arrived during this frame's events is newer than `now`)
        if (s_down[p] && (int32_t)(now - s_down_ms[p]) > 300 && !s_auto_pitch[p] &&
            !(g_state.notes_down[p >> 5] & (1u << (p & 31)))) {
            s_down[p] = false;
            practice_note_off(r, (uint8_t)p, now);
        }
    }
    practice_tick(r, now);
    if (practice_finished(r) && !s_ending) {
        end_run();
        return;
    }
    status_bar_update(&s_bar);
    hide_toasts(now);
    accompaniment();
    update_keys(r);
    if (r->cfg.mode == PRACTICE_FREE) {
        frame_free(r);
        return;
    }

    char buf[64];
    const practice_stats_t *st = &r->stats;
    int32_t pos = practice_position(r);
    if (s_countin) {
        if (pos < 0) {
            frame_countin(pos);
            snprintf(buf, sizeof(buf), trn(S_COUNTIN_BARS, s_countin_bars), (long)s_countin_bars);
            theme_set_text(s_bottom.l[0], buf);
            slider_text(buf, sizeof(buf));
            theme_set_text(s_bottom.right, buf);
            return;
        }
        lv_obj_delete(s_countin);
        s_countin = NULL;
    }
    view_update(s_view);
    // Counted from the first bar line (a pickup is bar 0... shown as bar 1 like the rest)
    uint32_t bars = r->song->length ? song_bar_index(r->song, r->song->length - 1) + 1 : 0;
    uint32_t cur = pos > 0 ? song_bar_index(r->song, (uint32_t)pos) + 1 : 1;
    if (cur > bars) cur = bars;

    if (r->cfg.mode == PRACTICE_GAME) {
        status_bar_set_lives(&s_bar, st->lives, r->cfg.lives);
        bool sounds = library_game() & LIBRARY_GAME_SOUNDS;
        if (st->missed > s_seen_missed) {
            game_view_feedback(s_view, false, 0, -1);
            if (sounds && st->lives != 1) synth_sfx(SFX_MISS);
        }
        if (st->lives < s_seen_lives && st->lives == 1) {
            // On the last life: a warning sound, a word, and the heart blinks
            if (sounds) synth_sfx(SFX_LAST_LIFE);
            toast(tr(S_LAST_LIFE), COL_RED);
        }
        s_seen_lives = st->lives;
        if (st->lives == 1) status_bar_blink_last(&s_bar, (now / 400) % 2);
        if (st->speedups > s_seen_speedups) {
            s_seen_speedups = st->speedups;
            snprintf(buf, sizeof(buf), tr(S_FASTER), (int)(r->cfg.tempo_scale * 100.0f + 0.5f));
            toast(buf, COL_SUN);
        }
        s_seen_missed = st->missed;
        snprintf(buf, sizeof(buf), tr(S_HITS_N), (unsigned long)st->hit);
        theme_set_text(s_bottom.l[0], buf);
        theme_set_text_color(s_bottom.l[0], COL_TEAL);
        snprintf(buf, sizeof(buf), tr(S_MISSED_N), (unsigned long)st->missed);
        theme_set_text(s_bottom.l[1], buf);
        theme_set_text_color(s_bottom.l[1], COL_RED);
        snprintf(buf, sizeof(buf), tr(S_STREAK_N), (unsigned long)st->streak);
        theme_set_text(s_bottom.l[2], buf);
        theme_set_text(s_bottom.right, theme_patch_name(g_state.instrument));
    } else if (r->cfg.mode == PRACTICE_TRAIN) {
        bullet(buf, sizeof(buf), S_SHORT_N, st->dur_short);
        theme_set_text(s_bottom.l[0], buf);
        theme_set_text_color(s_bottom.l[0], COL_SUN);
        bullet(buf, sizeof(buf), S_RIGHT_N, st->dur_good);
        theme_set_text(s_bottom.l[1], buf);
        theme_set_text_color(s_bottom.l[1], COL_TEAL);
        bullet(buf, sizeof(buf), S_LONG_N, st->dur_long);
        theme_set_text(s_bottom.l[2], buf);
        theme_set_text_color(s_bottom.l[2], COL_CORAL);
        snprintf(buf, sizeof(buf), tr(S_BAR_N), (unsigned long)cur, (unsigned long)bars);
        theme_set_text(s_bottom.right, buf);
    } else {
        snprintf(buf, sizeof(buf), tr(S_BAR_N), (unsigned long)cur, (unsigned long)bars);
        theme_set_text(s_bottom.l[0], buf);
        snprintf(buf, sizeof(buf), tr(S_RIGHT_N), (unsigned long)st->hit);
        theme_set_text(s_bottom.l[1], buf);
        theme_set_text_color(s_bottom.l[1], COL_TEAL);
        snprintf(buf, sizeof(buf), tr(S_MISSED_N), (unsigned long)(st->missed + st->wrong));
        theme_set_text(s_bottom.l[2], buf);
        theme_set_text_color(s_bottom.l[2], COL_RED);
        slider_text(buf, sizeof(buf));
        theme_set_text(s_bottom.right, buf);
    }
}

static void leave(void)
{
    synth_metronome(0, 0, 0);                   // (silent elsewhere)
    stop_accompaniment();
    practice_mode_t mode = run()->cfg.mode;
    if (s_hint_toast && mode != PRACTICE_FREE && s_hints != !!(library_hint_modes() & (1 << mode))) {
        library_set_hint_modes((uint8_t)(library_hint_modes() ^ (1 << mode)));
    }
    lv_free(s_auto);
    s_auto = NULL;
    s_view = NULL;
    s_countin = NULL;
    s_hint_toast = NULL;
    s_metro_icon = NULL;
    s_oct_toast = NULL;
    s_pause_panel = s_pause_why = s_hint_icon = NULL;
    run_gate_forget(&s_gate);
    if (!s_restart) g_state.key_offset = 0;     // elsewhere the keyboard is as it is
}

const gui_screen_t scr_play = {.create = create, .frame = frame, .midi = midi, .key = key, .leave = leave};
