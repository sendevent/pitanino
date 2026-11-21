// Practice engine: matching, timing, durations, wait mode, game, summary
#include <string.h>
#include "unity.h"
#include "practice.h"
#include "tests.h"

// 120 bpm: one quarter (480 ticks) = 500 ms
#define Q 480
#define QMS 500

static song_t s_song;

// Freed by the runner after every test, also when an assertion stopped it early
void practice_tests_cleanup(void)
{
    song_free(&s_song);
}

static void make_song(const uint8_t *pitches, const uint8_t *staffs, int n, uint32_t step)
{
    song_init(&s_song);
    for (int i = 0; i < n; i++) {
        song_note_t note = {.start = (uint32_t)i * step, .dur = step, .pitch = pitches[i], .vel = 80,
                            .staff = staffs ? staffs[i] : STAFF_TREBLE, .accidental = SONG_ACC_NONE};
        TEST_ASSERT_TRUE(song_add_note(&s_song, &note));
    }
    song_finish(&s_song);
}

static practice_cfg_t cfg(practice_mode_t mode, bool wait)
{
    practice_cfg_t c = practice_default_cfg(mode);
    c.wait_for_notes = wait;
    c.patience_ticks = 0;                  // strict timing unless a test sets it
    c.lead_in_ms = 1000;
    c.window_ms = 200;
    return c;
}

// Play note i of the song exactly on time (offset ms), holding it for hold_ms
static void play(practice_t *p, uint8_t pitch, uint32_t at, uint32_t hold_ms)
{
    practice_note_on(p, pitch, 90, at);
    practice_note_off(p, pitch, at + hold_ms);
}

static void test_mode_names_and_defaults(void)
{
    TEST_ASSERT_EQUAL_STRING("Free play", practice_mode_name(PRACTICE_FREE));
    TEST_ASSERT_EQUAL_STRING("Game", practice_mode_name(PRACTICE_GAME));
    TEST_ASSERT_EQUAL_STRING("?", practice_mode_name((practice_mode_t)99));
    TEST_ASSERT_TRUE(practice_default_cfg(PRACTICE_FOLLOW).wait_for_notes);
    TEST_ASSERT_FALSE(practice_default_cfg(PRACTICE_GAME).wait_for_notes);
    TEST_ASSERT_EQUAL_UINT8(PRACTICE_HANDS_BOTH, practice_default_cfg(PRACTICE_TRAIN).hands);
    // Train keeps the beat, waiting about a beat for a late note; only Follow waits for every one
    TEST_ASSERT_FALSE(practice_default_cfg(PRACTICE_TRAIN).wait_for_notes);
    TEST_ASSERT_EQUAL_UINT32(SONG_PPQ, practice_default_cfg(PRACTICE_TRAIN).patience_ticks);
    TEST_ASSERT_EQUAL_UINT32(0, practice_default_cfg(PRACTICE_GAME).patience_ticks);
}

static void test_timed_perfect_run(void)
{
    const uint8_t pitches[] = {60, 62, 64, 65};
    make_song(pitches, NULL, 4, Q);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_FOLLOW, false);
    TEST_ASSERT_TRUE(practice_start(&p, &s_song, &c, 0));
    for (int i = 0; i < 4; i++) play(&p, pitches[i], 1000 + i * QMS, QMS - 20);
    practice_tick(&p, 1000 + 4 * QMS + 300);
    TEST_ASSERT_TRUE(practice_finished(&p));
    TEST_ASSERT_EQUAL_UINT32(4, p.stats.expected);
    TEST_ASSERT_EQUAL_UINT32(4, p.stats.hit);
    TEST_ASSERT_EQUAL_UINT32(0, p.stats.missed);
    TEST_ASSERT_EQUAL_UINT32(0, p.stats.wrong);
    TEST_ASSERT_EQUAL_UINT32(4, p.stats.dur_good);
    TEST_ASSERT_EQUAL_UINT32(4, p.stats.best_streak);
    TEST_ASSERT_EQUAL_UINT32(4, p.stats.on_time);
    TEST_ASSERT_EQUAL_UINT32(0, p.stats.early + p.stats.late);
    practice_summary_t r = practice_summarize(&p);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 100.0f, r.accuracy_pct);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, r.timing_mean_abs_ms);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 100.0f, r.duration_pct);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 120.0f, r.tempo_bpm);
    practice_free(&p);
    song_free(&s_song);
}

static void test_timing_early_late_and_window(void)
{
    const uint8_t pitches[] = {60, 62, 64};
    make_song(pitches, NULL, 3, Q);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_FOLLOW, false);
    practice_start(&p, &s_song, &c, 0);
    play(&p, 60, 1000 - 100, 400);          // 100 ms early
    play(&p, 62, 1500 + 150, 300);          // 150 ms late
    play(&p, 64, 2000 + 350, 300);          // outside the 200 ms window -> wrong + missed
    practice_tick(&p, 4000);
    TEST_ASSERT_EQUAL_UINT32(2, p.stats.hit);
    TEST_ASSERT_EQUAL_UINT32(1, p.stats.missed);
    TEST_ASSERT_EQUAL_UINT32(1, p.stats.wrong);
    TEST_ASSERT_EQUAL_INT16(-100, p.notes[0].timing_ms);
    TEST_ASSERT_EQUAL_INT16(150, p.notes[1].timing_ms);
    TEST_ASSERT_EQUAL(NOTE_MISSED, p.notes[2].state);
    TEST_ASSERT_EQUAL_UINT32(1, p.stats.early);
    TEST_ASSERT_EQUAL_UINT32(1, p.stats.late);
    TEST_ASSERT_EQUAL_UINT32(0, p.stats.on_time);
    practice_summary_t r = practice_summarize(&p);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 125.0f, r.timing_mean_abs_ms);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 25.0f, r.timing_bias_ms);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, r.accuracy_pct);   // 2 / (3 + 1)
    practice_free(&p);
    song_free(&s_song);
}

