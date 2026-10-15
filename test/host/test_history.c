// Practice history lines: round trip, sanitising, malformed input
#include <string.h>
#include "unity.h"
#include "history.h"
#include "tests.h"

static void test_round_trip(void)
{
    history_rec_t r = {.seq = 42, .mode = PRACTICE_TRAIN, .accuracy = 93, .timing_ms = -1, .duration_pct = 81,
                       .tempo_bpm = 88, .keys = 120, .elapsed_s = 95, .best_streak = 23, .score = 0};
    strcpy(r.song, "ode_to_joy.abc");
    char line[HISTORY_LINE_MAX];
    size_t n = history_format(line, sizeof(line), &r);
    TEST_ASSERT_EQUAL_STRING("42;2;ode_to_joy.abc;93;-1;81;88;120;95;23;0\n", line);
    TEST_ASSERT_EQUAL_size_t(strlen(line), n);
    history_rec_t back;
    TEST_ASSERT_TRUE(history_parse(line, n, &back));
    TEST_ASSERT_EQUAL_MEMORY(&r, &back, sizeof(r));
}

static void test_from_run_sanitises_name(void)
{
    song_t s;
    song_init(&s);
    song_note_t note = {.start = 0, .dur = 480, .pitch = 60, .vel = 80, .accidental = SONG_ACC_NONE};
    song_add_note(&s, &note);
    song_finish(&s);
    practice_t p;
    practice_cfg_t c = practice_default_cfg(PRACTICE_GAME);
    c.lead_in_ms = 0;
    practice_start(&p, &s, &c, 0);
    practice_note_on(&p, 60, 80, 0);
    practice_note_off(&p, 60, 500);
    practice_tick(&p, 2000);
    history_rec_t r;
    history_from_run(&r, 7, "bad;name\nhere", &p);
    TEST_ASSERT_EQUAL_STRING("bad_name_here", r.song);
    TEST_ASSERT_EQUAL_UINT8(PRACTICE_GAME, r.mode);
    TEST_ASSERT_EQUAL_INT16(100, r.accuracy);
    TEST_ASSERT_EQUAL_INT16(0, r.timing_ms);
    TEST_ASSERT_EQUAL_UINT32(150, r.score);
    TEST_ASSERT_EQUAL_UINT32(2, r.elapsed_s);
    practice_free(&p);
    song_free(&s);
}

static void test_long_name_truncated(void)
{
    practice_t p;
    practice_cfg_t c = practice_default_cfg(PRACTICE_FREE);
    practice_start(&p, NULL, &c, 0);
    practice_stop(&p, 1000);
    history_rec_t r;
    history_from_run(&r, 1, "a_very_long_song_file_name_that_does_not_fit_anywhere.abc", &p);
    TEST_ASSERT_EQUAL_size_t(HISTORY_SONG_LEN - 1, strlen(r.song));
    TEST_ASSERT_EQUAL_INT16(-1, r.accuracy);
    history_from_run(&r, 1, NULL, &p);              // free play has no song
    TEST_ASSERT_EQUAL_STRING("", r.song);
    char line[HISTORY_LINE_MAX];
    history_rec_t back;
    TEST_ASSERT_TRUE(history_parse(line, history_format(line, sizeof(line), &r), &back));
    TEST_ASSERT_EQUAL_STRING("", back.song);
    practice_free(&p);
}

static void test_malformed(void)
{
    history_rec_t r;
    const char *bad[] = {
        "", "\n", "x;1;s;1;1;1;1;1;1;1;1", "1;9;s;1;1;1;1;1;1;1;1",          // mode out of range
        "1;1;s;1;1;1;1;1;1;1", "1;1;s;-5;1;1;1;1;1;1;1",
        "1;1;s;1;1;1;1;-1;1;1;1", "1;1;s;1;1;1;1;1;1;1;99999999999", "1;1;s;1;1;1;1;1;1;1;1x",
        "1;1;s;40000;1;1;1;1;1;1;1",
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        TEST_ASSERT_FALSE_MESSAGE(history_parse(bad[i], strlen(bad[i]), &r), bad[i]);
    }
    char longname[200] = "1;1;";
    memset(longname + 4, 'a', 100);
    strcpy(longname + 104, ";1;1;1;1;1;1;1;1");
    TEST_ASSERT_FALSE(history_parse(longname, strlen(longname), &r));
    // CRLF line ending is accepted
    TEST_ASSERT_TRUE(history_parse("1;1;s;1;1;1;1;1;1;1;1\r\n", 23, &r));
    // Fields added by newer firmware are ignored
    TEST_ASSERT_TRUE(history_parse("1;1;s;1;1;1;1;1;1;1;1;9;x", 25, &r));
}

static void test_utf8_and_control_chars(void)
{
    practice_t p;
    practice_cfg_t c = practice_default_cfg(PRACTICE_FREE);
    practice_start(&p, NULL, &c, 0);
    practice_stop(&p, 10);
    history_rec_t r;
    // 38 ASCII bytes then a 2-byte Cyrillic letter: it no longer fits in 39 and is dropped
    char name[64];
    memset(name, 'a', 38);
    strcpy(name + 38, "\xD0\x96xyz");
    history_from_run(&r, 1, name, &p);
    TEST_ASSERT_EQUAL_size_t(38, strlen(r.song));
    // A complete multi-byte character that fits is kept
    history_from_run(&r, 1, "\xD0\x96\xD0\x96", &p);
    TEST_ASSERT_EQUAL_STRING("\xD0\x96\xD0\x96", r.song);
    history_from_run(&r, 1, "a\tb\x01" "c", &p);
    TEST_ASSERT_EQUAL_STRING("a_b_c", r.song);
    // format refuses what parse would reject
    r.mode = 9;
    char line[HISTORY_LINE_MAX];
    TEST_ASSERT_EQUAL_size_t(0, history_format(line, sizeof(line), &r));
    r.mode = 1;
    r.accuracy = -300;
    history_rec_t back;
    TEST_ASSERT_TRUE(history_parse(line, history_format(line, sizeof(line), &r), &back));
    TEST_ASSERT_EQUAL_INT16(-1, back.accuracy);
    practice_free(&p);
}

static void test_format_too_small(void)
{
    history_rec_t r = {0};
    char tiny[8];
    TEST_ASSERT_EQUAL_size_t(0, history_format(tiny, sizeof(tiny), &r));
    TEST_ASSERT_EQUAL_STRING("", tiny);
}

void run_history_tests(void)
{
    RUN_TEST(test_round_trip);
    RUN_TEST(test_from_run_sanitises_name);
    RUN_TEST(test_long_name_truncated);
    RUN_TEST(test_malformed);
    RUN_TEST(test_format_too_small);
    RUN_TEST(test_utf8_and_control_chars);
}
