// Small pure helpers of the screens (host-tested in test/host).
#pragma once

#include <stdbool.h>
#include <stddef.h>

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

#ifdef __cplusplus
}
#endif