static void test_wrong_key_breaks_streak(void)
{
    const uint8_t pitches[] = {60, 62};
    make_song(pitches, NULL, 2, Q);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_FOLLOW, false);
    practice_start(&p, &s_song, &c, 0);
    play(&p, 60, 1000, 400);
    TEST_ASSERT_EQUAL_UINT32(1, p.stats.streak);
    play(&p, 61, 1200, 100);                // nothing written there
    TEST_ASSERT_EQUAL_UINT32(0, p.stats.streak);
    TEST_ASSERT_EQUAL_UINT32(1, p.stats.wrong);
    play(&p, 62, 1500, 400);
    TEST_ASSERT_EQUAL_UINT32(1, p.stats.best_streak);
    practice_free(&p);
    song_free(&s_song);
}

static void test_durations_short_long(void)
{
    const uint8_t pitches[] = {60, 62, 64};
    make_song(pitches, NULL, 3, 2 * Q);     // half notes: 1000 ms each
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_TRAIN, false);
    practice_start(&p, &s_song, &c, 0);
    play(&p, 60, 1000, 300);                // far too short
    play(&p, 62, 2000, 1000);               // right
    play(&p, 64, 3000, 1800);               // far too long
    TEST_ASSERT_EQUAL_UINT32(3, p.stats.dur_checked);
    TEST_ASSERT_EQUAL_UINT32(1, p.stats.dur_short);
    TEST_ASSERT_EQUAL_UINT32(1, p.stats.dur_good);
    TEST_ASSERT_EQUAL_UINT32(1, p.stats.dur_long);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.3f, practice_fill(&p, 0));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.8f, practice_fill(&p, 2));
    TEST_ASSERT_EQUAL_INT(-1, practice_length_verdict(&p, 0));
    TEST_ASSERT_EQUAL_INT(0, practice_length_verdict(&p, 1));
    TEST_ASSERT_EQUAL_INT(1, practice_length_verdict(&p, 2));
    TEST_ASSERT_EQUAL_INT(-1, practice_length_verdict(&p, 9));    // out of range is safe
    practice_free(&p);
    song_free(&s_song);
}

static void test_fill_while_held(void)
{
    const uint8_t pitches[] = {60};
    make_song(pitches, NULL, 1, 2 * Q);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_TRAIN, false);
    practice_start(&p, &s_song, &c, 0);
    practice_note_on(&p, 60, 80, 1000);
    practice_tick(&p, 1500);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.5f, practice_fill(&p, 0));
    TEST_ASSERT_EQUAL(NOTE_HELD, p.notes[0].state);
    TEST_ASSERT_EQUAL_INT(-1, practice_length_verdict(&p, 0));    // keep holding
    practice_tick(&p, 1000 + 750);                                // within 30% of 1000 ms
    TEST_ASSERT_EQUAL_INT(0, practice_length_verdict(&p, 0));     // can let go now
    practice_tick(&p, 1000 + 1400);
    TEST_ASSERT_EQUAL_INT(1, practice_length_verdict(&p, 0));     // held too long already
    TEST_ASSERT_EQUAL_FLOAT(0.0f, practice_fill(&p, 5));     // out of range is safe
    practice_free(&p);
    song_free(&s_song);
}

static void test_wait_mode_stops_and_resumes(void)
{
    const uint8_t pitches[] = {60, 62, 64};
    make_song(pitches, NULL, 3, Q);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_FOLLOW, true);
    practice_start(&p, &s_song, &c, 0);
    practice_tick(&p, 999);
    TEST_ASSERT_FALSE(p.waiting);
    practice_tick(&p, 1000);
    TEST_ASSERT_TRUE(p.waiting);
    practice_tick(&p, 5000);                // nothing pressed: still waiting, nothing missed
    TEST_ASSERT_TRUE(p.waiting);
    TEST_ASSERT_EQUAL_INT32(0, practice_position(&p));
    TEST_ASSERT_EQUAL_UINT32(0, p.stats.missed);
    practice_note_on(&p, 60, 90, 5000);     // resumes from tick 0 at 5000 ms
    TEST_ASSERT_FALSE(p.waiting);
    practice_tick(&p, 5250);
    TEST_ASSERT_EQUAL_INT32(Q / 2, practice_position(&p));
    practice_note_off(&p, 60, 5450);
    play(&p, 62, 5500, 450);
    play(&p, 64, 6000, 450);
    practice_tick(&p, 7000);
    TEST_ASSERT_TRUE(practice_finished(&p));
    TEST_ASSERT_EQUAL_UINT32(3, p.stats.hit);
    TEST_ASSERT_EQUAL_UINT32(0, p.stats.timed_hits);         // no timing judged in wait mode
    practice_summary_t r = practice_summarize(&p);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, -1.0f, r.timing_mean_abs_ms);
    TEST_ASSERT_TRUE(r.tempo_bpm > 0.0f && r.tempo_bpm < 120.0f);   // the 4 s wait slowed it down
    practice_free(&p);
    song_free(&s_song);
}

