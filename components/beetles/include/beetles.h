// Beetles: a note-reading trainer (pure C, host-tested). One note at a time - a beetle
// sitting on the staff (or, in "find" levels, just its name) - and the player presses
// its key. Levels go from five notes around middle C to both clefs with sharps and
// flats; each unlocks the next when played well. Notes that are missed or slow come
// back more often (also across sessions, through a small mastery table).
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BT_ROUND        20       // notes per round
#define BT_PASS_PCT     90       // right on the first try, to unlock the next level
#define BT_PASS_MS      3000     // ... and this fast (the median time a note)
#define BT_SLOW_MS      3000     // a note found later than this counts as slow
#define BT_CAP_MS       10000    // one note's time counts at most this (a daydream)
#define BT_MAX_POOL     40
#define BT_BEAT_MS      750      // note lengths: 80 beats a minute (a whole note is 3 s)

// Note lengths, in half beats (an eighth is the shortest)
#define BT_LEN_EIGHTH       1
#define BT_LEN_QUARTER      2
#define BT_LEN_HALF         4
#define BT_LEN_DOTTED_HALF  6
#define BT_LEN_WHOLE        8
// Bits of bt_level_t.lengths
#define BT_L_EIGHTH       0x01
#define BT_L_QUARTER      0x02
#define BT_L_HALF         0x04
#define BT_L_DOTTED_HALF  0x08
#define BT_L_WHOLE        0x10

typedef enum {
    BT_CLEF_TREBLE = 0,
    BT_CLEF_BASS,
    BT_CLEF_BOTH,                // treble from middle C up, bass below
} bt_clef_t;

typedef struct {
    uint8_t lo, hi;              // MIDI range of the notes asked
    uint8_t clef;                // bt_clef_t
    bool accidentals;            // black keys too (written as sharp or flat)
    bool find;                   // the name is shown, the beetle appears after the answer
    uint16_t hint_ms;            // the key glows after this long (0: never)
    uint8_t lengths;             // BT_L_* allowed: the key is held that long (0: just press)
    bool octave_ok;              // the right name in another octave isn't a slip (first levels)
} bt_level_t;

int bt_level_count(void);
const bt_level_t *bt_level(int i);

// What to show: a pitch written on a staff with an accidental (-1 flat, 0 none, 1 sharp)
typedef struct {
    uint8_t pitch;
    int8_t acc;
    uint8_t staff;               // 0 treble, 1 bass
    uint8_t len;                 // BT_LEN_* in half beats, 0 when only the key counts
} bt_note_t;

typedef struct {
    uint8_t pitch;
    uint8_t asked, first_try;    // this round
} bt_note_stat_t;

// How each note of a round went (the result shows them in order)
typedef enum {
    BT_OUT_FAST = 0,             // right the first time, quickly
    BT_OUT_SLOW,                 // right the first time, but slow (or let go too early, or
                                 // first in another octave where that is forgiven)
    BT_OUT_HELP,                 // a wrong key first, the key had to be shown (or held too long)
} bt_outcome_t;

typedef struct {
    uint8_t pitch;
    int8_t acc;
    uint8_t outcome;             // bt_outcome_t
    uint16_t ms;                 // the time to find it (capped at BT_CAP_MS)
} bt_log_t;

typedef struct {
    int level;
    uint32_t rng;
    uint8_t pool[BT_MAX_POOL];
    int n_pool;
    uint8_t *mastery;            // 128 entries 0..255 (not owned; may be NULL), updated
    uint8_t misses[BT_MAX_POOL]; // this round: how often each was missed (comes back more)
    bt_note_t cur;
    int cur_idx;                 // index into pool, -1 none yet
    bool cur_wrong;              // a wrong key was pressed for the current note
    bool cur_octave;             // ... or the right name in another octave (the key is shown)
    uint32_t shown_ms;
    int asked, right, streak, best_streak, wrong_keys;
    bt_note_t answered;          // the note just caught (the screen shows where it sits)
    // Note lengths: the right key is down and being held
    bool holding;
    uint8_t hold_pitch;
    uint32_t press_ms, reaction_ms;
    int len_good, len_short, len_long;
    bt_note_stat_t stat[BT_MAX_POOL];
    bt_log_t log[BT_ROUND];      // the notes done, in order
    int n_log;
} bt_round_t;

typedef enum {
    BT_WRONG = 0,
    BT_RIGHT,                    // and the next note is shown (unless the round is over)
    BT_OCTAVE,                   // the right note name in another octave: try again (on staff
                                 // levels past the first ones it counts as a reading slip)
    BT_HOLD,                     // the right key, on a length level: now hold it
    BT_SHORT,                    // let go too early (the next note is shown)
    BT_LONG,                     // held too long (the next note is shown)
} bt_answer_t;

// Starts a round of a level (clamped to the valid range); shows the first note
void bt_start(bt_round_t *r, int level, uint32_t seed, uint8_t *mastery, uint32_t now_ms);
bt_answer_t bt_answer(bt_round_t *r, uint8_t pitch, uint32_t now_ms);
// A key let go: on length levels this judges the held time (BT_RIGHT / SHORT / LONG),
// otherwise BT_WRONG (nothing happens)
bt_answer_t bt_release(bt_round_t *r, uint8_t pitch, uint32_t now_ms);
// Call every frame: a key held far too long is judged without waiting (BT_LONG once)
bt_answer_t bt_tick(bt_round_t *r, uint32_t now_ms);
// While holding: the time held and the time wanted, in ms (false when not holding)
bool bt_hold(const bt_round_t *r, uint32_t now_ms, uint32_t *held_ms, uint32_t *want_ms);
// The window a held time counts as right: want +- this (30 %; at least 250 ms, or
// 40 % of a short note)
uint32_t bt_len_tolerance(uint32_t want_ms);
bool bt_done(const bt_round_t *r);
// The current note really appears now (the screen showed the caught one a moment
// longer): its time, and its hint, count from here
void bt_shown(bt_round_t *r, uint32_t now_ms);
// The hint (the key glows) is due: the level's hint time has passed, or a wrong key
bool bt_hint_due(const bt_round_t *r, uint32_t now_ms);
// Back from a pause: the current note starts again (its time from now; a key being
// held for a length is let go)
void bt_resume(bt_round_t *r, uint32_t now_ms);

typedef struct {
    int pct;                     // right on the first try, 0..100
    uint32_t median_ms;          // the median time to find a note (each capped at BT_CAP_MS)
    bool passed;                 // unlocks the next level
} bt_result_t;

bt_result_t bt_result(const bt_round_t *r);

#ifdef __cplusplus
}
#endif
