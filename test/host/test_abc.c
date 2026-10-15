// ABC parser: headers, pitches, lengths, structure, voices, errors, robustness
#include <stdlib.h>
#include <string.h>

#include "unity.h"
#include "notation.h"
#include "song.h"
#include "tests.h"

// The parser must not rely on a NUL terminator: hand it an exact-size heap copy so
// ASan catches any read past the end.
static song_err_t parse_st(const char *abc, size_t n, song_t *s, song_status_t *st)
{
    char *buf = malloc(n ? n : 1);
    TEST_ASSERT_NOT_NULL(buf);
    memcpy(buf, abc, n);
    song_err_t e = song_parse_abc(buf, n, s, st);
    free(buf);
    return e;
}

static song_err_t parse(const char *abc, song_t *s)
{
    return parse_st(abc, strlen(abc), s, NULL);
}

static void parse_ok(const char *abc, song_t *s)
{
    song_status_t st;
    song_err_t e = parse_st(abc, strlen(abc), s, &st);
    TEST_ASSERT_EQUAL_MESSAGE(SONG_OK, e, st.msg);
    TEST_ASSERT_EQUAL(SONG_OK, st.code);
}

static const song_note_t *note_at(const song_t *s, uint32_t start, uint8_t pitch)
{
    for (uint32_t i = 0; i < s->n_notes; i++)
        if (s->notes[i].start == start && s->notes[i].pitch == pitch) return &s->notes[i];
    return NULL;
}

// Pitches of a single-voice monophonic song, in time order
static void expect_pitches(const song_t *s, const uint8_t *p, uint32_t n)
{
    TEST_ASSERT_EQUAL_UINT32(n, s->n_notes);
    for (uint32_t i = 0; i < n; i++) TEST_ASSERT_EQUAL_UINT8_MESSAGE(p[i], s->notes[i].pitch, "pitch");
}

static void expect_durs(const song_t *s, const uint32_t *d, uint32_t n)
{
    TEST_ASSERT_EQUAL_UINT32(n, s->n_notes);
    uint32_t t = 0;
    for (uint32_t i = 0; i < n; i++) {
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(t, s->notes[i].start, "start");
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(d[i], s->notes[i].dur, "dur");
        t += d[i];
    }
}

// ---------------------------------------------------------------- headers

static void test_header_defaults(void)
{
    song_t s;
    parse_ok("X:1\nK:C\nC D E F|\n", &s);
    TEST_ASSERT_EQUAL_UINT32(600000, s.tempo_us);      // Q:1/4=100
    TEST_ASSERT_EQUAL_UINT8(4, s.ts_num);
    TEST_ASSERT_EQUAL_UINT8(4, s.ts_den);
    TEST_ASSERT_EQUAL_INT8(0, s.key_fifths);
    TEST_ASSERT_FALSE(s.key_minor);
    TEST_ASSERT_EQUAL_STRING("", s.title);
    TEST_ASSERT_EQUAL_UINT32(4, s.n_notes);
    TEST_ASSERT_EQUAL_UINT32(240, s.notes[0].dur);     // L:1/8
    TEST_ASSERT_EQUAL_UINT8(80, s.notes[0].vel);
    TEST_ASSERT_EQUAL_UINT8(STAFF_TREBLE, s.notes[0].staff);
    TEST_ASSERT_EQUAL_INT8(SONG_ACC_NONE, s.notes[0].accidental);
    TEST_ASSERT_EQUAL_UINT32(960, s.length);
    song_free(&s);
}

static void test_unit_length_default(void)
{
    static const struct { const char *m; uint32_t dur; uint8_t num, den; } cases[] = {
        {"M:2/4", 120, 2, 4}, {"M:3/4", 240, 3, 4}, {"M:6/8", 240, 6, 8}, {"M:4/4", 240, 4, 4},
        {"M:C", 240, 4, 4},   {"M:C|", 240, 2, 2},  {"M:none", 240, 4, 4}, {"M:5/8", 120, 5, 8},
        {"M:2+3/8", 120, 5, 8}, {"M:3/8", 120, 3, 8},
    };
    char buf[64];
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        song_t s;
        strcpy(buf, "X:1\n");
        strcat(buf, cases[i].m);
        strcat(buf, "\nK:C\nC\n");
        parse_ok(buf, &s);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(cases[i].dur, s.notes[0].dur, cases[i].m);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(cases[i].num, s.ts_num, cases[i].m);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(cases[i].den, s.ts_den, cases[i].m);
        song_free(&s);
    }
    song_t s;
    parse_ok("X:1\nM:2/4\nL:1/4\nK:C\nC\n", &s);              // explicit L wins
    TEST_ASSERT_EQUAL_UINT32(480, s.notes[0].dur);
    song_free(&s);
    parse_ok("X:1\nL:1/4\nM:2/4\nK:C\nC\n", &s);              // in any order
    TEST_ASSERT_EQUAL_UINT32(480, s.notes[0].dur);
    song_free(&s);
}

static void test_tempo(void)
{
    static const struct { const char *q; uint32_t us; } cases[] = {
        {"Q:1/4=120", 500000}, {"Q:3/8=60", 666666}, {"Q:100", 600000}, {"Q:1/2=60", 500000},
        {"Q:\"Allegro\" 1/4=90", 666666}, {"Q: 1/4 = 60", 1000000}, {"Q:1/8=240", 500000},
        {"Q:\"Slowly\"", 600000}, {"Q:0", 600000}, {"Q:C=120", 500000}, {"Q:C", 600000},
        {"Q:90", 666666}, {"Q:C=", 600000}, {"Q:=", 600000},
    };
    char buf[64];
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        song_t s;
        strcpy(buf, "X:1\n");
        strcat(buf, cases[i].q);
        strcat(buf, "\nK:C\nC\n");
        parse_ok(buf, &s);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(cases[i].us, s.tempo_us, cases[i].q);
        song_free(&s);
    }
    song_t s;
    parse_ok("X:1\nQ:1/4=120\nK:C\nC [Q:1/4=60] D\nQ:1/4=30\nE\n", &s);   // first one only
    TEST_ASSERT_EQUAL_UINT32(500000, s.tempo_us);
    TEST_ASSERT_EQUAL_UINT32(3, s.n_notes);
    song_free(&s);
}

static void test_title(void)
{
    song_t s;
    parse_ok("X:1\nT:  Ode to Joy  \nT:Second title\nK:C\nC\n", &s);
    TEST_ASSERT_EQUAL_STRING("Ode to Joy", s.title);
    song_free(&s);

    char buf[256];
    strcpy(buf, "X:1\nT:");
    for (int i = 0; i < 100; i++) strcat(buf, "x");
    strcat(buf, "\nK:C\nC\n");
    parse_ok(buf, &s);
    TEST_ASSERT_EQUAL_size_t(SONG_TITLE_LEN - 1, strlen(s.title));
    song_free(&s);

    // A two-byte UTF-8 character straddling the limit is dropped, not split
    strcpy(buf, "X:1\nT:");
    for (int i = 0; i < SONG_TITLE_LEN - 2; i++) strcat(buf, "a");
    strcat(buf, "\xc3\xa9zz\nK:C\nC\n");
    parse_ok(buf, &s);
    TEST_ASSERT_EQUAL_size_t(SONG_TITLE_LEN - 2, strlen(s.title));
    song_free(&s);
}

// ---------------------------------------------------------------- pitches and keys