static void test_wait_mode_chord_needs_all_notes(void)
{
    song_init(&s_song);
    const uint8_t chord[] = {60, 64, 67};
    for (int i = 0; i < 3; i++) {
        song_note_t n = {.start = 0, .dur = Q, .pitch = chord[i], .vel = 80, .accidental = SONG_ACC_NONE};
        song_add_note(&s_song, &n);
    }
    song_note_t last = {.start = Q, .dur = Q, .pitch = 72, .vel = 80, .accidental = SONG_ACC_NONE};
    song_add_note(&s_song, &last);
    song_finish(&s_song);

    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_FOLLOW, true);
    practice_start(&p, &s_song, &c, 0);
    practice_tick(&p, 1000);
    TEST_ASSERT_TRUE(p.waiting);
    practice_note_on(&p, 60, 80, 1100);
    practice_note_on(&p, 67, 80, 1150);
    TEST_ASSERT_TRUE(p.waiting);            // E still missing
    practice_note_on(&p, 65, 80, 1180);     // wrong key does not release the wait
    TEST_ASSERT_TRUE(p.waiting);
    TEST_ASSERT_EQUAL_UINT32(1, p.stats.wrong);
    practice_note_on(&p, 64, 80, 1200);
    TEST_ASSERT_FALSE(p.waiting);
    practice_free(&p);
    song_free(&s_song);
}

static void test_hands_filter(void)
{
    const uint8_t pitches[] = {48, 72, 50, 74};
    const uint8_t staffs[] = {STAFF_BASS, STAFF_TREBLE, STAFF_BASS, STAFF_TREBLE};
    make_song(pitches, staffs, 4, Q);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_FOLLOW, false);
    c.hands = PRACTICE_HAND_RIGHT;
    practice_start(&p, &s_song, &c, 0);
    TEST_ASSERT_EQUAL_UINT32(2, p.stats.expected);
    play(&p, 72, 1000 + QMS, 400);
    play(&p, 74, 1000 + 3 * QMS, 400);
    practice_tick(&p, 5000);
    TEST_ASSERT_EQUAL_UINT32(2, p.stats.hit);
    TEST_ASSERT_EQUAL_UINT32(0, p.stats.missed);             // left-hand notes are not missed
    TEST_ASSERT_EQUAL(NOTE_SKIPPED, p.notes[0].state);
    practice_free(&p);
    song_free(&s_song);
}

static void test_tempo_scale(void)
{
    const uint8_t pitches[] = {60, 62};
    make_song(pitches, NULL, 2, Q);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_FOLLOW, false);
    c.tempo_scale = 0.5f;                   // a quarter now lasts 1000 ms
    practice_start(&p, &s_song, &c, 0);
    TEST_ASSERT_EQUAL_INT64(2000, practice_tick_time_ms(&p, Q));
    play(&p, 60, 1000, 950);
    play(&p, 62, 2000, 950);
    TEST_ASSERT_EQUAL_UINT32(2, p.stats.hit);
    TEST_ASSERT_EQUAL_UINT32(2, p.stats.dur_good);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 60.0f, practice_summarize(&p).tempo_bpm);
    practice_free(&p);
    song_free(&s_song);
}

static void test_game_score_combo_lives(void)
{
    const uint8_t pitches[] = {60, 62, 64, 65, 67, 69};
    make_song(pitches, NULL, 6, Q);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_GAME, false);
    c.lives = 2;
    practice_start(&p, &s_song, &c, 0);
    play(&p, 60, 1000, 450);                // perfect: 100 + 50 duration bonus
    TEST_ASSERT_EQUAL_UINT32(150, p.stats.score);
    TEST_ASSERT_EQUAL_UINT32(1, p.stats.combo);
    play(&p, 62, 1500 + 100, 450);          // 100 ms late of 200 window: 50 points + 50
    TEST_ASSERT_EQUAL_UINT32(250, p.stats.score);
    practice_tick(&p, 2000 + 300);          // 64 missed: one life lost, combo broken
    TEST_ASSERT_EQUAL_UINT8(1, p.stats.lives);
    TEST_ASSERT_EQUAL_UINT32(0, p.stats.combo);
    TEST_ASSERT_FALSE(practice_finished(&p));
    practice_tick(&p, 2500 + 300);          // 65 missed: no lives left -> game over
    TEST_ASSERT_EQUAL_UINT8(0, p.stats.lives);
    TEST_ASSERT_TRUE(practice_finished(&p));
    practice_note_on(&p, 67, 80, 3000);     // input after the end is ignored
    TEST_ASSERT_EQUAL_UINT32(2, p.stats.hit);
    practice_free(&p);
    song_free(&s_song);
}

