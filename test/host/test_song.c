// Song model: storage, ordering, timing helpers
#include "unity.h"
#include "song.h"
#include "tests.h"

static void add(song_t *s, uint32_t start, uint32_t dur, uint8_t pitch)
{
    song_note_t n = {.start = start, .dur = dur, .pitch = pitch, .vel = 80, .accidental = SONG_ACC_NONE};
    TEST_ASSERT_TRUE(song_add_note(s, &n));
}

static void test_defaults(void)
{
    song_t s;
    song_init(&s);
    TEST_ASSERT_EQUAL_UINT32(500000, s.tempo_us);
    TEST_ASSERT_EQUAL_UINT8(4, s.ts_num);
    TEST_ASSERT_EQUAL_UINT8(4, s.ts_den);
    TEST_ASSERT_EQUAL_UINT32(0, s.n_notes);
    song_free(&s);
}

static void test_sorted_and_length(void)
{
    song_t s;
    song_init(&s);
    add(&s, 960, 480, 64);
    add(&s, 0, 480, 67);
    add(&s, 0, 960, 60);
    song_finish(&s);
    TEST_ASSERT_EQUAL_UINT32(3, s.n_notes);
    TEST_ASSERT_EQUAL_UINT8(60, s.notes[0].pitch);
    TEST_ASSERT_EQUAL_UINT8(67, s.notes[1].pitch);
    TEST_ASSERT_EQUAL_UINT8(64, s.notes[2].pitch);
    TEST_ASSERT_EQUAL_UINT32(1440, s.length);
    song_free(&s);
}

static void test_grows_and_caps(void)
{
    song_t s;
    song_init(&s);
    song_note_t n = {.dur = 10, .pitch = 60, .vel = 80};
    for (uint32_t i = 0; i < SONG_MAX_NOTES; i++) {
        n.start = i * 10;
        TEST_ASSERT_TRUE(song_add_note(&s, &n));
    }
    TEST_ASSERT_FALSE(song_add_note(&s, &n));
    TEST_ASSERT_EQUAL_UINT32(SONG_MAX_NOTES, s.n_notes);
    song_free(&s);
    TEST_ASSERT_NULL(s.notes);
}

static void test_timing(void)
{
    song_t s;
    song_init(&s);
    TEST_ASSERT_EQUAL_UINT32(1920, song_ticks_per_bar(&s));        // 4/4
    s.ts_num = 3;
    TEST_ASSERT_EQUAL_UINT32(1440, song_ticks_per_bar(&s));        // 3/4
    s.ts_num = 6; s.ts_den = 8;
    TEST_ASSERT_EQUAL_UINT32(1440, song_ticks_per_bar(&s));        // 6/8
    TEST_ASSERT_EQUAL_UINT32(500, song_ticks_to_ms(&s, SONG_PPQ, 1.0f));   // 120 bpm
    TEST_ASSERT_EQUAL_UINT32(1000, song_ticks_to_ms(&s, SONG_PPQ, 0.5f));  // half speed
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 120.0f, song_bpm(&s));
    song_free(&s);
}

static void add_staff(song_t *s, uint32_t start, uint32_t dur, uint8_t pitch, uint8_t staff)
{
    song_note_t n = {.start = start, .dur = dur, .pitch = pitch, .vel = 80, .staff = staff,
                     .accidental = SONG_ACC_NONE};
    TEST_ASSERT_TRUE(song_add_note(s, &n));
}

static void test_level(void)
{
    song_t s;
    song_init(&s);
    TEST_ASSERT_EQUAL_INT(1, song_level(&s));                  // empty
    for (int i = 0; i < 12; i++) add_staff(&s, (uint32_t)i * 480, 480, (uint8_t)(64 - i % 3 * 2), STAFF_TREBLE);
    song_finish(&s);
    TEST_ASSERT_EQUAL_INT(1, song_level(&s));                  // Hot Cross Buns-like
    add_staff(&s, 0, 960, 48, STAFF_BASS);                           // a left hand
    song_finish(&s);
    TEST_ASSERT_EQUAL_INT(2, song_level(&s));
    for (int i = 0; i < 8; i++) add_staff(&s, 6000 + (uint32_t)i * 120, 120, (uint8_t)(70 + i), STAFF_TREBLE);
    song_finish(&s);
    TEST_ASSERT_EQUAL_INT(3, song_level(&s));                  // + wide range + sixteenths
    song_free(&s);

    song_init(&s);
    for (int i = 0; i < 4; i++) add_staff(&s, (uint32_t)i * 480, 480, 60, STAFF_TREBLE);
    s.tempo_us = 400000;                                       // 150 bpm
    song_finish(&s);
    TEST_ASSERT_EQUAL_INT(2, song_level(&s));
    song_free(&s);
}

void run_song_tests(void)
{
    RUN_TEST(test_level);
    RUN_TEST(test_defaults);
    RUN_TEST(test_sorted_and_length);
    RUN_TEST(test_grows_and_caps);
    RUN_TEST(test_timing);
}
