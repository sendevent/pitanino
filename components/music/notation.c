// Notation helpers (see notation.h).

#include <stdio.h>
#include <string.h>

#include "notation.h"

// Pitch class -> (letter 0..6 = C..B, alteration) for sharp and flat spellings
static const uint8_t s_sharp_letter[12] = {0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6};
static const int8_t s_sharp_alt[12] = {0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0};
static const uint8_t s_flat_letter[12] = {0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6};
static const int8_t s_flat_alt[12] = {0, -1, 0, -1, 0, 0, -1, 0, -1, 0, -1, 0};
static const uint8_t s_letter_pc[7] = {0, 2, 4, 5, 7, 9, 11};
static const char s_letter_name[7] = {'C', 'D', 'E', 'F', 'G', 'A', 'B'};

// Order in which sharps / flats enter a key signature (letters)
static const uint8_t s_sharp_order[7] = {3, 0, 4, 1, 5, 2, 6};   // F C G D A E B
static const uint8_t s_flat_order[7] = {6, 2, 5, 1, 4, 0, 3};    // B E A D G C F

bool notation_key_has(int8_t key_fifths, uint8_t letter)
{
    int n = key_fifths < 0 ? -key_fifths : key_fifths;
    if (n > 7) n = 7;
    const uint8_t *order = key_fifths >= 0 ? s_sharp_order : s_flat_order;
    for (int i = 0; i < n; i++) {
        if (order[i] == letter) return true;
    }
    return false;
}

// Spell a pitch: letter, octave (scientific, C4 = 60) and alteration -2..2
static void spell(uint8_t pitch, int8_t key_fifths, int8_t written_acc, int *letter, int *octave, int *alt)
{
    int pc = pitch % 12;
    int oct = pitch / 12 - 1;

    // 1. The written accidental names the letter
    if (written_acc != SONG_ACC_NONE && written_acc >= -2 && written_acc <= 2) {
        int base = pc - written_acc;           // pitch class of the plain letter
        int o = oct;
        while (base < 0) {
            base += 12;
            o--;
        }
        while (base >= 12) {
            base -= 12;
            o++;
        }
        for (int l = 0; l < 7; l++) {
            if (s_letter_pc[l] == base) {
                *letter = l;
                *octave = o;
                *alt = written_acc;
                return;
            }
        }
    }

    // 2. A letter the key signature alters onto this pitch (E# in F# major, Cb in Gb)
    int key_alt = key_fifths > 0 ? 1 : -1;
    for (int l = 0; l < 7; l++) {
        if (!notation_key_has(key_fifths, (uint8_t)l)) continue;
        int raw = s_letter_pc[l] + key_alt;    // may be -1 (Cb) or 12 (B#)
        if (((raw % 12) + 12) % 12 != pc) continue;
        *letter = l;
        *alt = key_alt;
        // B# belongs to the octave below (B#3 = C4), Cb to the one above (Cb5 = B4)
        *octave = raw >= 12 ? oct - 1 : raw < 0 ? oct + 1 : oct;
        return;
    }

    // 3. Plain spelling by key direction
    if (key_fifths < 0) {
        *letter = s_flat_letter[pc];
        *alt = s_flat_alt[pc];
    } else {
        *letter = s_sharp_letter[pc];
        *alt = s_sharp_alt[pc];
    }
    *octave = oct;
}

void notation_bar_reset(notation_bar_t *bar)
{
    memset(bar, 0, sizeof(*bar));
}

notation_pos_t notation_place_bar(uint8_t pitch, uint8_t staff, int8_t key_fifths, int8_t written_acc,
                                  notation_bar_t *bar)
{
    int letter, octave, alt;
    spell(pitch, key_fifths, written_acc, &letter, &octave, &alt);

    // Diatonic index: C0 = 0, D0 = 1, ...; bottom line is E4 (treble) or G2 (bass)
    int diatonic = octave * 7 + letter;
    int bottom = staff == STAFF_BASS ? 2 * 7 + 4 : 4 * 7 + 2;
    int step = diatonic - bottom;
    if (step < -60) step = -60;
    if (step > 60) step = 60;

    notation_pos_t p = {.step = (int8_t)step, .acc = ACC_NONE};
    // What already applies to this letter here: an earlier accidental in the bar,
    // otherwise the key signature
    int applies = notation_key_has(key_fifths, (uint8_t)letter) ? (key_fifths > 0 ? 1 : -1) : 0;
    bool tracked = bar && diatonic >= 0 && diatonic < NOTATION_POSITIONS;
    if (tracked && bar->set[diatonic]) applies = bar->alt[diatonic];
    if (alt != applies) {
        p.acc = alt == 2 ? ACC_DOUBLE_SHARP : alt == 1 ? ACC_SHARP : alt == -1 ? ACC_FLAT :
                alt == -2 ? ACC_DOUBLE_FLAT : ACC_NATURAL;
    }
    if (tracked) {
        bar->set[diatonic] = 1;
        bar->alt[diatonic] = (int8_t)alt;
    }
    if (step < -1) p.ledger_below = (int8_t)((-step) / 2);
    if (step > 9) p.ledger_above = (int8_t)((step - 8) / 2);
    return p;
}