static void test_pitch_octaves(void)
{
    song_t s;
    parse_ok("X:1\nK:C\nC, C c c' C,, c'' B b G,,, D E F G A\n", &s);
    static const uint8_t p[] = {48, 60, 72, 84, 36, 96, 71, 83, 31, 62, 64, 65, 67, 69};
    expect_pitches(&s, p, sizeof(p));
    song_free(&s);

    // Absurd octave marks are clamped to the MIDI range
    parse_ok("X:1\nK:C\nc''''''''''''''''''''''''''''''''' C,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,\n", &s);
    TEST_ASSERT_EQUAL_UINT32(2, s.n_notes);
    TEST_ASSERT_EQUAL_UINT8(127, s.notes[0].pitch);
    TEST_ASSERT_EQUAL_UINT8(0, s.notes[1].pitch);
    song_free(&s);
}

static void test_key_signatures(void)
{
    static const struct { const char *k; int8_t fifths; bool minor; } cases[] = {
        {"C", 0, false},   {"G", 1, false},   {"D", 2, false},   {"A", 3, false},   {"E", 4, false},
        {"B", 5, false},   {"F#", 6, false},  {"C#", 7, false},  {"F", -1, false},  {"Bb", -2, false},
        {"Eb", -3, false}, {"Ab", -4, false}, {"Db", -5, false}, {"Gb", -6, false}, {"Cb", -7, false},
        {"Am", 0, true},   {"Em", 1, true},   {"Bm", 2, true},   {"F#m", 3, true},  {"Dm", -1, true},
        {"Gm", -2, true},  {"Cm", -3, true},  {"A minor", 0, true}, {"Amin", 0, true},
        {"G major", 1, false}, {"Gmaj", 1, false}, {"D dor", 0, false}, {"D Dorian", 0, false},
        {"G mix", 0, false}, {"E phr", 0, false}, {"F lyd", 0, false}, {"B loc", 0, false},
        {"A aeolian", 0, true}, {"none", 0, false}, {"", 0, false}, {"G clef=bass", 1, false},
    };
    char buf[64];
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        song_t s;
        strcpy(buf, "X:1\nK:");
        strcat(buf, cases[i].k);
        strcat(buf, "\nC\n");
        parse_ok(buf, &s);
        TEST_ASSERT_EQUAL_INT8_MESSAGE(cases[i].fifths, s.key_fifths, cases[i].k);
        TEST_ASSERT_EQUAL_MESSAGE(cases[i].minor, s.key_minor, cases[i].k);
        song_free(&s);
    }
}

static void test_key_applies_to_pitches(void)
{
    song_t s;
    parse_ok("X:1\nK:G\nF f C\n", &s);
    static const uint8_t g[] = {66, 78, 60};
    expect_pitches(&s, g, sizeof(g));
    TEST_ASSERT_EQUAL_INT8(SONG_ACC_NONE, s.notes[0].accidental);   // implied by the key
    song_free(&s);

    parse_ok("X:1\nK:F\nB b E\n", &s);
    static const uint8_t f[] = {70, 82, 64};
    expect_pitches(&s, f, sizeof(f));
    song_free(&s);

    parse_ok("X:1\nK:Am\nF C G B\n", &s);
    static const uint8_t am[] = {65, 60, 67, 71};
    expect_pitches(&s, am, sizeof(am));
    song_free(&s);

    parse_ok("X:1\nK:Eb\nB E A D\n", &s);
    static const uint8_t eb[] = {70, 63, 68, 62};
    expect_pitches(&s, eb, sizeof(eb));
    song_free(&s);

    parse_ok("X:1\nK:C#\nC D E F G A B\n", &s);
    static const uint8_t cs[] = {61, 63, 65, 66, 68, 70, 72};
    expect_pitches(&s, cs, sizeof(cs));
    song_free(&s);

    parse_ok("X:1\nK:Cb\nC F\n", &s);
    static const uint8_t cb[] = {59, 64};
    expect_pitches(&s, cb, sizeof(cb));
    song_free(&s);

    parse_ok("X:1\nK:D dor\nF C B\n", &s);                   // dorian: no sharps
    static const uint8_t dd[] = {65, 60, 71};
    expect_pitches(&s, dd, sizeof(dd));
    song_free(&s);
}

static void test_accidental_propagation(void)
{
    song_t s;
    parse_ok("X:1\nK:C\n^F F f | F _B B || B\n", &s);
    static const uint8_t p[] = {66, 66, 77, 65, 70, 70, 71};
    expect_pitches(&s, p, sizeof(p));
    TEST_ASSERT_EQUAL_INT8(1, s.notes[0].accidental);
    TEST_ASSERT_EQUAL_INT8(1, s.notes[1].accidental);              // carried in the bar: still F#
    TEST_ASSERT_EQUAL_INT8(SONG_ACC_NONE, s.notes[2].accidental);  // another octave: not carried
    TEST_ASSERT_EQUAL_INT8(SONG_ACC_NONE, s.notes[3].accidental);  // next bar
    TEST_ASSERT_EQUAL_INT8(-1, s.notes[4].accidental);
    TEST_ASSERT_EQUAL_INT8(-1, s.notes[5].accidental);
    song_free(&s);

    parse_ok("X:1\nK:C\n^^C __B ^C =C C\n", &s);
    static const uint8_t d[] = {62, 69, 61, 60, 60};
    expect_pitches(&s, d, sizeof(d));
    TEST_ASSERT_EQUAL_INT8(2, s.notes[0].accidental);
    TEST_ASSERT_EQUAL_INT8(-2, s.notes[1].accidental);
    TEST_ASSERT_EQUAL_INT8(0, s.notes[3].accidental);
    TEST_ASSERT_EQUAL_INT8(0, s.notes[4].accidental);              // the natural carries
    song_free(&s);
}

static void test_explicit_natural(void)
{
    song_t s;
    parse_ok("X:1\nK:G\n=F F | F\n", &s);
    static const uint8_t p[] = {65, 65, 66};
    expect_pitches(&s, p, sizeof(p));
    TEST_ASSERT_EQUAL_INT8(0, s.notes[0].accidental);
    TEST_ASSERT_EQUAL_INT8(0, s.notes[1].accidental);
    TEST_ASSERT_EQUAL_INT8(SONG_ACC_NONE, s.notes[2].accidental);
    song_free(&s);
}

// A carried accidental is spelled like the written one: Bb, Bb (not Bb, A#), and it
// is printed once per bar
static void test_carried_accidental_spelling(void)
{
    song_t s;
    parse_ok("X:1\nK:C\n_B B|\n", &s);
    TEST_ASSERT_EQUAL_UINT8(70, s.notes[1].pitch);
    TEST_ASSERT_EQUAL_INT8(-1, s.notes[1].accidental);
    notation_pos_t a = notation_place(s.notes[0].pitch, STAFF_TREBLE, s.key_fifths, s.notes[0].accidental);
    notation_pos_t b = notation_place(s.notes[1].pitch, STAFF_TREBLE, s.key_fifths, s.notes[1].accidental);
    TEST_ASSERT_EQUAL_INT(a.step, b.step);
    notation_bar_t bar;
    notation_bar_reset(&bar);
    TEST_ASSERT_EQUAL_INT(ACC_FLAT, notation_place_bar(s.notes[0].pitch, STAFF_TREBLE, 0, s.notes[0].accidental, &bar).acc);
    TEST_ASSERT_EQUAL_INT(ACC_NONE, notation_place_bar(s.notes[1].pitch, STAFF_TREBLE, 0, s.notes[1].accidental, &bar).acc);
    song_free(&s);

    parse_ok("X:1\nK:F\n^F F|\n", &s);
    TEST_ASSERT_EQUAL_INT8(1, s.notes[1].accidental);
    a = notation_place(s.notes[0].pitch, STAFF_TREBLE, s.key_fifths, s.notes[0].accidental);
    b = notation_place(s.notes[1].pitch, STAFF_TREBLE, s.key_fifths, s.notes[1].accidental);
    TEST_ASSERT_EQUAL_INT(a.step, b.step);
    song_free(&s);
}

