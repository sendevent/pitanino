// Small pure helpers of the screens (host-tested in test/host).
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "song.h"

#ifdef __cplusplus
extern "C" {
#endif

// A name as typed with the piano keys ("  ANNA  MARIA "): leading and trailing spaces
// off, inner spaces once, each word capitalised ("Anna Maria")
void uu_name_tidy(const char *in, char *out, size_t len);

// A stored name shown for typing with the keys: letters in capitals, spaces kept,
// anything the keys can't type (digits, '-', accents) left out
void uu_name_for_keys(const char *in, char *out, size_t len);

// A stepper value moved by dir steps within [lo, hi]. Going up past hi wraps to lo
// (and down past lo to hi): with only "next" (the BOOT button) every value is reachable.
int uu_step_wrap(int value, int dir, int step, int lo, int hi);

// Whole pixels of a song tick at px_per_beat: floor, also for negative ticks (the
// lead-in), in integers (the ESP32-S3 has no double-precision FPU)
int64_t uu_tick_px(int64_t tick, int px_per_beat);
// Index of the first note starting at or after tick (notes are sorted by start)
uint32_t uu_first_note(const song_t *s, int64_t tick);
// The longest note of a song
uint32_t uu_longest_note(const song_t *s);

// The keyboard: 49 keys from a C (a Keystation 49 sends C2..C6 until its OCTAVE
// buttons shift every key; it doesn't report that)
#define UU_KEYS         49
#define UU_KEYBOARD_LO  36
// Its lowest key (a C) as known after a key `pitch` arrived: moved by whole octaves,
// as little as needed, when the key lies outside (the keyboard was shifted); 0..72
int uu_keyboard_follow(int low, int pitch);

// The offset (semitones) that undoes the keyboard's shift, from its leftmost white key
// as it arrived (raw); INT_MIN when that is no C (another key: ask again)
int uu_start_offset(int raw);
// The offset after a key arrived as `pitch` (with the offset applied): one beyond the
// unshifted keyboard means the shift was changed meanwhile; the offset follows it by
// whole octaves, as little as needed
int uu_offset_follow(int offset, int pitch);

// The volume knob as a variable resistor (one end of its track broke off, 2026-11-04):
// GPIO 4's internal pull-up to 3V3, the track from the pin to GND, 1 uF across it. The pin
// reads V = 3V3 * R / (R + Rpull), so R / Rpull = V / (3V3 - V): divided by its value at
// the top of travel (learned) it is the knob's position, whatever the pull-up's exact value.
#define UU_POT_TOP_MIN  0.5f    // the plausible ratio at the top: a 47k track over a 30k..90k pull-up
#define UU_POT_TOP_MAX  2.0f
// R / Rpull of a reading in mV; -1 when the pin reads near 3V3 (the wiper lifted: no track)
float uu_pot_ratio(int mv, int vdd_mv);
// The position 0..1 from a ratio and the top; reversed: the track's end on GND is the
// clockwise one (the knob turned clockwise lowers R)
float uu_pot_pos(float ratio, float top, bool reversed);
// The top after a ratio: it rises to any plausible ratio beyond it, never falls
float uu_pot_learn(float top, float ratio);

// The knob held still against what is left of the supply's effect after audio_out's minimum
// (the reading jumped by up to 15 % while playing, 2026-11-13): at rest the output stays put; a reading at least
// UU_KNOB_WAKE away for UU_KNOB_CONFIRM reads in a row is a turn, and the output then follows
// the knob until it has stayed within UU_KNOB_STILL for UU_KNOB_IDLE reads
#define UU_KNOB_WAKE     0.04f
#define UU_KNOB_CONFIRM  8
#define UU_KNOB_STILL    0.015f
#define UU_KNOB_IDLE     40
typedef struct {
    float out;          // the held position; < 0 before the first read
    float ref;          // while following: where the knob last moved
    int beyond;         // at rest: reads in a row past UU_KNOB_WAKE
    int still;          // while following: reads in a row near ref
    bool following;
} uu_knob_t;
void uu_knob_init(uu_knob_t *k);
// The held position after a reading pos (0..1)
float uu_knob_step(uu_knob_t *k, float pos);

#ifdef __cplusplus
}
#endif
