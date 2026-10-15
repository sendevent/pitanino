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

// The key strip (three octaves from the C `low`) moved by whole octaves, as little as
// needed, so that the pitches lo..hi show (lo > hi: unchanged; wider than the strip:
// the lowest shows); 0..84
int uu_strip_follow(int low, int lo, int hi);

// The lowest and highest keys of an unshifted Keystation 49 / 61 (C2..C7): a key
// outside comes from a keyboard moved with its OCTAVE buttons
#define UU_KEYBOARD_LO 36
#define UU_KEYBOARD_HI 96
bool uu_keyboard_shifted(uint8_t pitch);

#ifdef __cplusplus
}
#endif