// A pickup (a first bar shorter than the meter): bars count from the first bar line
static void test_pickup_bar_offset(void)
{
    song_t s;
    parse_ok("X:1\nM:3/4\nL:1/8\nK:C\nG>G|A2G2c2|B4\n", &s);
    TEST_ASSERT_EQUAL_UINT32(480, s.bar_offset);
    TEST_ASSERT_EQUAL_UINT32(0, song_bar_index(&s, 0));
    TEST_ASSERT_EQUAL_UINT32(1, song_bar_index(&s, 480));
    TEST_ASSERT_EQUAL_UINT32(1, song_bar_index(&s, 1919));
    TEST_ASSERT_EQUAL_UINT32(2, song_bar_index(&s, 1920));
    TEST_ASSERT_EQUAL_UINT32(480, song_bar_start(&s, 1));
    TEST_ASSERT_EQUAL_UINT32(1920, song_bar_start(&s, 2));
    TEST_ASSERT_EQUAL_UINT32(960, song_bar_shift(&s));   // (480 + 960) % 1440 == 0
    song_free(&s);
    // A full first bar: no offset
    parse_ok("X:1\nM:2/4\nL:1/4\nK:C\nC D|E F|\n", &s);
    TEST_ASSERT_EQUAL_UINT32(0, s.bar_offset);
    TEST_ASSERT_EQUAL_UINT32(1, song_bar_index(&s, 960));
    TEST_ASSERT_EQUAL_UINT32(0, song_bar_shift(&s));
    song_free(&s);
}

// Keys: a lower-case tonic, and a first K: without a key (only a clef)
static void test_key_forms(void)
{
    song_t s;
    parse_ok("X:1\nK:em\nF\n", &s);
    TEST_ASSERT_EQUAL_INT8(1, s.key_fifths);
    TEST_ASSERT_TRUE(s.key_minor);
    TEST_ASSERT_EQUAL_UINT8(66, s.notes[0].pitch);
    song_free(&s);
    parse_ok("X:1\nK:clef=treble\nK:G\nF\n", &s);
    TEST_ASSERT_EQUAL_INT8(1, s.key_fifths);
    TEST_ASSERT_EQUAL_UINT8(66, s.notes[0].pitch);
    song_free(&s);
}

// ---------------------------------------------------------------- lengths and rhythm

static void test_lengths(void)
{
    song_t s;
    parse_ok("X:1\nK:C\nC2 C/2 C/ C3/2 C// C3 C C4 C/4 C3/4\n", &s);
    static const uint32_t d[] = {480, 120, 120, 360, 60, 720, 240, 960, 60, 180};
    expect_durs(&s, d, sizeof(d) / sizeof(d[0]));
    song_free(&s);

    parse_ok("X:1\nL:1/4\nK:C\nC C2 C/\n", &s);
    static const uint32_t q[] = {480, 960, 240};
    expect_durs(&s, q, 3);
    song_free(&s);

    parse_ok("X:1\nL:1\nK:C\nC\n", &s);                       // whole-note unit
    TEST_ASSERT_EQUAL_UINT32(1920, s.notes[0].dur);
    song_free(&s);

    parse_ok("X:1\nK:C\nC0 D\n", &s);                         // zero length: no note, no time
    TEST_ASSERT_EQUAL_UINT32(1, s.n_notes);
    TEST_ASSERT_EQUAL_UINT32(0, s.notes[0].start);
    song_free(&s);
}

static void test_rests(void)
{
    song_t s;
    parse_ok("X:1\nK:C\nC z2 D x | Z2 | E z/ F | Z | G\n", &s);
    TEST_ASSERT_EQUAL_UINT32(5, s.n_notes);
    TEST_ASSERT_EQUAL_UINT32(0, s.notes[0].start);
    TEST_ASSERT_EQUAL_UINT32(720, s.notes[1].start);           // D after C + z2
    TEST_ASSERT_EQUAL_UINT32(1200 + 3840, s.notes[2].start);   // E after two whole bars
    TEST_ASSERT_EQUAL_UINT32(5040 + 360, s.notes[3].start);
    TEST_ASSERT_EQUAL_UINT32(5640 + 1920, s.notes[4].start);
    song_free(&s);

    parse_ok("X:1\nM:3/4\nK:C\nZ4 | C\n", &s);
    TEST_ASSERT_EQUAL_UINT32(4 * 1440, s.notes[0].start);
    song_free(&s);
}

static void test_chords(void)
{
    song_t s;
    parse_ok("X:1\nK:C\n[CEG]2 [C2E] D [ce]/ F\n", &s);
    TEST_ASSERT_EQUAL_UINT32(9, s.n_notes);
    TEST_ASSERT_EQUAL_UINT32(480, note_at(&s, 0, 60)->dur);
    TEST_ASSERT_EQUAL_UINT32(480, note_at(&s, 0, 64)->dur);
    TEST_ASSERT_EQUAL_UINT32(480, note_at(&s, 0, 67)->dur);
    TEST_ASSERT_EQUAL_UINT32(480, note_at(&s, 480, 60)->dur);  // own length 2
    TEST_ASSERT_EQUAL_UINT32(240, note_at(&s, 480, 64)->dur);
    TEST_ASSERT_NOT_NULL(note_at(&s, 960, 62));                // chord lasts as its first note
    TEST_ASSERT_EQUAL_UINT32(120, note_at(&s, 1200, 72)->dur);
    TEST_ASSERT_NOT_NULL(note_at(&s, 1200, 76));
    TEST_ASSERT_NOT_NULL(note_at(&s, 1320, 65));
    song_free(&s);

    // Accidentals and key inside chords; chord symbols and decorations ignored
    parse_ok("X:1\nK:G\n\"G\"[!f!^c F]\n", &s);
    TEST_ASSERT_EQUAL_UINT32(2, s.n_notes);
    TEST_ASSERT_NOT_NULL(note_at(&s, 0, 66));
    TEST_ASSERT_NOT_NULL(note_at(&s, 0, 73));
    song_free(&s);
}

