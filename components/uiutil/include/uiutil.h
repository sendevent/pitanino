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

#ifdef __cplusplus
}
#endif