static void test_game_combo_multiplier(void)
{
    uint8_t pitches[25];
    for (int i = 0; i < 25; i++) pitches[i] = 60 + (i % 12);
    make_song(pitches, NULL, 25, Q);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_GAME, false);
    practice_start(&p, &s_song, &c, 0);
    for (int i = 0; i < 25; i++) practice_note_on(&p, pitches[i], 80, 1000 + i * QMS);
    // hits 1-9 x1, 10-19 x2, 20-25 x3, all perfect (no duration bonus: keys not released)
    TEST_ASSERT_EQUAL_UINT32(100 * (9 + 2 * 10 + 3 * 6), p.stats.score);
    practice_free(&p);
    song_free(&s_song);
}

static void test_set_tempo_keeps_position(void)
{
    uint8_t pitches[8] = {60, 62, 64, 65, 67, 69, 71, 72};
    make_song(pitches, NULL, 8, Q);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_GAME, false);
    practice_start(&p, &s_song, &c, 0);
    practice_tick(&p, 2000);                       // 2 quarters after the lead-in
    TEST_ASSERT_EQUAL_INT32(2 * Q, practice_position(&p));
    practice_set_tempo(&p, 2.0f, 2000);            // twice as fast from here
    TEST_ASSERT_EQUAL_INT32(2 * Q, practice_position(&p));
    TEST_ASSERT_EQUAL_INT64(2000 + QMS / 2, practice_tick_time_ms(&p, 3 * Q));
    // Notes 0 and 1 passed unplayed; note 2 now, note 3 at its new time: on time
    practice_note_on(&p, 64, 80, 2000);
    practice_tick(&p, 2000 + QMS / 2);
    TEST_ASSERT_EQUAL_INT32(3 * Q, practice_position(&p));
    practice_note_on(&p, 65, 80, 2000 + QMS / 2);
    TEST_ASSERT_EQUAL_UINT32(2, p.stats.hit);
    TEST_ASSERT_EQUAL_INT16(0, p.notes[3].timing_ms);
    // Out of range or no change: ignored
    practice_set_tempo(&p, 0.0f, 2300);
    practice_set_tempo(&p, 50.0f, 2300);
    TEST_ASSERT_EQUAL_FLOAT(2.0f, p.cfg.tempo_scale);
    practice_free(&p);
    song_free(&s_song);
}

// Game levels: Easy is slower and kinder than Hard; the speed scales the chosen tempo
static void test_game_levels(void)
{
    practice_cfg_t c[3];
    for (int l = 0; l < 3; l++) {
        c[l] = practice_default_cfg(PRACTICE_GAME);
        c[l].tempo_scale = 0.7f;
        practice_game_level(&c[l], l);
    }
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.42f, c[0].tempo_scale);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.70f, c[2].tempo_scale);
    for (int l = 0; l < 2; l++) {
        TEST_ASSERT_TRUE(c[l].tempo_scale < c[l + 1].tempo_scale);
        TEST_ASSERT_TRUE(c[l].window_ms > c[l + 1].window_ms);
        TEST_ASSERT_TRUE(c[l].lives > c[l + 1].lives);
    }
    practice_cfg_t out = practice_default_cfg(PRACTICE_GAME);
    practice_game_level(&out, 7);                     // clamped: Hard
    TEST_ASSERT_EQUAL_UINT16(c[2].window_ms, out.window_ms);
    // Easy: one key a beat, no game over; Hard: every note
    TEST_ASSERT_EQUAL_UINT16(Q, c[0].gap_ticks);
    TEST_ASSERT_TRUE(c[0].single && c[0].endless);
    TEST_ASSERT_EQUAL_UINT16(0, c[2].gap_ticks);
    TEST_ASSERT_FALSE(c[2].single || c[2].endless);
}

// Easy: of sixteenths only one a beat stays to catch, of a chord the highest; the
// others are skipped (they play by themselves)
static void test_game_thin_out(void)
{
    song_init(&s_song);
    for (int i = 0; i < 8; i++) {                     // sixteenths: 4 a beat
        song_note_t n = {.start = (uint32_t)i * Q / 4, .dur = Q / 4, .pitch = (uint8_t)(60 + i), .vel = 80,
                         .staff = STAFF_TREBLE, .accidental = SONG_ACC_NONE};
        TEST_ASSERT_TRUE(song_add_note(&s_song, &n));
    }
    const uint8_t chord[3] = {48, 64, 55};            // a chord on beat 3 (bass and treble)
    for (int i = 0; i < 3; i++) {
        song_note_t n = {.start = 2 * Q, .dur = Q, .pitch = chord[i], .vel = 80,
                         .staff = chord[i] < 60 ? STAFF_BASS : STAFF_TREBLE, .accidental = SONG_ACC_NONE};
        TEST_ASSERT_TRUE(song_add_note(&s_song, &n));
    }
    song_finish(&s_song);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_GAME, false);
    practice_game_level(&c, 0);
    practice_start(&p, &s_song, &c, 0);
    TEST_ASSERT_EQUAL_UINT32(3, p.stats.expected);    // beat 1, beat 2, the chord's top
    int kept = 0;
    for (uint32_t i = 0; i < s_song.n_notes; i++) {
        if (p.notes[i].state == NOTE_SKIPPED) continue;
        kept++;
        uint32_t st = s_song.notes[i].start;
        TEST_ASSERT_EQUAL_UINT32(0, st % Q);
        if (st == 2 * Q) TEST_ASSERT_EQUAL_UINT8(64, s_song.notes[i].pitch);
    }
    TEST_ASSERT_EQUAL_INT(3, kept);
    practice_free(&p);
    // Normal: an eighth apart
    c = cfg(PRACTICE_GAME, false);
    practice_game_level(&c, 1);
    practice_start(&p, &s_song, &c, 0);
    TEST_ASSERT_EQUAL_UINT32(4 + 3, p.stats.expected);
    practice_free(&p);
    song_free(&s_song);
}