static void test_ties(void)
{
    song_t s;
    parse_ok("X:1\nK:C\nC2-C2 D\n", &s);
    TEST_ASSERT_EQUAL_UINT32(2, s.n_notes);
    TEST_ASSERT_EQUAL_UINT32(960, s.notes[0].dur);
    TEST_ASSERT_EQUAL_UINT32(960, s.notes[1].start);
    song_free(&s);

    parse_ok("X:1\nL:1/4\nK:C\nC4- | C4 | C\n", &s);            // across a bar line
    TEST_ASSERT_EQUAL_UINT32(2, s.n_notes);
    TEST_ASSERT_EQUAL_UINT32(3840, s.notes[0].dur);
    TEST_ASSERT_EQUAL_UINT32(3840, s.notes[1].start);
    song_free(&s);

    parse_ok("X:1\nK:C\n[CE]-[CE] [C-G]C\n", &s);              // chords, per-note tie
    TEST_ASSERT_EQUAL_UINT32(4, s.n_notes);
    TEST_ASSERT_EQUAL_UINT32(480, note_at(&s, 0, 60)->dur);
    TEST_ASSERT_EQUAL_UINT32(480, note_at(&s, 0, 64)->dur);
    TEST_ASSERT_EQUAL_UINT32(480, note_at(&s, 480, 60)->dur);
    TEST_ASSERT_EQUAL_UINT32(240, note_at(&s, 480, 67)->dur);
    song_free(&s);

    parse_ok("X:1\nK:C\n^F-|F C-D C- z C\n", &s);              // accidental carried by the tie
    TEST_ASSERT_EQUAL_UINT32(5, s.n_notes);
    TEST_ASSERT_EQUAL_UINT8(66, s.notes[0].pitch);
    TEST_ASSERT_EQUAL_UINT32(480, s.notes[0].dur);
    TEST_ASSERT_EQUAL_UINT32(240, note_at(&s, 480, 60)->dur);  // C-D: no merge
    TEST_ASSERT_EQUAL_UINT32(240, note_at(&s, 960, 60)->dur);  // tie broken by the rest
    song_free(&s);
}

static void test_broken_rhythm(void)
{
    song_t s;
    parse_ok("X:1\nK:C\nC>D C<D C>>D [CE]>F\n", &s);
    TEST_ASSERT_EQUAL_UINT32(9, s.n_notes);
    static const struct { uint32_t start, dur; uint8_t pitch; } want[] = {
        {0, 360, 60}, {360, 120, 62}, {480, 120, 60}, {600, 360, 62}, {960, 420, 60},
        {1380, 60, 62}, {1440, 360, 60}, {1440, 360, 64}, {1800, 120, 65},
    };
    for (size_t i = 0; i < 9; i++) {
        const song_note_t *n = note_at(&s, want[i].start, want[i].pitch);
        TEST_ASSERT_NOT_NULL(n);
        TEST_ASSERT_EQUAL_UINT32(want[i].dur, n->dur);
    }
    song_free(&s);
}

static void test_tuplets(void)
{
    song_t s;
    parse_ok("X:1\nK:C\n(3CDE F (2CD (3:2:2 C D E\n", &s);
    static const uint32_t d[] = {160, 160, 160, 240, 360, 360, 160, 160, 240};
    expect_durs(&s, d, 9);
    song_free(&s);

    parse_ok("X:1\nM:6/8\nK:C\n(5CDEFG A\n", &s);              // compound meter: 5 in 3
    static const uint32_t c[] = {144, 144, 144, 144, 144, 240};
    expect_durs(&s, c, 6);
    song_free(&s);

    parse_ok("X:1\nK:C\n(3[CE]2 z2 D2 C\n", &s);               // chords and rests count
    TEST_ASSERT_EQUAL_UINT32(320, note_at(&s, 0, 60)->dur);
    TEST_ASSERT_EQUAL_UINT32(320, note_at(&s, 640, 62)->dur);
    TEST_ASSERT_NOT_NULL(note_at(&s, 960, 60));
    song_free(&s);
}

// ---------------------------------------------------------------- structure

static void expect_seq(const song_t *s, const uint8_t *p, uint32_t n, uint32_t step)
{
    TEST_ASSERT_EQUAL_UINT32(n, s->n_notes);
    for (uint32_t i = 0; i < n; i++) {
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(p[i], s->notes[i].pitch, "pitch");
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(i * step, s->notes[i].start, "start");
    }
}

static void test_repeats(void)
{
    song_t s;
    parse_ok("X:1\nK:C\n|: C D :| E |]\n", &s);
    static const uint8_t a[] = {60, 62, 60, 62, 64};
    expect_seq(&s, a, 5, 240);
    TEST_ASSERT_EQUAL_UINT32(5 * 240, s.length);
    song_free(&s);

    parse_ok("X:1\nK:C\n|: C [1 D :| [2 E |] F\n", &s);
    static const uint8_t b[] = {60, 62, 60, 64, 65};
    expect_seq(&s, b, 5, 240);
    song_free(&s);

    parse_ok("X:1\nK:C\n|: C |1 D :|2 E |]\n", &s);
    static const uint8_t c[] = {60, 62, 60, 64};
    expect_seq(&s, c, 4, 240);
    song_free(&s);

    parse_ok("X:1\nK:C\nC D :| E\n", &s);                       // unmatched: from the start
    expect_seq(&s, a, 5, 240);
    song_free(&s);

    parse_ok("X:1\nK:C\n|: C :: D :| E\n", &s);
    static const uint8_t d[] = {60, 60, 62, 62, 64};
    expect_seq(&s, d, 5, 240);
    song_free(&s);

    parse_ok("X:1\nK:C\n|: C :|: D :|\n", &s);
    static const uint8_t e[] = {60, 60, 62, 62};
    expect_seq(&s, e, 4, 240);
    song_free(&s);

    parse_ok("X:1\nK:C\nC :| D :| E\n", &s);                    // second repeats from the first
    static const uint8_t f[] = {60, 60, 62, 62, 64};
    expect_seq(&s, f, 5, 240);
    song_free(&s);

    // Two sections with endings, the second across lines
    parse_ok("X:1\nK:C\n|: C [1 D :| [2 E || \n|: F [1 G :|\n[2 A |]\n", &s);
    static const uint8_t g[] = {60, 62, 60, 64, 65, 67, 65, 69};
    expect_seq(&s, g, 8, 240);
    song_free(&s);

    // Accidentals and ties in the expansion
    parse_ok("X:1\nK:C\n|: ^F2- F2 :|\n", &s);
    TEST_ASSERT_EQUAL_UINT32(2, s.n_notes);
    TEST_ASSERT_EQUAL_UINT32(960, s.notes[1].start);
    TEST_ASSERT_EQUAL_UINT32(960, s.notes[1].dur);
    TEST_ASSERT_EQUAL_UINT8(66, s.notes[1].pitch);
    song_free(&s);
}

static void test_repeat_many_endings(void)
{
    song_t s;
    parse_ok("X:1\nK:C\n|: C |1 D :|2 E :|3 F |]\n", &s);
    static const uint8_t a[] = {60, 62, 60, 64, 60, 65};
    expect_seq(&s, a, 6, 240);
    song_free(&s);

    parse_ok("X:1\nK:C\n|: C [1 D :| [2 E :| [3 F |] G\n", &s);
    static const uint8_t b[] = {60, 62, 60, 64, 60, 65, 67};
    expect_seq(&s, b, 7, 240);
    song_free(&s);

    // Number lists: ending 1 is played again on pass 3
    static const uint8_t c[] = {60, 62, 60, 64, 60, 62, 65};
    parse_ok("X:1\nK:C\n|: C [1,3 D :| [2 E :| F\n", &s);
    expect_seq(&s, c, 7, 240);
    song_free(&s);
    parse_ok("X:1\nK:C\n|: C |1,3 D :|2 E :| F\n", &s);
    expect_seq(&s, c, 7, 240);
    song_free(&s);
    parse_ok("X:1\nK:C\n|: C |1-2 D :|3 E |]\n", &s);
    static const uint8_t d[] = {60, 62, 60, 62, 60, 64};
    expect_seq(&s, d, 6, 240);
    song_free(&s);
}

