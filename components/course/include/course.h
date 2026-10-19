// The course: piano from the very beginning, in short lessons. Each lesson is a few
// explanation pages (the keys they speak of lit on the key strip) and tasks checked on
// the keyboard. Pure C (host-tested); the screen is main/gui/scr_course.c.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "i18n.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    CS_PAGE = 0,            // an explanation; any key or a tap goes on
    CS_GROUP,               // press a black key from a group of `arg` (2 or 3)
    CS_NAME,                // press the key named as asked (any octave), one of `pcs`
    CS_EVERY,               // press the key named `arg` (a pitch class) in `count` octaves
    CS_KEY,                 // press exactly the key `arg` (MIDI)
    CS_EAR,                 // two notes sound: is the second higher or lower?
    CS_SEQ,                 // play `seq` in order (exact keys); `arg` 1: steadily too
    CS_MEET,                // a note met: the key `arg` (MIDI) lit, its other octaves and its
                            // sharp / flat (the black keys beside it); that note (any octave)
                            // or a tap goes on
    CS_BEAT,                // ticks sound (CS_BEAT_MS apart): any key on `count` ticks in a row
    CS_HOLD,                // any key held `arg` beats (it ticks while held), `count` times
    CS_BEETLES,             // pass Beetles level `arg` (0-based): the screen hands over to it
    CS_SONG,                // play the built-in `song` in practice mode `arg` (1 Follow, 2 Train)
                            // with at least `count` % right
    CS_DETACH,              // play `seq`'s names in order (any octave), each key let go before
                            // the next is pressed (else the run starts over), `count` runs
    CS_EVEN,                // press the name `arg` (a pitch class) `count` times, all about
                            // as loud (velocities within CS_EVEN_BAND)
    CS_RHYTHM,              // tap `pattern` with the ticks: a bar to listen, then `count` clean
                            // passes of it in a row (see CS_SLOT_MS); "right|left": two hands,
                            // split at middle C
    CS_HELD,                // hold the key `arg` (MIDI) down and play `seq` over it (exact
                            // keys), `count` runs; letting it go starts the run over
    CS_CHORD,               // `seq`: chords (exact keys) apart by CS_CHORD_SEP, each with its
                            // keys within CS_CHORD_MS, all keys up before the next; `count`
                            // times through
} cs_kind_t;

// A page's picture (main/gui/scr_course.c draws them): a staff with the step's `seq`
// as notes, named under them
typedef enum {
    CS_PIC_NONE = 0,
    CS_PIC_STAFF,           // five lines, no clef: notes on the lines and in the spaces
    CS_PIC_TREBLE,          // the treble clef
    CS_PIC_BASS,            // the bass clef
    CS_PIC_LENGTHS,         // whole, half, quarter: their beats
    CS_PIC_ACC,             // a sharp and a flat on the treble staff (C#, Db: one key)
    CS_PIC_SIT,             // a child at the keyboard from the side: elbows level with the keys
    CS_PIC_HAND,            // a hand from the side: round fingers, the wrist level
    CS_PIC_RHYTHM,          // `pattern` as notes and rests (quarters, eighths, dotted)
    CS_PIC_FINGERS,         // `seq`'s keys on a little keyboard, `fingers` over them
    CS_PIC_KEY,             // the treble staff in the key `key_fifths` (its signature), `seq` on it
    CS_PIC_CHORDS,          // the treble staff, `seq`'s chords stacked
} cs_pic_t;

#define CS_BEAT_MS      750     // 80 beats a minute (as Beetles' lengths)
#define CS_BEAT_LEAD_MS 1200    // the ticks start this long after the task
#define CS_BEAT_TOL_MS  180     // a tap this close to a tick is on it
#define CS_EVEN_BAND    24      // CS_EVEN: the loudest and softest press this close (MIDI velocity)
#define CS_EVEN_MIN     12      // ... and none softer than this (a key barely touched)
#define CS_SLOT_MS      (CS_BEAT_MS / 2)    // CS_RHYTHM: a pattern slot is an eighth
#define CS_RH_TOL_MS    150     // ... a tap this close to its slot is on it (slots don't overlap)
#define CS_RH_LANES     2
#define CS_CHORD_MS     250     // CS_CHORD: a chord's keys this close together
#define CS_CHORD_SEP    0x80    // between the chords of a CS_CHORD's `seq`
#define CS_CHORD_MAX    8       // keys in a chord