// Easy has no game over: the hearts run out, the song goes on
static void test_game_endless(void)
{
    const uint8_t pitches[] = {60, 62, 64, 65};
    make_song(pitches, NULL, 4, Q);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_GAME, false);
    c.lives = 1;
    c.endless = true;
    practice_start(&p, &s_song, &c, 0);
    practice_tick(&p, 1000 + 300);                    // 60 missed: no hearts left
    TEST_ASSERT_EQUAL_UINT8(0, p.stats.lives);
    TEST_ASSERT_FALSE(practice_finished(&p));
    practice_tick(&p, 1500 + 300);                    // 62 missed too: still playing
    TEST_ASSERT_FALSE(practice_finished(&p));
    play(&p, 64, 2000, 400);
    TEST_ASSERT_EQUAL_UINT32(1, p.stats.hit);
    practice_free(&p);
    song_free(&s_song);
}

// Game speed-up: a step every 10 hits in a row, up to 30 % faster
static void test_game_speed_up(void)
{
    uint8_t pitches[80];
    for (int i = 0; i < 80; i++) pitches[i] = 60 + (i % 12);
    make_song(pitches, NULL, 80, Q);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_GAME, false);
    c.speed_up = true;
    c.lives = 9;
    practice_start(&p, &s_song, &c, 0);
    for (int i = 0; i < 30; i++) {
        uint32_t at = (uint32_t)practice_tick_time_ms(&p, s_song.notes[i].start);
        practice_note_on(&p, pitches[i], 80, at);
    }
    TEST_ASSERT_EQUAL_UINT32(30, p.stats.hit);
    TEST_ASSERT_EQUAL_UINT32(0, p.stats.missed);
    TEST_ASSERT_EQUAL_UINT32(3, p.stats.speedups);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.05f * 1.05f * 1.05f, p.cfg.tempo_scale);
    // A wrong key resets the run of hits: the next step needs 10 new ones
    practice_note_on(&p, 20, 80, (uint32_t)practice_tick_time_ms(&p, s_song.notes[30].start) - 100);
    for (int i = 30; i < 39; i++) {
        practice_note_on(&p, pitches[i], 80, (uint32_t)practice_tick_time_ms(&p, s_song.notes[i].start));
    }
    TEST_ASSERT_EQUAL_UINT32(3, p.stats.speedups);
    for (int i = 39; i < 80; i++) {
        practice_note_on(&p, pitches[i], 80, (uint32_t)practice_tick_time_ms(&p, s_song.notes[i].start));
    }
    TEST_ASSERT_EQUAL_UINT32(0, p.stats.missed);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.30f, p.cfg.tempo_scale);   // capped
    TEST_ASSERT_EQUAL_UINT32(6, p.stats.speedups);
    practice_free(&p);
    song_free(&s_song);

    // Off: the tempo stays
    make_song(pitches, NULL, 20, Q);
    c.speed_up = false;
    practice_start(&p, &s_song, &c, 0);
    for (int i = 0; i < 20; i++) practice_note_on(&p, pitches[i], 80, 1000 + i * QMS);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, p.cfg.tempo_scale);
    practice_free(&p);
    song_free(&s_song);
}

// Pause: the clock stops, nothing is missed, keys are ignored; resume continues
static void test_pause_resume(void)
{
    uint8_t pitches[4] = {60, 62, 64, 65};
    make_song(pitches, NULL, 4, Q);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_GAME, false);
    practice_start(&p, &s_song, &c, 0);
    practice_note_on(&p, 60, 80, 1000);            // note 0 on time
    practice_pause(&p, 1100);
    TEST_ASSERT_TRUE(practice_paused(&p));
    int32_t pos = practice_position(&p);
    practice_tick(&p, 60000);                       // a minute away: nothing passes
    TEST_ASSERT_EQUAL_UINT32(0, p.stats.missed);
    TEST_ASSERT_EQUAL_INT32(pos, practice_position(&p));
    practice_note_on(&p, 62, 80, 60000);            // ignored while paused
    TEST_ASSERT_EQUAL_UINT32(1, p.stats.hit);
    TEST_ASSERT_EQUAL_UINT32(1, p.stats.keys);
    practice_note_off(&p, 60, 60000);               // let go during the pause: held 100 ms
    TEST_ASSERT_EQUAL_UINT32(100, p.notes[0].held_ms);
    practice_resume(&p, 61000);
    TEST_ASSERT_FALSE(practice_paused(&p));
    // Note 1 was due 400 ms after the pause began: now at 61000 + 400
    practice_note_on(&p, 62, 80, 61000 + QMS - 100);
    TEST_ASSERT_EQUAL_UINT32(2, p.stats.hit);
    TEST_ASSERT_EQUAL_INT16(0, p.notes[1].timing_ms);
    TEST_ASSERT_EQUAL_UINT32(0, p.stats.missed);
    // Stopping while paused works too
    practice_pause(&p, 61500);
    practice_stop(&p, 70000);
    TEST_ASSERT_TRUE(practice_finished(&p));
    TEST_ASSERT_TRUE(p.stats.elapsed_ms < 3000);    // the pauses don't count as playing time
    practice_free(&p);
    song_free(&s_song);
}