static void test_repeat_marker_cap(void)
{
    char *buf = malloc(4096);
    TEST_ASSERT_NOT_NULL(buf);
    for (int n = 200; n <= 300; n += 100) {    // each "::" is two markers; the cap is 512
        strcpy(buf, "X:1\nK:C\n");
        for (int i = 0; i < n; i++) strcat(buf, "C::");
        song_t s;
        song_err_t e = parse(buf, &s);
        if (n == 200) {
            TEST_ASSERT_EQUAL(SONG_OK, e);
            TEST_ASSERT_EQUAL_UINT32(2 * 200, s.n_notes);
            song_free(&s);
        } else {
            TEST_ASSERT_EQUAL(SONG_ERR_TOO_BIG, e);
            TEST_ASSERT_NULL(s.notes);
        }
    }
    free(buf);
}

static void test_blank_lines(void)
{
    song_t s;
    // Voice sections, comments, fields and music with bar lines carry on after blanks
    parse_ok("X:1\nK:C\nV:1\nC D|\n\n\nV:2\nC, D,|\n\n[V:1] E|\n \t\n% note\nF|\n\nw: la la\n"
             "\nK:G\nF|\n\nL:1/4\nG|\n\nA B |\n", &s);
    TEST_ASSERT_EQUAL_UINT32(10, s.n_notes);
    TEST_ASSERT_EQUAL_UINT8(STAFF_BASS, note_at(&s, 0, 48)->staff);
    TEST_ASSERT_NOT_NULL(note_at(&s, 960, 66));
    TEST_ASSERT_EQUAL_UINT32(480, note_at(&s, 1200, 67)->dur);
    song_free(&s);

    // Prose after a blank line ends the tune
    parse_ok("X:1\nT:Tune\nK:C\nC D|\n\nNotes: arranged by Bob\nA fine tune for E G and C\n", &s);
    TEST_ASSERT_EQUAL_UINT32(2, s.n_notes);
    TEST_ASSERT_EQUAL_UINT32(480, s.length);
    song_free(&s);
    parse_ok("X:1\nK:C\nC D\n\r\nabc def\n|C|\n", &s);
    TEST_ASSERT_EQUAL_UINT32(2, s.n_notes);
    song_free(&s);
}

static void test_bar_lines(void)
{
    song_t s;
    parse_ok("X:1\nK:C\n[| C || D |] E [|] F | G ||\n", &s);
    TEST_ASSERT_EQUAL_UINT32(5, s.n_notes);
    TEST_ASSERT_EQUAL_UINT32(4 * 240, s.notes[4].start);
    song_free(&s);
}

static void test_two_voices(void)
{
    song_t s;
    parse_ok("X:1\nL:1/4\nK:C\n"
             "V:1\nC D E F|\nV:2\nC, D, E, F,|\nV:1\nG A B c|\nV:2\nG,4|\n", &s);
    TEST_ASSERT_EQUAL_UINT32(13, s.n_notes);
    TEST_ASSERT_EQUAL_UINT8(STAFF_TREBLE, note_at(&s, 0, 60)->staff);
    TEST_ASSERT_EQUAL_UINT8(STAFF_BASS, note_at(&s, 0, 48)->staff);
    TEST_ASSERT_EQUAL_UINT8(STAFF_TREBLE, note_at(&s, 1920, 67)->staff);
    const song_note_t *g = note_at(&s, 1920, 55);
    TEST_ASSERT_NOT_NULL(g);
    TEST_ASSERT_EQUAL_UINT8(STAFF_BASS, g->staff);
    TEST_ASSERT_EQUAL_UINT32(1920, g->dur);
    TEST_ASSERT_EQUAL_UINT32(3840, s.length);
    song_free(&s);

    // Explicit clefs, named voices, inline voice switches, uneven lengths
    parse_ok("X:1\nL:1/4\nK:C\nV:LH clef=bass name=\"Left hand\"\nC,2 [V:RH] c c [V:LH] D,2\n", &s);
    TEST_ASSERT_EQUAL_UINT32(4, s.n_notes);
    TEST_ASSERT_EQUAL_UINT8(STAFF_BASS, note_at(&s, 0, 48)->staff);
    TEST_ASSERT_EQUAL_UINT8(STAFF_BASS, note_at(&s, 960, 50)->staff);
    TEST_ASSERT_EQUAL_UINT8(STAFF_BASS, note_at(&s, 0, 72)->staff);    // second voice
    TEST_ASSERT_EQUAL_UINT8(STAFF_BASS, note_at(&s, 480, 72)->staff);
    song_free(&s);

    // Voices declared in the header, with the key applied to them; "bass" as a bare word
    parse_ok("X:1\nV:R clef=treble\nV:L bass\nK:G\nV:L\nF,|\nV:R\nF|\n", &s);
    TEST_ASSERT_EQUAL_UINT32(2, s.n_notes);
    TEST_ASSERT_EQUAL_UINT8(STAFF_BASS, note_at(&s, 0, 54)->staff);
    TEST_ASSERT_EQUAL_UINT8(STAFF_TREBLE, note_at(&s, 0, 66)->staff);
    song_free(&s);

    // Bar accidentals are per voice
    parse_ok("X:1\nK:C\nV:1\n^F\nV:2\nF\n", &s);
    TEST_ASSERT_NOT_NULL(note_at(&s, 0, 65));
    TEST_ASSERT_NOT_NULL(note_at(&s, 0, 66));
    song_free(&s);

    // Repeats expand per voice and stay aligned
    parse_ok("X:1\nK:C\nV:1\n|: C D :|\nV:2\n|: C, D, :|\n", &s);
    TEST_ASSERT_EQUAL_UINT32(8, s.n_notes);
    TEST_ASSERT_NOT_NULL(note_at(&s, 720, 50));
    TEST_ASSERT_NOT_NULL(note_at(&s, 720, 62));
    song_free(&s);

    parse_ok("X:1\nK:C clef=bass\nC\n", &s);                   // K: clef for the default voice
    TEST_ASSERT_EQUAL_UINT8(STAFF_BASS, s.notes[0].staff);
    song_free(&s);
}

static void test_voice_overlay(void)
{
    song_t s;
    parse_ok("X:1\nL:1/4\nK:C\nC D E F & G4 | A\n", &s);
    TEST_ASSERT_EQUAL_UINT32(6, s.n_notes);
    TEST_ASSERT_EQUAL_UINT32(1920, note_at(&s, 0, 67)->dur);
    TEST_ASSERT_NOT_NULL(note_at(&s, 1920, 69));
    song_free(&s);
}

static void test_inline_fields(void)
{
    song_t s;
    parse_ok("X:1\nM:4/4\nK:C\nC [L:1/4] C [K:G] F [M:3/4] Z | [K:F] B [I:foo] [r:remark] C\n", &s);
    TEST_ASSERT_EQUAL_UINT32(5, s.n_notes);
    TEST_ASSERT_EQUAL_UINT32(240, s.notes[0].dur);
    TEST_ASSERT_EQUAL_UINT32(480, s.notes[1].dur);
    TEST_ASSERT_EQUAL_UINT8(66, s.notes[2].pitch);
    TEST_ASSERT_EQUAL_UINT32(1200 + 1440, s.notes[3].start);  // Z took a 3/4 bar
    TEST_ASSERT_EQUAL_UINT8(70, s.notes[3].pitch);
    TEST_ASSERT_EQUAL_UINT8(4, s.ts_num);                     // the model keeps the first meter
    TEST_ASSERT_EQUAL_INT8(0, s.key_fifths);
    song_free(&s);

    parse_ok("X:1\nK:C\nC\nK:D\nF C\nL:1/4\nD\n", &s);          // field lines in the body
    static const uint8_t p[] = {60, 66, 61, 62};
    expect_pitches(&s, p, 4);
    TEST_ASSERT_EQUAL_UINT32(480, s.notes[3].dur);
    song_free(&s);
}

