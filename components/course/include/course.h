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
} cs_kind_t;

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
    const uint8_t *seq;     // CS_SEQ / CS_LIT_SEQ: MIDI notes, 0-terminated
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
} cs_verdict_t;

#define CS_SEQ_MAX 16

typedef struct {
    int lesson, step;
    int done;                       // right answers in this task so far
    uint32_t rng;
    uint8_t asked;                  // CS_NAME: the pitch class asked now
    uint8_t ear_lo, ear_hi;         // CS_EAR: the two notes; ear_first_high: the higher first
    bool ear_first_high;
    uint8_t octaves;                // CS_EVERY: the octaves found (bit per octave)
    int seq_pos;                    // CS_SEQ: notes played right in this run
    uint32_t seq_ms[CS_SEQ_MAX];
    int wrong;                      // wrong answers in this lesson
    uint32_t task_ms;               // when this task (or its current question) began
} cs_run_t;

void cs_start(cs_run_t *r, int lesson, uint32_t seed, uint32_t now);
const cs_step_t *cs_step(const cs_run_t *r);
// A page (or a note met): on to the next step (CS_STEP_DONE / CS_LESSON_DONE); a task: ignored
cs_verdict_t cs_next(cs_run_t *r, uint32_t now);
// A key pressed (MIDI, the keyboard's shift undone)
cs_verdict_t cs_key(cs_run_t *r, uint8_t pitch, uint32_t now);
// CS_EAR: the answer (true: the second note is higher)
cs_verdict_t cs_answer(cs_run_t *r, bool higher, uint32_t now);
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