notation_pos_t notation_place(uint8_t pitch, uint8_t staff, int8_t key_fifths, int8_t written_acc)
{
    return notation_place_bar(pitch, staff, key_fifths, written_acc, NULL);
}

notation_len_t notation_length(uint32_t ticks)
{
    // Candidate lengths, longest first: plain and dotted
    static const struct { uint32_t ticks; uint8_t value; bool dotted; } table[] = {
        {SONG_PPQ * 6, VALUE_WHOLE, true},
        {SONG_PPQ * 4, VALUE_WHOLE, false},
        {SONG_PPQ * 3, VALUE_HALF, true},
        {SONG_PPQ * 2, VALUE_HALF, false},
        {SONG_PPQ * 3 / 2, VALUE_QUARTER, true},
        {SONG_PPQ, VALUE_QUARTER, false},
        {SONG_PPQ * 3 / 4, VALUE_EIGHTH, true},
        {SONG_PPQ / 2, VALUE_EIGHTH, false},
        {SONG_PPQ * 3 / 8, VALUE_SIXTEENTH, true},
        {SONG_PPQ / 4, VALUE_SIXTEENTH, false},
    };
    if (ticks == 0) {                     // degenerate: draw the shortest value
        notation_len_t z = {.value = VALUE_SIXTEENTH, .dotted = false};
        return z;
    }
    // Triplets are written as the plain value they are 2/3 of (a triplet eighth is an
    // eighth with a 3 over the group), not as the nearest dotted value
    if (ticks > 0 && (ticks * 3) % 2 == 0) {
        uint32_t plain = ticks * 3 / 2;
        for (int i = 0; i < (int)(sizeof(table) / sizeof(table[0])); i++) {
            if (!table[i].dotted && table[i].ticks == plain) {
                notation_len_t t = {.value = table[i].value, .dotted = false};
                return t;
            }
        }
    }
    // Otherwise the nearest by ratio
    int best = 0;
    double best_err = 1e9;
    for (int i = 0; i < (int)(sizeof(table) / sizeof(table[0])); i++) {
        double r = ticks > 0 ? (double)ticks / table[i].ticks : 0.0;
        double err = r > 1.0 ? r - 1.0 : (r > 0 ? 1.0 / r - 1.0 : 1e9);
        if (err < best_err - 1e-9) {
            best_err = err;
            best = i;
        }
    }
    notation_len_t l = {.value = table[best].value, .dotted = table[best].dotted};
    return l;
}

int notation_key_signature(int8_t key_fifths, uint8_t staff, int8_t *steps_out)
{
    // Standard positions on the treble staff (half-spaces above the bottom line E4)
    static const int8_t treble_sharps[7] = {8, 5, 9, 6, 3, 7, 4};    // F5 C5 G5 D5 A4 E5 B4
    static const int8_t treble_flats[7] = {4, 7, 3, 6, 2, 5, 1};     // B4 E5 A4 D5 G4 C5 F4
    int n = key_fifths < 0 ? -key_fifths : key_fifths;
    if (n > 7) n = 7;
    const int8_t *pos = key_fifths >= 0 ? treble_sharps : treble_flats;
    for (int i = 0; i < n; i++) {
        // The bass staff shows the same pattern two half-spaces lower
        steps_out[i] = (int8_t)(pos[i] - (staff == STAFF_BASS ? 2 : 0));
    }
    return n;
}

void notation_name(uint8_t pitch, int8_t key_fifths, char *out, int out_len)
{
    if (!out || out_len <= 0) return;
    int letter, octave, alt;
    spell(pitch, key_fifths, SONG_ACC_NONE, &letter, &octave, &alt);
    snprintf(out, (size_t)out_len, "%c%s%d", s_letter_name[letter],
             alt > 1 ? "x" : alt > 0 ? "#" : alt < -1 ? "bb" : alt < 0 ? "b" : "", octave);
}