static void test_ignored_constructs(void)
{
    song_t s;
    parse_ok("X:1\nT:Test\nC:Composer\nR:reel\nN:notes\n%%MIDI program 1\nK:C\n"
             "!p! .C ~D +trill+E \"Am\"F {g}G {/ag}A (B c) T d H e | % comment C D E\n"
             "u f v g \\\n"
             "w: lyr-ics here a b c\n"
             "W: more words C D E\n"
             "\"^annotation with C D\" !>! a !fermata! b |]\n", &s);
    static const uint8_t p[] = {60, 62, 64, 65, 67, 69, 71, 72, 74, 76, 77, 79, 81, 83};
    expect_pitches(&s, p, sizeof(p));
    TEST_ASSERT_EQUAL_STRING("Test", s.title);
    song_free(&s);

    parse_ok("X:1\r\nK:C\r\nC D\r\n", &s);                     // CRLF line ends
    TEST_ASSERT_EQUAL_UINT32(2, s.n_notes);
    song_free(&s);
}

static void test_tune_selection(void)
{
    song_t s;
    parse_ok("Some text C D E before the tune\nK:G\n\nX:1\nT:First\nK:C\nC\n\nX:2\nT:Second\nK:C\nD E\n", &s);
    TEST_ASSERT_EQUAL_UINT32(1, s.n_notes);
    TEST_ASSERT_EQUAL_UINT8(60, s.notes[0].pitch);
    TEST_ASSERT_EQUAL_STRING("First", s.title);
    song_free(&s);

    parse_ok("T:No number\nK:C\nC D\n", &s);                   // no X: at all
    TEST_ASSERT_EQUAL_UINT32(2, s.n_notes);
    TEST_ASSERT_EQUAL_STRING("No number", s.title);
    song_free(&s);

    parse_ok("X:1\nK:C\nC D :|\nA:|\n", &s);                   // "A:|" is music, not the A: field
    TEST_ASSERT_EQUAL_UINT32(6, s.n_notes);                   // C D C D A A
    TEST_ASSERT_EQUAL_UINT8(69, s.notes[5].pitch);
    song_free(&s);
}

// ---------------------------------------------------------------- errors

static void test_errors(void)
{
    song_t s;
    song_status_t st;

    TEST_ASSERT_EQUAL(SONG_ERR_FORMAT, parse_st("", 0, &s, &st));
    TEST_ASSERT_EQUAL(SONG_ERR_FORMAT, st.code);
    TEST_ASSERT_EQUAL(0, s.n_notes);
    TEST_ASSERT_NULL(s.notes);

    TEST_ASSERT_EQUAL(SONG_ERR_FORMAT, parse("X:1\nT:No key\nC D E\n", &s));
    TEST_ASSERT_EQUAL(SONG_ERR_FORMAT, parse("just some text\n", &s));
    TEST_ASSERT_EQUAL(SONG_ERR_FORMAT, song_parse_abc(NULL, 10, &s, NULL));

    const char *rests = "X:1\nK:C\n| z4 | Z2 |\n";
    TEST_ASSERT_EQUAL(SONG_ERR_EMPTY, parse_st(rests, strlen(rests), &s, &st));
    TEST_ASSERT_EQUAL(SONG_ERR_EMPTY, st.code);
    TEST_ASSERT_EQUAL(SONG_ERR_EMPTY, parse("X:1\nK:C\n", &s));
    TEST_ASSERT_NULL(s.notes);

    const char *long_note = "X:1\nT:t\nK:C\nC D\nE F C99999999999\nG\n";
    TEST_ASSERT_EQUAL(SONG_ERR_UNSUPPORTED, parse_st(long_note, strlen(long_note), &s, &st));
    TEST_ASSERT_EQUAL(SONG_ERR_UNSUPPORTED, st.code);
    TEST_ASSERT_EQUAL(5, st.line);
    TEST_ASSERT_TRUE(strlen(st.msg) > 0);
    TEST_ASSERT_EQUAL(0, s.n_notes);
    TEST_ASSERT_NULL(s.notes);

    // Line numbers count from the top of the file, text before X: included
    const char *voices = "intro\n\nX:1\nK:C\nV:1\nC\nV:2\nC\nV:3\nV:4\nV:5\nV:6\nV:7\nV:8\nV:9\n"
                         "V:10\nV:11\nV:12\nV:13\nV:14\nV:15\nV:16\nV:17\nC\n";
    TEST_ASSERT_EQUAL(SONG_ERR_UNSUPPORTED, parse_st(voices, strlen(voices), &s, &st));
    TEST_ASSERT_EQUAL(23, st.line);

    TEST_ASSERT_EQUAL(SONG_ERR_TOO_BIG, parse("X:1\nK:C\nZ999999 Z999999\n", &s));
}

static void test_too_many_notes(void)
{
    size_t n = SONG_MAX_NOTES + 1;
    char *buf = malloc(16 + 2 * n);
    TEST_ASSERT_NOT_NULL(buf);
    strcpy(buf, "X:1\nK:C\n");
    size_t len = strlen(buf);
    for (size_t i = 0; i < n; i++) {
        buf[len++] = 'C';
        buf[len++] = ' ';
    }
    song_t s;
    song_status_t st;
    TEST_ASSERT_EQUAL(SONG_ERR_TOO_BIG, parse_st(buf, len, &s, &st));
    TEST_ASSERT_EQUAL(3, st.line);
    TEST_ASSERT_NULL(s.notes);

    // Exactly at the cap is fine; a repeat then overflows during expansion
    TEST_ASSERT_EQUAL(SONG_OK, parse_st(buf, len - 2, &s, NULL));
    TEST_ASSERT_EQUAL_UINT32(SONG_MAX_NOTES, s.n_notes);
    song_free(&s);
    buf[len - 2] = ':';
    buf[len - 1] = '|';
    TEST_ASSERT_EQUAL(SONG_ERR_TOO_BIG, parse_st(buf, len, &s, NULL));
    TEST_ASSERT_NULL(s.notes);
    free(buf);
}

// ---------------------------------------------------------------- doc examples

static const char twinkle[] =
    "X:1\n"
    "T:Twinkle, Twinkle, Little Star\n"
    "M:4/4\n"
    "L:1/4\n"
    "Q:1/4=100\n"
    "K:C\n"
    "C C G G | A A G2 | F F E E | D D C2 |\n"
    "G G F F | E E D2 | G G F F | E E D2 |\n"
    "C C G G | A A G2 | F F E E | D D C2 |]\n";

static const char minuet[] =
    "X:1\n"
    "T:Minuet in G (opening)\n"
    "M:3/4\n"
    "L:1/8\n"
    "Q:1/4=100\n"
    "K:G\n"
    "V:1 clef=treble\n"
    "d2 G A B c | d2 G2 G2 | e2 c d e f | g2 G2 G2 |\n"
    "V:2 clef=bass\n"
    "[G,B,D]4 A,2 | B,6 | C6 | B,6 |\n";