static void test_free_mode_stats(void)
{
    practice_t p;
    practice_cfg_t c = practice_default_cfg(PRACTICE_FREE);
    TEST_ASSERT_TRUE(practice_start(&p, NULL, &c, 0));
    practice_note_on(&p, 60, 40, 0);
    practice_note_off(&p, 60, 200);
    practice_note_on(&p, 64, 100, 30000);
    practice_note_off(&p, 64, 30100);
    practice_stop(&p, 60000);
    TEST_ASSERT_TRUE(practice_finished(&p));
    practice_summary_t r = practice_summarize(&p);
    TEST_ASSERT_EQUAL_UINT32(2, p.stats.keys);
    TEST_ASSERT_EQUAL_UINT8(40, p.stats.vel_min);
    TEST_ASSERT_EQUAL_UINT8(100, p.stats.vel_max);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 70.0f, r.vel_mean);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 2.0f, r.notes_per_min);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, -1.0f, r.accuracy_pct);  // nothing to compare against
    TEST_ASSERT_EQUAL_UINT32(60000, p.stats.elapsed_ms);
    practice_free(&p);
}

static void test_repeated_key_and_clock(void)
{
    const uint8_t pitches[] = {60, 60, 60};
    make_song(pitches, NULL, 3, Q);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_FOLLOW, false);
    practice_start(&p, &s_song, &c, 0);
    practice_note_on(&p, 60, 80, 1000);
    practice_note_on(&p, 60, 80, 1500);     // key-up lost: second press still counts
    practice_note_off(&p, 60, 1900);
    practice_tick(&p, 1200);                // clock going backwards is ignored
    play(&p, 60, 2000, 400);
    practice_tick(&p, 4000);
    TEST_ASSERT_EQUAL_UINT32(3, p.stats.hit);
    TEST_ASSERT_EQUAL_UINT32(0, p.stats.missed);
    practice_free(&p);
    song_free(&s_song);
}

static void test_stop_early_and_lead_in(void)
{
    const uint8_t pitches[] = {60, 62};
    make_song(pitches, NULL, 2, Q);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_FOLLOW, false);
    practice_start(&p, &s_song, &c, 0);
    practice_tick(&p, 500);
    TEST_ASSERT_TRUE(practice_position(&p) < 0);              // still counting in
    practice_stop(&p, 700);
    TEST_ASSERT_TRUE(practice_finished(&p));
    TEST_ASSERT_TRUE(p.stopped);
    practice_free(&p);
    song_free(&s_song);
}

// --- regressions from the code review ---------------------------------------

static void test_wait_mode_rejects_later_notes_while_waiting(void)
{
    const uint8_t pitches[] = {60, 62, 64, 65};
    make_song(pitches, NULL, 4, Q);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_FOLLOW, true);
    practice_start(&p, &s_song, &c, 0);
    practice_tick(&p, 11000);               // waiting at C for 10 s
    TEST_ASSERT_TRUE(p.waiting);
    play(&p, 65, 11000, 200);               // F and E belong to later notes
    play(&p, 64, 11300, 200);
    TEST_ASSERT_EQUAL_UINT32(0, p.stats.hit);
    TEST_ASSERT_EQUAL_UINT32(2, p.stats.wrong);
    TEST_ASSERT_TRUE(p.waiting);
    TEST_ASSERT_EQUAL(NOTE_PENDING, p.notes[3].state);
    practice_free(&p);
}

static void test_wait_mode_accepts_slightly_early(void)
{
    const uint8_t pitches[] = {60, 62};
    make_song(pitches, NULL, 2, Q);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_FOLLOW, true);
    practice_start(&p, &s_song, &c, 0);
    play(&p, 60, 900, 400);                 // 100 ms before the first beat: fine
    TEST_ASSERT_EQUAL_UINT32(1, p.stats.hit);
    practice_free(&p);
}

static void test_clock_wrap(void)
{
    const uint8_t pitches[] = {60, 62};
    make_song(pitches, NULL, 2, Q);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_FOLLOW, false);
    uint32_t t0 = 0xFFFFFF00u;              // 256 ms before the 32-bit clock wraps
    practice_start(&p, &s_song, &c, t0);
    play(&p, 60, t0 + 1000, 400);
    play(&p, 62, t0 + 1500, 400);
    practice_tick(&p, t0 + 3000);
    TEST_ASSERT_EQUAL_UINT32(2, p.stats.hit);
    TEST_ASSERT_TRUE(practice_finished(&p));
    TEST_ASSERT_EQUAL_UINT32(3000, p.stats.elapsed_ms);
    practice_free(&p);
}

static void test_timestamp_before_start(void)
{
    // The GUI may pass a time read a few ms before practice_start: not "49 days later"
    const uint8_t pitches[] = {60, 62};
    make_song(pitches, NULL, 2, Q);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_GAME, false);
    practice_start(&p, &s_song, &c, 5000);
    practice_tick(&p, 4990);
    TEST_ASSERT_FALSE(practice_finished(&p));
    TEST_ASSERT_EQUAL_UINT32(0, p.stats.missed);
    play(&p, 60, 6000, 400);
    TEST_ASSERT_EQUAL_UINT32(1, p.stats.hit);
    practice_free(&p);
}

