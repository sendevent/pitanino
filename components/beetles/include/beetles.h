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
#define BT_PASS_MS      3000     // ... and this fast on average
#define BT_MAX_POOL     40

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
} bt_level_t;

int bt_level_count(void);
const bt_level_t *bt_level(int i);

// What to show: a pitch written on a staff with an accidental (-1 flat, 0 none, 1 sharp)
typedef struct {
    uint8_t pitch;
    int8_t acc;
    uint8_t staff;               // 0 treble, 1 bass
} bt_note_t;

typedef struct {
    uint8_t pitch;
    uint8_t asked, first_try;    // this round
} bt_note_stat_t;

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
    uint32_t shown_ms;
    int asked, right, streak, best_streak, wrong_keys;
    uint32_t time_sum_ms;        // first-try answers only
    bt_note_t answered;          // the note just caught (the screen shows where it sits)
    bt_note_stat_t stat[BT_MAX_POOL];
} bt_round_t;

typedef enum {
    BT_WRONG = 0,
    BT_RIGHT,                    // and the next note is shown (unless the round is over)
    BT_OCTAVE,                   // the right note name in another octave: try again (on staff
                                 // levels it counts as a reading slip: not first try)
} bt_answer_t;

// Starts a round of a level (clamped to the valid range); shows the first note
void bt_start(bt_round_t *r, int level, uint32_t seed, uint8_t *mastery, uint32_t now_ms);
bt_answer_t bt_answer(bt_round_t *r, uint8_t pitch, uint32_t now_ms);
bool bt_done(const bt_round_t *r);
// The current note really appears now (the screen showed the caught one a moment
// longer): its time, and its hint, count from here
void bt_shown(bt_round_t *r, uint32_t now_ms);
// The hint (the key glows) is due: the level's hint time has passed, or a wrong key
bool bt_hint_due(const bt_round_t *r, uint32_t now_ms);

typedef struct {
    int pct;                     // right on the first try, 0..100
    uint32_t avg_ms;             // of those
    bool passed;                 // unlocks the next level
} bt_result_t;

bt_result_t bt_result(const bt_round_t *r);

#ifdef __cplusplus
}
#endif
