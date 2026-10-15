// Practice history: one text line per finished run, appended to a file on the device,
// so progress can be shown per song and mode. Pure C (formatting/parsing only; the
// file handling is in main/library.c), unit-tested on the host.
//
// Line format, ';'-separated, newline-terminated:
//   seq;mode;song;accuracy;timing_ms;duration_pct;tempo_bpm;keys;elapsed_s;best_streak;score
// Numbers that do not apply are -1. `song` never contains ';' or newlines.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "practice.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HISTORY_SONG_LEN 40
#define HISTORY_LINE_MAX 160

typedef struct {
    uint32_t seq;                      // run number on this device
    uint8_t mode;                      // practice_mode_t
    char song[HISTORY_SONG_LEN];       // song file name ("" in free play)
    int16_t accuracy;                  // percent, -1 n/a
    int16_t timing_ms;                 // mean absolute timing error, -1 n/a
    int16_t duration_pct;              // -1 n/a
    int16_t tempo_bpm;                 // -1 n/a
    uint32_t keys;
    uint32_t elapsed_s;
    uint32_t best_streak;
    uint32_t score;
} history_rec_t;

// Fill a record from a finished run
void history_from_run(history_rec_t *r, uint32_t seq, const char *song, const practice_t *p);

// Returns the line length (without the terminating NUL), 0 if it does not fit
size_t history_format(char *buf, size_t len, const history_rec_t *r);
// Parses one line (with or without the newline); false on malformed input
bool history_parse(const char *line, size_t len, history_rec_t *r);

#ifdef __cplusplus
}
#endif