static void test_doc_twinkle(void)
{
    song_t s;
    parse_ok(twinkle, &s);
    TEST_ASSERT_EQUAL_STRING("Twinkle, Twinkle, Little Star", s.title);
    TEST_ASSERT_EQUAL_UINT32(42, s.n_notes);
    static const uint8_t first[] = {60, 60, 67, 67, 69, 69, 67};
    for (int i = 0; i < 7; i++) TEST_ASSERT_EQUAL_UINT8(first[i], s.notes[i].pitch);
    TEST_ASSERT_EQUAL_UINT32(480, s.notes[0].dur);
    TEST_ASSERT_EQUAL_UINT32(960, s.notes[6].dur);
    TEST_ASSERT_EQUAL_UINT32(12 * 1920, s.length);
    TEST_ASSERT_EQUAL_UINT32(12 * song_ticks_per_bar(&s), s.length);
    TEST_ASSERT_EQUAL_UINT32(600000, s.tempo_us);
    TEST_ASSERT_EQUAL_UINT8(60, s.notes[41].pitch);
    TEST_ASSERT_EQUAL_UINT32(11 * 1920 + 960, s.notes[41].start);
    for (uint32_t i = 0; i < s.n_notes; i++) TEST_ASSERT_EQUAL_UINT8(STAFF_TREBLE, s.notes[i].staff);
    song_free(&s);
}

static void test_doc_minuet(void)
{
    song_t s;
    parse_ok(minuet, &s);
    TEST_ASSERT_EQUAL_STRING("Minuet in G (opening)", s.title);
    TEST_ASSERT_EQUAL_UINT8(3, s.ts_num);
    TEST_ASSERT_EQUAL_UINT8(4, s.ts_den);
    TEST_ASSERT_EQUAL_INT8(1, s.key_fifths);
    TEST_ASSERT_EQUAL_UINT32(23, s.n_notes);
    uint32_t treble = 0, bass = 0;
    for (uint32_t i = 0; i < s.n_notes; i++) {
        if (s.notes[i].staff == STAFF_BASS) bass++;
        else treble++;
    }
    TEST_ASSERT_EQUAL_UINT32(16, treble);
    TEST_ASSERT_EQUAL_UINT32(7, bass);
    // Bar 1: the chord and d2 start together
    TEST_ASSERT_EQUAL_UINT8(STAFF_BASS, note_at(&s, 0, 55)->staff);
    TEST_ASSERT_EQUAL_UINT32(960, note_at(&s, 0, 59)->dur);
    TEST_ASSERT_EQUAL_UINT8(STAFF_BASS, note_at(&s, 0, 62)->staff);
    TEST_ASSERT_EQUAL_UINT8(STAFF_TREBLE, note_at(&s, 0, 74)->staff);
    TEST_ASSERT_NOT_NULL(note_at(&s, 960, 57));              // A,2
    TEST_ASSERT_NOT_NULL(note_at(&s, 1200, 72));             // c (natural in G)
    // Bars 2-4 line up in both hands
    for (uint32_t bar = 1; bar < 4; bar++) {
        static const uint8_t rh[] = {0, 74, 76, 79}, lh[] = {0, 59, 60, 59};
        const song_note_t *r = note_at(&s, bar * 1440, rh[bar]);
        const song_note_t *l = note_at(&s, bar * 1440, lh[bar]);
        TEST_ASSERT_NOT_NULL(r);
        TEST_ASSERT_NOT_NULL(l);
        TEST_ASSERT_EQUAL_UINT8(STAFF_TREBLE, r->staff);
        TEST_ASSERT_EQUAL_UINT8(STAFF_BASS, l->staff);
        TEST_ASSERT_EQUAL_UINT32(1440, l->dur);
    }
    TEST_ASSERT_NOT_NULL(note_at(&s, 4080, 78));             // f is F# in G
    TEST_ASSERT_EQUAL_UINT32(4 * 1440, s.length);
    song_free(&s);
}

// ---------------------------------------------------------------- robustness

static uint32_t rng_next(uint32_t *x)
{
    *x ^= *x << 13;
    *x ^= *x >> 17;
    *x ^= *x << 5;
    return *x;
}

// Parses and, when it succeeds, checks the model invariants
static void check_any(const char *buf, size_t len)
{
    song_t s;
    song_status_t st;
    song_err_t e = song_parse_abc(buf, len, &s, &st);
    TEST_ASSERT_EQUAL(e, st.code);
    if (e != SONG_OK) {
        TEST_ASSERT_NULL(s.notes);
        TEST_ASSERT_EQUAL_UINT32(0, s.n_notes);
        TEST_ASSERT_TRUE(st.line >= 0);
        return;
    }
    TEST_ASSERT_TRUE(s.n_notes > 0 && s.n_notes <= SONG_MAX_NOTES);
    for (uint32_t i = 0; i < s.n_notes; i++) {
        const song_note_t *n = &s.notes[i];
        TEST_ASSERT_TRUE(n->pitch <= 127);
        TEST_ASSERT_TRUE(n->dur > 0);
        TEST_ASSERT_TRUE(n->start + n->dur <= s.length);
        TEST_ASSERT_TRUE(n->staff == STAFF_TREBLE || n->staff == STAFF_BASS);
        TEST_ASSERT_TRUE(n->accidental == SONG_ACC_NONE || (n->accidental >= -2 && n->accidental <= 2));
        if (i) TEST_ASSERT_TRUE(s.notes[i - 1].start <= n->start);
    }
    song_free(&s);
}

static void test_fuzz_random(void)
{
    static const char alphabet[] = "ABCDEFGabcdefgzxZX^_=,'/0123456789|:[]()<>-{}\"!+.~&%\\ \n\t"
                                   "KLMQVTwHPSuv#;*$`yJ";
    uint32_t seed = 12345;
    char *buf = malloc(4096);
    TEST_ASSERT_NOT_NULL(buf);
    for (int iter = 0; iter < 3000; iter++) {
        size_t len = rng_next(&seed) % 600;
        size_t pre = 0;
        uint32_t mode = rng_next(&seed) % 3;
        if (mode != 0) {               // a valid header so the body parser gets exercised
            static const char *hdr[] = {"X:1\nK:C\n", "X:1\nM:6/8\nL:1/16\nK:F#m\nV:1\n", "K:Bb\n"};
            const char *h = hdr[rng_next(&seed) % 3];
            pre = strlen(h);
            memcpy(buf, h, pre);
        }
        for (size_t i = 0; i < len; i++) {
            buf[pre + i] = mode == 2 ? (char)(rng_next(&seed) & 0xff)
                                     : alphabet[rng_next(&seed) % (sizeof(alphabet) - 1)];
        }
        check_any(buf, pre + len);
    }
    free(buf);
}

static void test_fuzz_truncated(void)
{
    const char *tunes[] = {twinkle, minuet,
                           "X:1\nK:D\n|: (3d^ef [g2b2]- [gb] \"A\"a>g !p!f<e :|1 d4 :|2 {e}d2 z2 |]\n"
                           "V:2 bass\n[V:3] Z2 | [K:Eb] [L:1/4] B,,- | B,, & C |\n"};
    for (size_t t = 0; t < 3; t++) {
        size_t n = strlen(tunes[t]);
        for (size_t len = 0; len <= n; len++) {
            char *buf = malloc(len ? len : 1);
            memcpy(buf, tunes[t], len);
            check_any(buf, len);
            // Same prefix with one byte flipped
            if (len) {
                buf[len / 2] ^= 0x5a;
                check_any(buf, len);
            }
            free(buf);
        }
    }
}