// Which keys a page lights up
typedef enum {
    CS_LIT_NONE = 0,
    CS_LIT_BLACK,           // all black keys
    CS_LIT_GROUP2,          // the black keys in groups of two
    CS_LIT_GROUP3,          // ... of three
    CS_LIT_PCS,             // every key of the pitch classes in `pcs`
    CS_LIT_SEQ,             // the keys of `seq`
    CS_LIT_KEY,             // the key `arg`
    CS_LIT_MEET,            // a note met (CS_MEET): see cs_lit_keys
} cs_lit_t;

// cs_lit_keys' values: a lit key is CS_LIT_MAIN, but a note met also lights its other
// octaves (fainter) and its sharp / flat beside it
#define CS_LIT_MAIN     1
#define CS_LIT_TWIN     2
#define CS_LIT_VARIANT  3

typedef struct {
    uint8_t kind;           // cs_kind_t
    uint8_t lit;            // cs_lit_t (pages; tasks light what they ask while a hint is due)
    i18n_str_t text;        // the page, or the task's instruction ({C}... = note names)
    uint16_t pcs;           // pitch classes (bit 0 = C)
    uint8_t arg;
    uint8_t count;          // tasks: right answers needed
    const uint8_t *seq;     // CS_SEQ / CS_LIT_SEQ / pictures: MIDI notes, 0-terminated
    uint8_t pic;            // cs_pic_t (pages)
    const char *song;       // CS_SONG: the built-in song's file name
    bool blind;             // a task found by feel: no key strip, no hints (eyes on the screen)
    // (phase 3; zero in the steps before it)
    const char *pattern;    // CS_RHYTHM / CS_PIC_RHYTHM: one character an eighth: 'x' a note
                            // starts (tapped), '-' it goes on, 'r' a rest (no key); "right|left"
    int8_t key_fifths;      // CS_PIC_KEY: the key signature (1 G major, -1 F major)
    const uint8_t *fingers; // CS_PIC_FINGERS: a finger number per note of `seq`
} cs_step_t;

typedef struct {
    i18n_str_t title;
    const cs_step_t *steps;
    uint8_t n_steps;
    bool exact_keys;        // asks for exact keys (middle C...): the keyboard's octave shift must be known
} cs_lesson_t;

int cs_lesson_count(void);
const cs_lesson_t *cs_lesson(int i);     // clamped

// --------------------------------------------------------------------------- a lesson

typedef enum {
    CS_IGNORED = 0,         // not a task now (a page), or not a key that counts
    CS_RIGHT,               // counts towards the task
    CS_WRONG,               // the wrong key (or answer)
    CS_UNEVEN,              // the right keys, but not steadily: that run starts over
    CS_STEP_DONE,           // the task is done: the next step is shown
    CS_LESSON_DONE,         // ... and it was the last one
    CS_SHORT,               // CS_HOLD: let go too early
    CS_LONG,                // ... held too long
    CS_SMUDGE,              // CS_DETACH: a key pressed while the last one was still down
    CS_UNEVEN_LOUD,         // CS_EVEN: the presses were not about as loud: that run starts over
    CS_MISSED,              // CS_RHYTHM: a note not tapped (that pass doesn't count)
    CS_ON_REST,             // ... a key pressed in a rest
    CS_LET_GO,              // CS_HELD: the held key let go (or not down yet): the run starts over
    CS_SPREAD,              // CS_CHORD: the keys not together
} cs_verdict_t;

#define CS_SEQ_MAX 16

