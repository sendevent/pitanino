// Song model shared by the parsers (ABC, MIDI), the practice engine and the UI.
//
// Pure C, no ESP-IDF dependencies, so it also builds on the host for unit tests.
// A song is a flat list of notes sorted by start time (then pitch), with one tempo,
// one time signature and one key signature for the whole piece.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SONG_PPQ          480      // ticks per quarter note used by every song
#define SONG_TITLE_LEN    48
#define SONG_MAX_NOTES    4096

typedef enum {
    STAFF_TREBLE = 0,              // right hand
    STAFF_BASS = 1,                // left hand
} song_staff_t;

typedef struct {
    uint32_t start;                // ticks from the beginning
    uint32_t dur;                  // ticks; tied notes are already merged into one
    uint8_t pitch;                 // MIDI note number
    uint8_t vel;                   // 1..127 (parsers use 80 when the source has none)
    uint8_t staff;                 // song_staff_t
    int8_t accidental;             // as written: -2..2 (bb, b, natural=0 only if shown, #, x);
                                   // SONG_ACC_NONE when not written (implied by key)
} song_note_t;

#define SONG_ACC_NONE     ((int8_t)-128)

typedef struct {
    char title[SONG_TITLE_LEN];
    uint32_t tempo_us;             // microseconds per quarter note (500000 = 120 bpm)
    uint8_t ts_num, ts_den;        // time signature, e.g. 3/4
    int8_t key_fifths;             // -7..7: flats < 0 < sharps
    bool key_minor;
    uint32_t length;               // ticks, end of the last note or bar
    uint32_t bar_offset;           // tick of the first bar line when the song starts with a
                                   // short (pickup) bar, else 0: bars are counted from it
    uint32_t n_notes;
    song_note_t *notes;            // sorted by (start, pitch); owned by the song
    uint32_t cap_notes;            // allocated capacity of notes
} song_t;

typedef enum {
    SONG_OK = 0,
    SONG_ERR_NOMEM,
    SONG_ERR_FORMAT,               // not this format / unreadable header
    SONG_ERR_UNSUPPORTED,          // valid file, but uses something we can't play
    SONG_ERR_TOO_BIG,
    SONG_ERR_EMPTY,                // parsed fine, but no notes
} song_err_t;

typedef struct {
    song_err_t code;
    int line;                      // 1-based source line for text formats, 0 if n/a
    char msg[80];
} song_status_t;

void song_init(song_t *s);
void song_free(song_t *s);
// Append a note; returns false when out of memory or SONG_MAX_NOTES is reached
bool song_add_note(song_t *s, const song_note_t *n);
// Sort notes by (start, pitch) and recompute length; call after parsing
void song_finish(song_t *s);

// Format detection and parsing (song_parse picks the parser by content)
song_err_t song_parse_abc(const char *text, size_t len, song_t *out, song_status_t *st);
song_err_t song_parse_midi(const uint8_t *data, size_t len, song_t *out, song_status_t *st);
song_err_t song_parse(const uint8_t *data, size_t len, song_t *out, song_status_t *st);

// Helpers
uint32_t song_ticks_per_bar(const song_t *s);
// Bars counted from the first bar line (bar_offset): a pickup is bar 0 of its own,
// then 1, 2, ... Without a pickup the first bar is 0.
uint32_t song_bar_index(const song_t *s, uint32_t tick);
// Tick where bar k starts (with a pickup: bar 0 at 0, bar 1 at bar_offset, ...)
uint32_t song_bar_start(const song_t *s, uint32_t k);
// Ticks to add to a song tick so that bars (and beats) fall on multiples of the bar
// length: bar lines are where (tick + shift) % bar == 0
uint32_t song_bar_shift(const song_t *s);
uint32_t song_ticks_to_ms(const song_t *s, uint32_t ticks, float tempo_scale);
float song_bpm(const song_t *s);
// Beats per minute counted in the meter's own beat (3/8: eighths, 2/2: halves): what the
// metronome clicks and the play screen shows
float song_beat_bpm(const song_t *s);
// Rough difficulty for the song list: 1 easy .. 3 hard (range, hands, rhythm, length, tempo)
int song_level(const song_t *s);
const char *song_err_name(song_err_t e);

#ifdef __cplusplus
}
#endif
