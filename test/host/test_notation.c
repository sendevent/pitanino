// Notation helpers: staff positions, accidentals, ledger lines, note values
#include <string.h>
#include "unity.h"
#include "notation.h"
#include "tests.h"

static void test_treble_positions(void)
{
    TEST_ASSERT_EQUAL_INT8(0, notation_place(64, STAFF_TREBLE, 0, SONG_ACC_NONE).step);   // E4 bottom line
    TEST_ASSERT_EQUAL_INT8(8, notation_place(77, STAFF_TREBLE, 0, SONG_ACC_NONE).step);   // F5 top line
    TEST_ASSERT_EQUAL_INT8(4, notation_place(71, STAFF_TREBLE, 0, SONG_ACC_NONE).step);   // B4 middle line
    notation_pos_t c4 = notation_place(60, STAFF_TREBLE, 0, SONG_ACC_NONE);              // middle C
    TEST_ASSERT_EQUAL_INT8(-2, c4.step);
    TEST_ASSERT_EQUAL_INT8(1, c4.ledger_below);
    TEST_ASSERT_EQUAL_INT8(0, notation_place(62, STAFF_TREBLE, 0, SONG_ACC_NONE).ledger_below);   // D4 hangs below
    notation_pos_t a5 = notation_place(81, STAFF_TREBLE, 0, SONG_ACC_NONE);
    TEST_ASSERT_EQUAL_INT8(10, a5.step);
    TEST_ASSERT_EQUAL_INT8(1, a5.ledger_above);
    TEST_ASSERT_EQUAL_INT8(0, notation_place(79, STAFF_TREBLE, 0, SONG_ACC_NONE).ledger_above);   // G5 sits on top
    TEST_ASSERT_EQUAL_INT8(2, notation_place(84, STAFF_TREBLE, 0, SONG_ACC_NONE).ledger_above);   // C6
}

static void test_bass_positions(void)
{
    TEST_ASSERT_EQUAL_INT8(0, notation_place(43, STAFF_BASS, 0, SONG_ACC_NONE).step);     // G2 bottom line
    TEST_ASSERT_EQUAL_INT8(8, notation_place(57, STAFF_BASS, 0, SONG_ACC_NONE).step);     // A3 top line
    notation_pos_t c4 = notation_place(60, STAFF_BASS, 0, SONG_ACC_NONE);                 // middle C above
    TEST_ASSERT_EQUAL_INT8(10, c4.step);
    TEST_ASSERT_EQUAL_INT8(1, c4.ledger_above);
    TEST_ASSERT_EQUAL_INT8(-2, notation_place(40, STAFF_BASS, 0, SONG_ACC_NONE).step);    // E2
}

static void test_accidentals_and_key(void)
{
    // C major: F#4 needs a sharp, F4 nothing
    TEST_ASSERT_EQUAL(ACC_SHARP, notation_place(66, STAFF_TREBLE, 0, SONG_ACC_NONE).acc);
    TEST_ASSERT_EQUAL(ACC_NONE, notation_place(65, STAFF_TREBLE, 0, SONG_ACC_NONE).acc);
    // G major (1 sharp): F#4 is in the key, F natural needs a natural sign
    TEST_ASSERT_EQUAL(ACC_NONE, notation_place(66, STAFF_TREBLE, 1, SONG_ACC_NONE).acc);
    TEST_ASSERT_EQUAL(ACC_NATURAL, notation_place(65, STAFF_TREBLE, 1, SONG_ACC_NONE).acc);
    // F major (1 flat): Bb4 in key on the B line; B natural shows a natural
    notation_pos_t bb = notation_place(70, STAFF_TREBLE, -1, SONG_ACC_NONE);
    TEST_ASSERT_EQUAL(ACC_NONE, bb.acc);
    TEST_ASSERT_EQUAL_INT8(4, bb.step);
    TEST_ASSERT_EQUAL(ACC_NATURAL, notation_place(71, STAFF_TREBLE, -1, SONG_ACC_NONE).acc);
    // Flat keys spell black keys as flats: Eb in Bb major
    notation_pos_t eb = notation_place(63, STAFF_TREBLE, -2, SONG_ACC_NONE);
    TEST_ASSERT_EQUAL(ACC_NONE, eb.acc);
    TEST_ASSERT_EQUAL_INT8(0, eb.step);           // on the E line
    // A written accidental decides the spelling: Db4 written as flat in C major
    notation_pos_t db = notation_place(61, STAFF_TREBLE, 0, -1);
    TEST_ASSERT_EQUAL(ACC_FLAT, db.acc);
    TEST_ASSERT_EQUAL_INT8(-1, db.step);          // D position
    // ... and C#4 written as sharp sits on the C position
    TEST_ASSERT_EQUAL_INT8(-2, notation_place(61, STAFF_TREBLE, 0, 1).step);
    // Written natural in a sharp key
    TEST_ASSERT_EQUAL(ACC_NATURAL, notation_place(65, STAFF_TREBLE, 2, 0).acc);
    // Cb-type written accidental across an octave boundary: B#3 = C4 written with sharp
    notation_pos_t bs = notation_place(60, STAFF_TREBLE, 0, 1);
    TEST_ASSERT_EQUAL_INT8(-3, bs.step);          // B3 position
    TEST_ASSERT_EQUAL(ACC_SHARP, bs.acc);
}