static void test_hostile_numbers(void)
{
    static const char *cases[] = {
        "X:1\nK:C\nC/////////////////////////////////////////////////// D\n",
        "X:1\nK:C\nC99999999999999999/99999999999999999999 D\n",
        "X:1\nK:C\n(999999999 C D E (0 C (1 C (3:0:0 C (3:99999:99999 C\n",
        "X:1\nK:C\nC>>>>>>>>>>>>>>>>>>>D<<<<<<<<<<<<<<<<<<<<<E\n",
        "X:1\nM:99999999999/99999999999\nL:9999999999/0\nQ:0/0=0\nK:C\nC\n",
        "X:1\nM:255/1\nL:64/1\nK:C\nC1000000\n",
        "X:1\nL:64\nK:C\n(3:64:64 C1000000/1 D\n",
        "X:1\nK:C\n[1,2,3-9999999999 C :|:::|:|::|[2 D |1 E :|2 F ::::::\n",
        "X:1\nK:C\n[[[[[[[[[[[[[[CEGcegc'e'g'c''e''g''CEGceg]]]]]] [ [V: [K: [L:",
        "X:1\nK:C\n\"unterminated chord symbol C D E\n{grace C D E\n!deco C D\n+deco C\n",
        "X:1\nK:C\nV:\nV: \n[V:]C\nK:clef=bass\nK:Hp\nK:Q#\nK:H\nK:G#m dorian clef=\nC\n",
        "X:1\nQ:1/4 1/4 1/4 1/4 1/4 1/4 1/4 1/4 1/4 1/4 1/4=60\nK:C\nC\n",
        "X:1\nK:C\n& & & C & D | & E -- - > < & |\n",
        "X:1\nK:C\nZ9999999999\n",
        "X:1\nK:C\n|: C :| :| :| :| :| :| [2 [2 [1 [1 :| D\n",
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        size_t n = strlen(cases[i]);
        char *buf = malloc(n);
        memcpy(buf, cases[i], n);
        check_any(buf, n);
        free(buf);
    }
}

// Key modifiers: "exp" (only the listed ones) and explicit accidentals
static void test_key_modifiers(void)
{
    song_t s;
    parse_ok("X:1\nK:D exp _b\nF C B c\n", &s);       // only Bb: F and C natural
    static const uint8_t a[] = {65, 60, 70, 72};
    expect_pitches(&s, a, sizeof(a));
    song_free(&s);
    parse_ok("X:1\nK:Am ^g\nG A g\n", &s);            // harmonic minor: G#
    static const uint8_t b[] = {68, 69, 80};
    expect_pitches(&s, b, sizeof(b));
    song_free(&s);
    parse_ok("X:1\nK:G =f clef=bass\nF,\n", &s);       // natural F, and the clef still read
    TEST_ASSERT_EQUAL_UINT8(53, s.notes[0].pitch);
    TEST_ASSERT_EQUAL_UINT8(STAFF_BASS, s.notes[0].staff);
    song_free(&s);
    // Spelled as the key says: C# in D minor (not Db), Bb with "exp _b" (not A#)
    parse_ok("X:1\nK:Dm ^c\nc\n", &s);
    TEST_ASSERT_EQUAL_UINT8(73, s.notes[0].pitch);
    TEST_ASSERT_EQUAL_INT8(1, s.notes[0].accidental);
    notation_pos_t c = notation_place(s.notes[0].pitch, STAFF_TREBLE, s.key_fifths, s.notes[0].accidental);
    notation_pos_t c_nat = notation_place(72, STAFF_TREBLE, 0, SONG_ACC_NONE);
    TEST_ASSERT_EQUAL_INT(c_nat.step, c.step);
    song_free(&s);
    parse_ok("X:1\nK:D exp _b\nB\n", &s);
    TEST_ASSERT_EQUAL_INT8(-1, s.notes[0].accidental);
    song_free(&s);
}

// A K: line in the body before any voice is chosen is every voice's key; after a V:
// it belongs to that voice only (like abcm2ps); an inline [K:] too
static void test_body_key_change(void)
{
    song_t s;
    parse_ok("X:1\nT:t\nK:C\nK:G\nV:1\nF|\nV:2\nF,|\n", &s);
    int sharp = 0;
    for (uint32_t i = 0; i < s.n_notes; i++) sharp += s.notes[i].pitch % 12 == 6;
    TEST_ASSERT_EQUAL_INT(2, sharp);
    song_free(&s);
    // Voice 2's own K:C must not undo voice 1's Bb
    parse_ok("X:1\nK:C\nV:1\nK:Bb\nB|\nV:2\nK:C\nC,|\nV:1\nB|\n", &s);
    int flats = 0;
    for (uint32_t i = 0; i < s.n_notes; i++) flats += s.notes[i].pitch == 70;
    TEST_ASSERT_EQUAL_INT(2, flats);
    song_free(&s);
    parse_ok("X:1\nK:C\nV:1\nF|\nV:2\nF,|\n[V:1][K:G]F|\n[V:2]F,|\n", &s);
    sharp = 0;
    for (uint32_t i = 0; i < s.n_notes; i++) sharp += s.notes[i].pitch % 12 == 6;
    TEST_ASSERT_EQUAL_INT(1, sharp);
    song_free(&s);
}

// '%' starts a comment, but not as "\%" and not inside quotes
static void test_percent(void)
{
    song_t s;
    parse_ok("X:1\nT:100\\% fun\nK:C\n\"50%\" C D % a comment\nE\n", &s);
    TEST_ASSERT_EQUAL_STRING("100% fun", s.title);
    static const uint8_t p[] = {60, 62, 64};
    expect_pitches(&s, p, sizeof(p));
    song_free(&s);
}

void run_abc_tests(void)
{
    RUN_TEST(test_header_defaults);
    RUN_TEST(test_unit_length_default);
    RUN_TEST(test_tempo);
    RUN_TEST(test_title);
    RUN_TEST(test_pitch_octaves);
    RUN_TEST(test_key_signatures);
    RUN_TEST(test_key_applies_to_pitches);
    RUN_TEST(test_accidental_propagation);
    RUN_TEST(test_explicit_natural);
    RUN_TEST(test_carried_accidental_spelling);
    RUN_TEST(test_pickup_bar_offset);
    RUN_TEST(test_key_forms);
    RUN_TEST(test_key_modifiers);
    RUN_TEST(test_body_key_change);
    RUN_TEST(test_percent);
    RUN_TEST(test_lengths);
    RUN_TEST(test_rests);
    RUN_TEST(test_chords);
    RUN_TEST(test_ties);
    RUN_TEST(test_broken_rhythm);
    RUN_TEST(test_tuplets);
    RUN_TEST(test_repeats);
    RUN_TEST(test_repeat_many_endings);
    RUN_TEST(test_repeat_marker_cap);
    RUN_TEST(test_blank_lines);
    RUN_TEST(test_bar_lines);
    RUN_TEST(test_two_voices);
    RUN_TEST(test_voice_overlay);
    RUN_TEST(test_inline_fields);
    RUN_TEST(test_ignored_constructs);
    RUN_TEST(test_tune_selection);
    RUN_TEST(test_errors);
    RUN_TEST(test_too_many_notes);
    RUN_TEST(test_doc_twinkle);
    RUN_TEST(test_doc_minuet);
    RUN_TEST(test_fuzz_random);
    RUN_TEST(test_fuzz_truncated);
    RUN_TEST(test_hostile_numbers);
}