typedef struct {
    int lesson, step;
    int done;                       // right answers in this task so far
    uint32_t rng;
    uint8_t asked;                  // CS_NAME: the pitch class asked now
    bool asked_flat;                // ... a black key named as a flat (else a sharp)
    uint8_t ear_lo, ear_hi;         // CS_EAR: the two notes; ear_first_high: the higher first
    bool ear_first_high;
    uint8_t octaves;                // CS_EVERY: the octaves found (bit per octave)
    int seq_pos;                    // CS_SEQ: notes played right in this run
    uint32_t seq_ms[CS_SEQ_MAX];
    int wrong;                      // wrong answers in this lesson
    uint32_t task_ms;               // when this task (or its current question) began
    uint32_t beat_t0;               // CS_BEAT: the first tick
    int last_beat;                  // ... the tick tapped last (-1 none)
    bool holding;                   // CS_HOLD: a key is down
    uint8_t hold_pitch;
    uint32_t hold_ms;               // ... since
    uint8_t detach_down;            // CS_DETACH: the key still down (0 none)
    uint8_t vel[CS_SEQ_MAX];        // CS_EVEN: this run's velocities
    int n_down;                     // keys down now (any task)
    // CS_RHYTHM: per lane, the first slot not judged yet and the slot tapped last
    // (slots counted from cs_rhythm_t0); the passes judged; this pass without a slip
    int rh_next[CS_RH_LANES], rh_hit[CS_RH_LANES];
    int rh_pass;
    bool rh_clean;
    // CS_CHORD: the chord asked (index in `seq`), its keys down so far (bits), since when;
    // waiting for all keys up after a chord
    int chord_idx;
    uint8_t chord_got;
    uint32_t chord_t0;
    bool chord_wait;
} cs_run_t;

void cs_start(cs_run_t *r, int lesson, uint32_t seed, uint32_t now);
// The same, from a later step (tests, the screens' renderer)
void cs_start_at(cs_run_t *r, int lesson, int step, uint32_t seed, uint32_t now);
const cs_step_t *cs_step(const cs_run_t *r);
// A page (or a note met): on to the next step (CS_STEP_DONE / CS_LESSON_DONE); a task: ignored
cs_verdict_t cs_next(cs_run_t *r, uint32_t now);
// A key pressed (MIDI, the keyboard's shift undone); cs_key: at a middling velocity
cs_verdict_t cs_key(cs_run_t *r, uint8_t pitch, uint32_t now);
cs_verdict_t cs_key_vel(cs_run_t *r, uint8_t pitch, uint8_t velocity, uint32_t now);
// CS_EAR: the answer (true: the second note is higher)
cs_verdict_t cs_answer(cs_run_t *r, bool higher, uint32_t now);
// A key let go (CS_HOLD judges the time held: CS_RIGHT / STEP_DONE..., CS_SHORT, CS_LONG)
cs_verdict_t cs_release(cs_run_t *r, uint8_t pitch, uint32_t now);
// Every frame: a key held far too long is judged without waiting (CS_LONG once)
cs_verdict_t cs_tick(cs_run_t *r, uint32_t now);
// CS_HOLD: the time wanted, and the window either side that counts as right
uint32_t cs_hold_want_ms(const cs_run_t *r);
uint32_t cs_hold_tolerance(uint32_t want_ms);
// CS_BEAT: the tick sounding now (-1 before the first)
int cs_beat_index(const cs_run_t *r, uint32_t now);

// CS_RHYTHM: the ticks start at beat_t0; the first bar (CS_RH_LEAD_BEATS) is played to
// listen to, the taps count from cs_rhythm_t0. The pattern's lanes and their length
#define CS_RH_LEAD_BEATS 4
uint32_t cs_rhythm_t0(const cs_run_t *r);
int cs_rhythm_lanes(const cs_step_t *s, const char *lane[CS_RH_LANES], int len[CS_RH_LANES]);
// The slot (counted from cs_rhythm_t0) sounding now: -1 while listening
int cs_rhythm_slot(const cs_run_t *r, uint32_t now);
// CS_CHORD: the keys of chord `idx` of the step (n), and how many chords it has
int cs_chord_keys(const cs_step_t *s, int idx, uint8_t keys[CS_CHORD_MAX]);
int cs_chord_count(const cs_step_t *s);
// CS_BEETLES / CS_SONG came back: how it went there (`passed`: Beetles' own rule; a
// song needs the step's %)
cs_verdict_t cs_result(cs_run_t *r, int pct, bool passed, uint32_t now);
// CS_EAR: the two notes to play, in order
void cs_ear_notes(const cs_run_t *r, uint8_t *first, uint8_t *second);

// The keys to light (1 = lit, by MIDI note) for this step: a page's keys; a task's
// answer once `hint` is set (after a while, or a wrong key)
void cs_lit_keys(const cs_run_t *r, bool hint, uint8_t lit[128]);

// A note's sharp and flat: the black keys just right and left of a white key (-1: a
// white key there)
void cs_variants(int pitch, int *flat, int *sharp);

// The black keys' groups: 2 or 3 for a black key's pitch class, 0 for a white one
int cs_group_of(int pitch);

#ifdef __cplusplus
}
#endif