static void test_key_spelling(void)
{
    // E in F# major is E#: on the E line, no accidental (the key has it)
    notation_pos_t es = notation_place(65, STAFF_TREBLE, 6, SONG_ACC_NONE);
    TEST_ASSERT_EQUAL_INT8(0, es.step);
    TEST_ASSERT_EQUAL(ACC_NONE, es.acc);
    // B# in C# major: C5 pitch on the B4 line
    notation_pos_t bs = notation_place(72, STAFF_TREBLE, 7, SONG_ACC_NONE);
    TEST_ASSERT_EQUAL_INT8(4, bs.step);
    TEST_ASSERT_EQUAL(ACC_NONE, bs.acc);
    // Cb in Gb major: B4 pitch on the C5 space
    notation_pos_t cb = notation_place(71, STAFF_TREBLE, -6, SONG_ACC_NONE);
    TEST_ASSERT_EQUAL_INT8(5, cb.step);
    TEST_ASSERT_EQUAL(ACC_NONE, cb.acc);
    // Fb in Cb major: E4 pitch on the F space
    TEST_ASSERT_EQUAL_INT8(1, notation_place(64, STAFF_TREBLE, -7, SONG_ACC_NONE).step);
    char name[8];
    notation_name(65, 6, name, sizeof(name));
    TEST_ASSERT_EQUAL_STRING("E#4", name);
}

static void test_double_accidentals(void)
{
    notation_pos_t fx = notation_place(67, STAFF_TREBLE, 0, 2);      // ^^F = G pitch on the F space
    TEST_ASSERT_EQUAL_INT8(1, fx.step);
    TEST_ASSERT_EQUAL(ACC_DOUBLE_SHARP, fx.acc);
    notation_pos_t fx_g = notation_place(67, STAFF_TREBLE, 1, 2);    // even in G major
    TEST_ASSERT_EQUAL(ACC_DOUBLE_SHARP, fx_g.acc);
    notation_pos_t bbb = notation_place(69, STAFF_TREBLE, 0, -2);    // __B = A pitch on the B line
    TEST_ASSERT_EQUAL_INT8(4, bbb.step);
    TEST_ASSERT_EQUAL(ACC_DOUBLE_FLAT, bbb.acc);
}

static void test_bar_state(void)
{
    notation_bar_t bar;
    notation_bar_reset(&bar);
    // C major: F# then F# again in the bar -> only the first shows a sharp
    TEST_ASSERT_EQUAL(ACC_SHARP, notation_place_bar(66, STAFF_TREBLE, 0, 1, &bar).acc);
    TEST_ASSERT_EQUAL(ACC_NONE, notation_place_bar(66, STAFF_TREBLE, 0, SONG_ACC_NONE, &bar).acc);
    // ... and F natural afterwards needs a natural sign
    TEST_ASSERT_EQUAL(ACC_NATURAL, notation_place_bar(65, STAFF_TREBLE, 0, SONG_ACC_NONE, &bar).acc);
    // another octave is independent
    TEST_ASSERT_EQUAL(ACC_NONE, notation_place_bar(77, STAFF_TREBLE, 0, SONG_ACC_NONE, &bar).acc);
    // G major: =F then F# -> natural, then a sharp to cancel it
    notation_bar_reset(&bar);
    TEST_ASSERT_EQUAL(ACC_NATURAL, notation_place_bar(65, STAFF_TREBLE, 1, 0, &bar).acc);
    TEST_ASSERT_EQUAL(ACC_SHARP, notation_place_bar(66, STAFF_TREBLE, 1, SONG_ACC_NONE, &bar).acc);
    // a new bar starts from the key signature again
    notation_bar_reset(&bar);
    TEST_ASSERT_EQUAL(ACC_NONE, notation_place_bar(66, STAFF_TREBLE, 1, SONG_ACC_NONE, &bar).acc);
}