static void test_game_chord_miss_costs_one_life(void)
{
    song_init(&s_song);
    const uint8_t chord[] = {60, 64, 67};
    for (int i = 0; i < 3; i++) {
        song_note_t n = {.start = 0, .dur = Q, .pitch = chord[i], .vel = 80, .accidental = SONG_ACC_NONE};
        song_add_note(&s_song, &n);
    }
    song_note_t last = {.start = 4 * Q, .dur = Q, .pitch = 72, .vel = 80, .accidental = SONG_ACC_NONE};
    song_add_note(&s_song, &last);
    song_finish(&s_song);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_GAME, false);
    c.lives = 3;
    practice_start(&p, &s_song, &c, 0);
    practice_tick(&p, 1500);
    TEST_ASSERT_EQUAL_UINT32(3, p.stats.missed);
    TEST_ASSERT_EQUAL_UINT8(2, p.stats.lives);
    TEST_ASSERT_FALSE(practice_finished(&p));
    practice_free(&p);
}

static void test_finish_closes_held_notes(void)
{
    const uint8_t pitches[] = {60, 62};
    make_song(pitches, NULL, 2, Q);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_FOLLOW, false);
    practice_start(&p, &s_song, &c, 0);
    practice_note_on(&p, 60, 80, 1000);
    practice_tick(&p, 1300);
    TEST_ASSERT_EQUAL_UINT32(300, p.notes[0].held_ms);       // kept current while held
    practice_stop(&p, 1450);
    TEST_ASSERT_EQUAL(NOTE_DONE, p.notes[0].state);
    TEST_ASSERT_EQUAL_UINT32(1, p.stats.dur_checked);
    TEST_ASSERT_EQUAL_UINT32(1, p.stats.dur_good);
    practice_note_off(&p, 60, 3000);                          // after the end: no change
    TEST_ASSERT_EQUAL_UINT32(1, p.stats.dur_checked);
    TEST_ASSERT_EQUAL_UINT32(450, p.notes[0].held_ms);
    practice_free(&p);
}

static void test_unison_notes_merge(void)
{
    song_init(&s_song);
    song_note_t a = {.start = 0, .dur = Q, .pitch = 60, .vel = 80, .staff = STAFF_TREBLE, .accidental = SONG_ACC_NONE};
    song_note_t b = {.start = 0, .dur = 2 * Q, .pitch = 60, .vel = 80, .staff = STAFF_BASS, .accidental = SONG_ACC_NONE};
    song_add_note(&s_song, &a);
    song_add_note(&s_song, &b);
    song_finish(&s_song);
    TEST_ASSERT_EQUAL_UINT32(1, s_song.n_notes);
    TEST_ASSERT_EQUAL_UINT32(2 * Q, s_song.notes[0].dur);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_FOLLOW, true);
    practice_start(&p, &s_song, &c, 0);
    practice_tick(&p, 1000);
    practice_note_on(&p, 60, 80, 1100);
    TEST_ASSERT_FALSE(p.waiting);           // one press is enough
    practice_free(&p);
}

// Train patience: notes at 1000 / 1500 / 2000 ms; the second one is overdue after 1700
// (window 200), so the song stands from the next tick on
static void test_train_patience_late_hit(void)
{
    const uint8_t pitches[] = {60, 62, 64};
    make_song(pitches, NULL, 3, Q);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_TRAIN, false);
    c.patience_ticks = Q;                   // 500 ms
    practice_start(&p, &s_song, &c, 0);
    play(&p, 60, 1000, 400);
    practice_tick(&p, 1750);
    TEST_ASSERT_TRUE(p.waiting);
    TEST_ASSERT_EQUAL_INT32(720, practice_position(&p));      // 750 ms into the song
    practice_tick(&p, 1950);
    TEST_ASSERT_EQUAL_INT32(720, practice_position(&p));      // stands still
    TEST_ASSERT_EQUAL(NOTE_PENDING, p.notes[1].state);
    practice_note_on(&p, 62, 90, 2000);     // 500 ms late: a hit, counted late
    TEST_ASSERT_FALSE(p.waiting);
    TEST_ASSERT_EQUAL(NOTE_HELD, p.notes[1].state);
    TEST_ASSERT_EQUAL_INT16(500, p.notes[1].timing_ms);
    // The song goes on from where it stood: the third note is now at 2250
    TEST_ASSERT_EQUAL_INT32(720, practice_position(&p));
    practice_note_off(&p, 62, 2200);
    play(&p, 64, 2250, 400);
    TEST_ASSERT_EQUAL_INT16(0, p.notes[2].timing_ms);
    practice_tick(&p, 4000);
    TEST_ASSERT_TRUE(practice_finished(&p));
    TEST_ASSERT_EQUAL_UINT32(3, p.stats.hit);
    TEST_ASSERT_EQUAL_UINT32(0, p.stats.missed);
    TEST_ASSERT_EQUAL_UINT32(1, p.stats.late);
    TEST_ASSERT_EQUAL_UINT32(2, p.stats.on_time);
    practice_free(&p);
}

