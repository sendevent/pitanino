// Practice engine: follows a song while the player plays, matches played keys to
// written notes and collects statistics. Used by every mode:
//
//   FREE    no song; counts what is played (notes, dynamics, pace)
//   FOLLOW  the score scrolls at the song tempo (or waits for each note)
//   TRAIN   like FOLLOW; the UI shows each note filling while its key is held
//   GAME    timed, with score, combo and lives
//
// Time is passed in by the caller (milliseconds from any monotonic 32-bit clock), so
// the engine is deterministic and unit-testable. Internally everything is measured
// from practice_start ("engine clock"), so a wrapping clock is harmless.
// Pure C, no ESP-IDF dependencies.
//
// Lifecycle: practice_start() ... practice_free(). Call practice_free() before
// starting again on the same struct (practice_start does not free).
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "song.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    PRACTICE_FREE = 0,
    PRACTICE_FOLLOW,
    PRACTICE_TRAIN,
    PRACTICE_GAME,
    PRACTICE_MODE_COUNT,
} practice_mode_t;

#define PRACTICE_HAND_RIGHT  0x01      // STAFF_TREBLE notes are expected from the player
#define PRACTICE_HAND_LEFT   0x02      // STAFF_BASS notes are expected from the player
#define PRACTICE_HANDS_BOTH  0x03

#define PRACTICE_ON_TIME_MS  80        // a timed hit this close to the written start is "on time"
#define PRACTICE_PATIENCE_ALWAYS UINT32_MAX

typedef struct {
    practice_mode_t mode;
    float tempo_scale;                 // 1.0 = written tempo, 0.5 = half speed
    bool wait_for_notes;               // pause at each note until it is played (FOLLOW)
    // Timed modes (TRAIN): a note not played by the end of its window stops the song for up
    // to this long (ticks, so it follows the tempo) before it counts as missed; a key
    // pressed meanwhile is a (late) hit. 0: the song never waits; PRACTICE_PATIENCE_ALWAYS:
    // it waits until the note is played
    uint32_t patience_ticks;
    uint8_t hands;                     // PRACTICE_HAND_* mask
    uint16_t window_ms;                // timing tolerance either side of a note (timed modes)
    uint16_t lead_in_ms;               // countdown before the first beat
    uint8_t lives;                     // GAME only
    bool speed_up;                     // GAME: every PRACTICE_SPEEDUP_EVERY hits in a row, a bit faster
    // GAME levels: fewer notes to catch (the rest are skipped: they play by themselves
    // when the other hand is played along)
    uint16_t gap_ticks;                // a note starting closer than this after the last one to catch
    bool single;                       // one key at a time: the highest note of a chord
    bool endless;                      // no game over when the hearts are gone
} practice_cfg_t;

#define PRACTICE_SPEEDUP_EVERY  10     // GAME speed-up: hits in a row per step
#define PRACTICE_SPEEDUP_STEP   1.05f  // tempo factor per step
#define PRACTICE_SPEEDUP_MAX    1.30f  // at most this much faster than the tempo at the start

typedef enum {
    NOTE_PENDING = 0,                  // not reached yet / not played yet
    NOTE_HELD,                         // matched key is down right now
    NOTE_DONE,                         // played and released
    NOTE_MISSED,                       // its time passed without the key (timed modes)
    NOTE_SKIPPED,                      // belongs to the hand that is not practised
} practice_note_state_t;

typedef struct {
    uint8_t state;                     // practice_note_state_t
    int16_t timing_ms;                 // played - written start (timed modes), + = late
    uint32_t press_ms;                 // when the key went down (engine clock)
    uint32_t held_ms;                  // how long it was held (kept current while held)
} practice_note_t;

typedef struct {
    // what was expected / played
    uint32_t expected;                 // notes for the practised hands
    uint32_t hit;                      // matched to a written note
    uint32_t missed;                   // written note never played in time
    uint32_t wrong;                    // keys that matched nothing
    uint32_t keys;                     // all key presses
    // timing (timed modes only)
    uint32_t timed_hits;
    int64_t timing_sum_ms;             // signed: + late, - early
    uint64_t timing_abs_sum_ms;
    uint32_t early, on_time, late;     // timed hits by PRACTICE_ON_TIME_MS
    // durations
    uint32_t dur_checked;              // hits released (so their length is known)
    uint32_t dur_good;                 // held within tolerance of the written length
    uint32_t dur_short, dur_long;
    // flow
    uint32_t streak, best_streak;
    uint32_t elapsed_ms;
    uint8_t vel_min, vel_max;
    uint64_t vel_sum;
    // game
    uint32_t score;
    uint32_t combo;
    uint32_t speedups;                 // GAME speed-up steps taken
    uint8_t lives;
} practice_stats_t;

