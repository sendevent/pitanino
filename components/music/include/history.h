// Practice history: one text line per finished run, appended to a file on the device,
// so progress can be shown per song and mode. Pure C (formatting/parsing only; the
// file handling is in main/library.c), unit-tested on the host.
//
// Line format, ';'-separated, newline-terminated:
//   seq;mode;song;accuracy;timing_ms;duration_pct;tempo_bpm;keys;elapsed_s;best_streak;score;
//   time;early;on_time;late;short;good;long;level;player;profile
// Numbers that do not apply are -1. `song` never contains ';' or newlines. `time` is
// Unix seconds (0: the clock was not set). `level` is the game level (0 easy, 1 normal,
// 2 hard; -1 other modes), `player` the name (printable ASCII without ';', may be
// empty), `profile` the device's player profile (0..7, -1 unknown). Lines from older
// firmware end after `score` (the later fields read as 0), after `long` (level -1:
// unknown, also for games; no player) or after `player` (profile -1).
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "practice.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HISTORY_SONG_LEN 40
#define HISTORY_LINE_MAX 224
#define HISTORY_NAME_LEN 17                // player name, 16 characters + NUL
#define HISTORY_MODE_BEETLES 4             // a Beetles round (after the practice modes)
#define HISTORY_MODE_COUNT   5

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
    uint32_t time;                     // Unix seconds when the run ended, 0 unknown
    uint16_t early, on_time, late;     // timed hits (practice_stats_t)
    uint16_t dur_short, dur_good, dur_long;
    int8_t level;                      // game level 0..2, Beetles level 0..15, -1 other modes
    char player[HISTORY_NAME_LEN];     // who played ("" unknown)
    int8_t profile;                    // whose run it is on this device (0..7, -1 unknown)
} history_rec_t;

// A player name as history stores it: printable ASCII without ';' (others become '_')
void history_set_player(history_rec_t *r, const char *name);

// Fill a record from a finished run
void history_from_run(history_rec_t *r, uint32_t seq, const char *song, const practice_t *p);

// Returns the line length (without the terminating NUL), 0 if it does not fit
size_t history_format(char *buf, size_t len, const history_rec_t *r);
// Parses one line (with or without the newline); false on malformed input
bool history_parse(const char *line, size_t len, history_rec_t *r);

// Medals for a best accuracy: 0 (never played / below 60%) .. 3 (95% and more)
int history_medals(int best_accuracy);

// Days since 1970-01-01 of a calendar date (proleptic Gregorian, month 1..12)
int32_t history_day_number(int year, int month, int day);
// Monday-first weekday of a day number: 0 = Monday .. 6 = Sunday
int history_weekday(int32_t day);
// Bit d (0 = Monday) set for every day of `today`'s week that has a run. `days` are
// the runs' local day numbers; days outside that week are ignored.
uint8_t history_week_mask(const int32_t *days, int n, int32_t today);

#ifdef __cplusplus
}
#endif