static void test_train_patience_runs_out(void)
{
    const uint8_t pitches[] = {60, 62, 64};
    make_song(pitches, NULL, 3, Q);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_TRAIN, false);
    c.patience_ticks = Q / 2;               // 250 ms
    practice_start(&p, &s_song, &c, 0);
    play(&p, 60, 1000, 400);
    practice_tick(&p, 1750);
    TEST_ASSERT_TRUE(p.waiting);
    practice_tick(&p, 1990);                // stood 240 ms
    TEST_ASSERT_TRUE(p.waiting);
    practice_tick(&p, 2010);                // 260 ms: missed, the song goes on
    TEST_ASSERT_FALSE(p.waiting);
    TEST_ASSERT_EQUAL(NOTE_MISSED, p.notes[1].state);
    practice_tick(&p, 2100);
    TEST_ASSERT_FALSE(p.waiting);           // it does not stand at the same note again
    play(&p, 64, 2260, 400);                // the third note moved by the 260 ms stood
    TEST_ASSERT_EQUAL_INT16(0, p.notes[2].timing_ms);
    practice_tick(&p, 4000);
    TEST_ASSERT_EQUAL_UINT32(2, p.stats.hit);
    TEST_ASSERT_EQUAL_UINT32(1, p.stats.missed);
    practice_free(&p);
}

static void test_train_patience_always_and_chord(void)
{
    // A two-note chord at 1500 (second beat): the song stands until both are played
    song_init(&s_song);
    const song_note_t notes[] = {
        {.start = 0, .dur = Q, .pitch = 60, .vel = 80, .staff = STAFF_TREBLE},
        {.start = Q, .dur = Q, .pitch = 64, .vel = 80, .staff = STAFF_TREBLE},
        {.start = Q, .dur = Q, .pitch = 67, .vel = 80, .staff = STAFF_TREBLE},
    };
    for (int i = 0; i < 3; i++) TEST_ASSERT_TRUE(song_add_note(&s_song, &notes[i]));
    song_finish(&s_song);
    practice_t p;
    practice_cfg_t c = cfg(PRACTICE_TRAIN, false);
    c.patience_ticks = PRACTICE_PATIENCE_ALWAYS;
    practice_start(&p, &s_song, &c, 0);
    play(&p, 60, 1000, 400);
    practice_tick(&p, 1750);
    practice_tick(&p, 60000);
    TEST_ASSERT_TRUE(p.waiting);
    TEST_ASSERT_EQUAL(NOTE_PENDING, p.notes[1].state);
    play(&p, 61, 60100, 100);               // not part of the chord: wrong, still standing
    TEST_ASSERT_EQUAL_UINT32(1, p.stats.wrong);
    TEST_ASSERT_TRUE(p.waiting);
    practice_note_on(&p, 64, 90, 60200);
    TEST_ASSERT_TRUE(p.waiting);            // half the chord
    practice_note_on(&p, 67, 90, 60250);
    TEST_ASSERT_FALSE(p.waiting);
    TEST_ASSERT_EQUAL_UINT32(3, p.stats.hit);
    TEST_ASSERT_EQUAL_UINT32(0, p.stats.missed);
    practice_free(&p);
}

static void test_ticks_to_ms_saturates(void)
{
    song_t s;
    song_init(&s);
    s.tempo_us = 60000000;                  // 1 bpm
    TEST_ASSERT_EQUAL_UINT32(UINT32_MAX, song_ticks_to_ms(&s, 1u << 30, 1.0f));
    song_free(&s);
}

void run_practice_tests(void)
{
    RUN_TEST(test_mode_names_and_defaults);
    RUN_TEST(test_timed_perfect_run);
    RUN_TEST(test_timing_early_late_and_window);
    RUN_TEST(test_wrong_key_breaks_streak);
    RUN_TEST(test_durations_short_long);
    RUN_TEST(test_fill_while_held);
    RUN_TEST(test_wait_mode_stops_and_resumes);
    RUN_TEST(test_wait_mode_chord_needs_all_notes);
    RUN_TEST(test_hands_filter);
    RUN_TEST(test_tempo_scale);
    RUN_TEST(test_game_score_combo_lives);
    RUN_TEST(test_game_combo_multiplier);
    RUN_TEST(test_set_tempo_keeps_position);
    RUN_TEST(test_game_speed_up);
    RUN_TEST(test_game_levels);
    RUN_TEST(test_game_thin_out);
    RUN_TEST(test_game_endless);
    RUN_TEST(test_pause_resume);
    RUN_TEST(test_free_mode_stats);
    RUN_TEST(test_repeated_key_and_clock);
    RUN_TEST(test_stop_early_and_lead_in);
    RUN_TEST(test_wait_mode_rejects_later_notes_while_waiting);
    RUN_TEST(test_wait_mode_accepts_slightly_early);
    RUN_TEST(test_clock_wrap);
    RUN_TEST(test_timestamp_before_start);
    RUN_TEST(test_game_chord_miss_costs_one_life);
    RUN_TEST(test_finish_closes_held_notes);
    RUN_TEST(test_unison_notes_merge);
    RUN_TEST(test_ticks_to_ms_saturates);
    RUN_TEST(test_train_patience_late_hit);
    RUN_TEST(test_train_patience_runs_out);
    RUN_TEST(test_train_patience_always_and_chord);
}