// Derived numbers for the summary screen and history
typedef struct {
    float accuracy_pct;                // hits / (expected + wrong)
    float timing_mean_abs_ms;          // timed modes; -1 when not applicable
    float timing_bias_ms;              // + late on average, - early
    float duration_pct;                // releases within tolerance / releases checked; -1 n/a
    float tempo_bpm;                   // pace actually played
    float notes_per_min;
    float vel_mean;
} practice_summary_t;

typedef struct {
    const song_t *song;                // NULL in FREE mode
    practice_cfg_t cfg;
    practice_note_t *notes;            // one per song note (owned)
    uint32_t start_raw;                // caller's clock at practice_start
    double ms_per_tick;                // at the configured tempo scale
    int64_t t0_ms;                     // engine time at which song tick 0 is (moves in wait mode)
    float start_scale;                 // cfg.tempo_scale at the start (speed-up limit)
    uint32_t now_ms;                   // engine clock: ms since practice_start
    bool miss_tick_valid;              // GAME: a chord missed at one moment costs one life
    uint32_t miss_tick;
    uint32_t first_pending;            // index: notes before this are resolved
    bool waiting;                      // wait mode: paused at wait_tick (timed: standing at an overdue note)
    uint32_t wait_tick;
    uint32_t frozen_pos;               // song position (ticks) while waiting
    uint32_t wait_since_ms;            // timed: when the song stopped at wait_tick
    bool waited_valid;                 // timed: the song already stood at waited_tick (once per moment)
    uint32_t waited_tick;
    bool finished;
    bool stopped;
    bool paused;
    uint32_t paused_raw;               // caller's clock when the pause began
    practice_stats_t stats;
    uint32_t held_note[128];           // index+1 of the written note a held key belongs to, 0 = none
} practice_t;

practice_cfg_t practice_default_cfg(practice_mode_t mode);
// GAME levels 0..2 (Easy, Normal, Hard): the timing window, the lives, the speed (Easy
// and Normal slow the chosen tempo down: a beginner needs time to find the key) and
// how many notes there are to catch (Easy: one key a beat, and no game over)
#define PRACTICE_GAME_LEVELS 3
void practice_game_level(practice_cfg_t *c, int level);

// Start a run. song may be NULL only for PRACTICE_FREE. Returns false on out of memory
// (the run is then empty and already finished, safe to use and to free).
bool practice_start(practice_t *p, const song_t *song, const practice_cfg_t *cfg, uint32_t now_ms);
void practice_free(practice_t *p);

void practice_note_on(practice_t *p, uint8_t pitch, uint8_t vel, uint32_t now_ms);
void practice_note_off(practice_t *p, uint8_t pitch, uint32_t now_ms);
// Change the tempo during the run: the song position stays where it is, the rest of
// the song plays at the new speed (scale like cfg.tempo_scale)
void practice_set_tempo(practice_t *p, float scale, uint32_t now_ms);
// Advance time: resolves missed notes, wait mode, end of song. Call every frame.
void practice_tick(practice_t *p, uint32_t now_ms);
// Pause: the song's clock stops (no notes are missed, nothing scrolls); keys pressed
// meanwhile are ignored. Resume continues where it stopped.
void practice_pause(practice_t *p, uint32_t now_ms);
void practice_resume(practice_t *p, uint32_t now_ms);
bool practice_paused(const practice_t *p);
// End the run early (FREE mode ends this way)
void practice_stop(practice_t *p, uint32_t now_ms);

bool practice_finished(const practice_t *p);
// Current song position in ticks (may be negative during the lead-in)
int32_t practice_position(const practice_t *p);
// Written start time of a song tick on the engine clock. While waiting (wait mode) the
// song stands still but this mapping is only updated when it resumes, so draw with
// practice_position(), not with this.
int64_t practice_tick_time_ms(const practice_t *p, uint32_t tick);
// Fill fraction for TRAIN: held time / written length (0 not played, >1 held too long)
float practice_fill(const practice_t *p, uint32_t note_index);
// Held length so far (held note) or in the end (released): -1 too short (or not
// played), 0 right, 1 too long. For a held note 0 means "you can let go now".
int practice_length_verdict(const practice_t *p, uint32_t note_index);

practice_summary_t practice_summarize(const practice_t *p);
const char *practice_mode_name(practice_mode_t m);

#ifdef __cplusplus
}
#endif
