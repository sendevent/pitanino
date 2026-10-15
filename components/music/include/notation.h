// Notation helpers for drawing a song on a staff: where a pitch sits, which
// accidental to print, ledger lines, and which note value (whole, half, ...) a
// duration is. Pure C, unit-tested on the host; the drawing itself is in main/gui.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "song.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ACC_NONE = 0,
    ACC_SHARP,
    ACC_FLAT,
    ACC_NATURAL,
    ACC_DOUBLE_SHARP,
    ACC_DOUBLE_FLAT,
} notation_acc_t;

typedef enum {
    VALUE_WHOLE = 0,
    VALUE_HALF,
    VALUE_QUARTER,
    VALUE_EIGHTH,
    VALUE_SIXTEENTH,
} notation_value_t;

typedef struct {
    int8_t step;                 // staff position in half-spaces above the bottom line (0 = bottom line,
                                 // 1 = first space, 8 = top line, negative = below)
    uint8_t acc;                 // notation_acc_t to print before the note
    int8_t ledger_below;         // ledger lines needed below the staff
    int8_t ledger_above;         // ...and above
} notation_pos_t;

typedef struct {
    uint8_t value;               // notation_value_t
    bool dotted;
} notation_len_t;

// Accidentals already printed in the current bar, per staff position (letter+octave)
#define NOTATION_POSITIONS 80
typedef struct {
    int8_t alt[NOTATION_POSITIONS];
    uint8_t set[NOTATION_POSITIONS];
} notation_bar_t;

void notation_bar_reset(notation_bar_t *bar);

// Where `pitch` goes on the given staff in the given key. The spelling follows the
// written accidental when the parser kept one, then the key signature (an E in F#
// major is E#), otherwise sharps for sharp keys and C, flats for flat keys.
// With a bar state, an accidental is printed only when it differs from what already
// applies in this bar (and the bar state is updated); call notation_bar_reset at
// every bar line. bar may be NULL: then only the key signature counts.
notation_pos_t notation_place_bar(uint8_t pitch, uint8_t staff, int8_t key_fifths, int8_t written_acc,
                                  notation_bar_t *bar);
notation_pos_t notation_place(uint8_t pitch, uint8_t staff, int8_t key_fifths, int8_t written_acc);

// Closest printable note value for a duration in ticks (SONG_PPQ per quarter)
notation_len_t notation_length(uint32_t ticks);

// True when the key signature has a sharp (fifths > 0) or flat (< 0) on this letter
// (0 = C ... 6 = B)
bool notation_key_has(int8_t key_fifths, uint8_t letter);

// Positions (half-spaces above the bottom line) of the key signature accidentals,
// in printing order; returns how many (0..7). Sharps if fifths > 0, flats if < 0.
int notation_key_signature(int8_t key_fifths, uint8_t staff, int8_t *steps_out);

// Stems and beams for drawing a song: eighths and sixteenths that follow each other
// within one beat on the same staff are beamed (horizontal beam); chords are not.
#define NOTATION_NO_BEAM 0xFFFFFFFFu
typedef struct {
    int8_t step;                 // head position (notation_place)
    uint8_t staff;               // 0 upper, 1 lower staff (lower only with two_staves)
    bool up;                     // stem up (on the right of the head)
    int8_t end_step;             // where the stem ends (half-spaces, like step)
    uint32_t beam_next;          // index of the next note in the beam group, or NOTATION_NO_BEAM
    bool beamed;                 // part of a beam group (no flags)
} notation_stem_t;

// out: one per song note. two_staves: bass-staff notes go on the lower staff.
void notation_stems(const song_t *s, bool two_staves, notation_stem_t *out);

// Note name for display, e.g. "C4", "F#5", "Bb3" (spelled like notation_place);
// out_len >= 6 always fits
void notation_name(uint8_t pitch, int8_t key_fifths, char *out, int out_len);

#ifdef __cplusplus
}
#endif