static void test_key_membership(void)
{
    TEST_ASSERT_TRUE(notation_key_has(1, 3));     // G major: F
    TEST_ASSERT_FALSE(notation_key_has(1, 0));
    TEST_ASSERT_TRUE(notation_key_has(2, 0));     // D major: F, C
    TEST_ASSERT_TRUE(notation_key_has(-1, 6));    // F major: B
    TEST_ASSERT_TRUE(notation_key_has(-3, 5));    // Eb major: B, E, A
    TEST_ASSERT_FALSE(notation_key_has(-3, 1));
    TEST_ASSERT_TRUE(notation_key_has(7, 6));
    TEST_ASSERT_TRUE(notation_key_has(100, 6));   // clamped, no overflow
}

static void test_key_signature_positions(void)
{
    int8_t s[7];
    TEST_ASSERT_EQUAL_INT(0, notation_key_signature(0, STAFF_TREBLE, s));
    TEST_ASSERT_EQUAL_INT(2, notation_key_signature(2, STAFF_TREBLE, s));
    TEST_ASSERT_EQUAL_INT8(8, s[0]);              // F#5 on the top line
    TEST_ASSERT_EQUAL_INT8(5, s[1]);              // C#5
    TEST_ASSERT_EQUAL_INT(1, notation_key_signature(-1, STAFF_BASS, s));
    TEST_ASSERT_EQUAL_INT8(2, s[0]);              // Bb2 on the second bass line
    TEST_ASSERT_EQUAL_INT(7, notation_key_signature(-9, STAFF_TREBLE, s));
}

static void test_lengths(void)
{
    notation_len_t l = notation_length(SONG_PPQ);
    TEST_ASSERT_EQUAL(VALUE_QUARTER, l.value);
    TEST_ASSERT_FALSE(l.dotted);
    l = notation_length(SONG_PPQ * 3);
    TEST_ASSERT_EQUAL(VALUE_HALF, l.value);
    TEST_ASSERT_TRUE(l.dotted);
    TEST_ASSERT_EQUAL(VALUE_WHOLE, notation_length(SONG_PPQ * 4).value);
    TEST_ASSERT_EQUAL(VALUE_EIGHTH, notation_length(SONG_PPQ / 2).value);
    TEST_ASSERT_EQUAL(VALUE_SIXTEENTH, notation_length(SONG_PPQ / 4).value);
    TEST_ASSERT_EQUAL(VALUE_EIGHTH, notation_length(SONG_PPQ / 3).value);          // triplet eighth
    TEST_ASSERT_EQUAL(VALUE_WHOLE, notation_length(SONG_PPQ * 16).value);         // very long: longest value
    TEST_ASSERT_EQUAL(VALUE_SIXTEENTH, notation_length(1).value);                 // very short
    TEST_ASSERT_EQUAL(VALUE_SIXTEENTH, notation_length(0).value);
}

static void test_names(void)
{
    char buf[8];
    notation_name(60, 0, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("C4", buf);
    notation_name(61, 0, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("C#4", buf);
    notation_name(61, -2, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("Db4", buf);
    notation_name(21, 0, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("A0", buf);
    notation_name(0, 0, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("C-1", buf);
    notation_name(127, 0, buf, 3);                // truncated safely
    TEST_ASSERT_EQUAL_STRING("G9", buf);
    notation_name(60, 0, buf, 0);                 // nothing written, no crash
    notation_name(60, 0, NULL, 8);
}

static void test_extremes_are_safe(void)
{
    for (int p = 0; p < 128; p++) {
        for (int8_t k = -7; k <= 7; k++) {
            notation_pos_t a = notation_place((uint8_t)p, STAFF_TREBLE, k, SONG_ACC_NONE);
            notation_pos_t b = notation_place((uint8_t)p, STAFF_BASS, k, (int8_t)((p % 5) - 2));
            TEST_ASSERT_TRUE(a.step >= -60 && a.step <= 60);
            TEST_ASSERT_TRUE(b.ledger_below >= 0 && b.ledger_above >= 0);
        }
    }
}

void run_notation_tests(void)
{
    RUN_TEST(test_treble_positions);
    RUN_TEST(test_bass_positions);
    RUN_TEST(test_accidentals_and_key);
    RUN_TEST(test_key_spelling);
    RUN_TEST(test_double_accidentals);
    RUN_TEST(test_bar_state);
    RUN_TEST(test_key_membership);
    RUN_TEST(test_key_signature_positions);
    RUN_TEST(test_lengths);
    RUN_TEST(test_names);
    RUN_TEST(test_extremes_are_safe);
}
