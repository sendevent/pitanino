// Practice history lines: round trip, sanitising, malformed input
#include <string.h>
#include "unity.h"
#include "history.h"
#include "tests.h"

static void test_round_trip(void)
{
    history_rec_t r = {.seq = 42, .mode = PRACTICE_TRAIN, .accuracy = 93, .timing_ms = -1, .duration_pct = 81,
                       .tempo_bpm = 88, .keys = 120, .elapsed_s = 95, .best_streak = 23, .score = 0,
                       .time = 1792042902, .early = 4, .on_time = 44, .late = 6, .dur_short = 3, .dur_good = 46,
                       .dur_long = 5, .level = -1, .profile = 2};
    strcpy(r.song, "ode_to_joy.abc");
    strcpy(r.player, "Anna M.");
    char line[HISTORY_LINE_MAX];
    size_t n = history_format(line, sizeof(line), &r);
    TEST_ASSERT_EQUAL_STRING("42;2;ode_to_joy.abc;93;-1;81;88;120;95;23;0;1792042902;4;44;6;3;46;5;-1;Anna M.;2\n", line);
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
    // Lines of older firmware end after the score: the newer fields read as 0
    TEST_ASSERT_TRUE(history_parse("1;1;s;1;1;1;1;1;1;1;7\n", 22, &r));
    TEST_ASSERT_EQUAL_UINT32(7, r.score);
    TEST_ASSERT_EQUAL_UINT32(0, r.time);
    TEST_ASSERT_EQUAL_UINT16(0, r.dur_long);
    // Lines without level and player (before them): a game's level is unknown, not
    // guessed (it must not land in a level's records)
    TEST_ASSERT_TRUE(history_parse("1;3;s;1;1;1;1;1;1;1;1;9;1;2;3;4;5;6", strlen("1;3;s;1;1;1;1;1;1;1;1;9;1;2;3;4;5;6"), &r));
    TEST_ASSERT_EQUAL_INT8(-1, r.level);
    TEST_ASSERT_EQUAL_STRING("", r.player);
    TEST_ASSERT_TRUE(history_parse("1;1;s;1;1;1;1;1;1;1;1;9;1;2;3;4;5;6", strlen("1;1;s;1;1;1;1;1;1;1;1;9;1;2;3;4;5;6"), &r));
    TEST_ASSERT_EQUAL_INT8(-1, r.level);
    // Level and player, then fields added by newer firmware are ignored
    const char *newer = "1;3;s;1;1;1;1;1;1;1;1;9;1;2;3;4;5;6;2;Bo;x;y";
    TEST_ASSERT_TRUE(history_parse(newer, strlen(newer), &r));
    TEST_ASSERT_EQUAL_UINT32(9, r.time);
    TEST_ASSERT_EQUAL_UINT16(6, r.dur_long);
    TEST_ASSERT_EQUAL_INT8(2, r.level);
    TEST_ASSERT_EQUAL_STRING("Bo", r.player);
    TEST_ASSERT_EQUAL_INT8(-1, r.profile);
    // The profile after the player; an older line has none
    const char *prof = "1;3;s;1;1;1;1;1;1;1;1;9;1;2;3;4;5;6;2;Bo;3";
    TEST_ASSERT_TRUE(history_parse(prof, strlen(prof), &r));
    TEST_ASSERT_EQUAL_INT8(3, r.profile);
    TEST_ASSERT_TRUE(history_parse("1;3;s;1;1;1;1;1;1;1;1;9;1;2;3;4;5;6;2;Bo", strlen("1;3;s;1;1;1;1;1;1;1;1;9;1;2;3;4;5;6;2;Bo"), &r));
    TEST_ASSERT_EQUAL_INT8(-1, r.profile);
    // An empty player is fine
    TEST_ASSERT_TRUE(history_parse("1;3;s;1;1;1;1;1;1;1;1;9;1;2;3;4;5;6;0;", strlen("1;3;s;1;1;1;1;1;1;1;1;9;1;2;3;4;5;6;0;"), &r));
    TEST_ASSERT_EQUAL_INT8(0, r.level);
    // Cut short or out of range
    const char *cut[] = {"1;1;s;1;1;1;1;1;1;1;1;9", "1;1;s;1;1;1;1;1;1;1;1;9;1;2;3;4;5", "1;1;s;1;1;1;1;1;1;1;1;",
                         "1;1;s;1;1;1;1;1;1;1;1;9;1;2;3;4;5;70000", "1;1;s;1;1;1;1;1;1;1;1;-9;1;2;3;4;5;6",
                         "1;3;s;1;1;1;1;1;1;1;1;9;1;2;3;4;5;6;16;x", "1;3;s;1;1;1;1;1;1;1;1;9;1;2;3;4;5;6;1",
                         "1;3;s;1;1;1;1;1;1;1;1;9;1;2;3;4;5;6;1;12345678901234567"};
    for (size_t i = 0; i < sizeof(cut) / sizeof(cut[0]); i++) {
        TEST_ASSERT_FALSE_MESSAGE(history_parse(cut[i], strlen(cut[i]), &r), cut[i]);
    }
}

// A Beetles round: mode 4, its level up to 15, no song
static void test_beetles_line(void)
{
    history_rec_t r = {.seq = 3, .mode = HISTORY_MODE_BEETLES, .accuracy = 95, .timing_ms = 900, .duration_pct = -1,
                       .tempo_bpm = -1, .keys = 22, .elapsed_s = 40, .best_streak = 12, .level = 7};
    char line[HISTORY_LINE_MAX];
    TEST_ASSERT_TRUE(history_format(line, sizeof(line), &r) > 0);
    history_rec_t back;
    TEST_ASSERT_TRUE(history_parse(line, strlen(line), &back));
    TEST_ASSERT_EQUAL_UINT8(HISTORY_MODE_BEETLES, back.mode);
    TEST_ASSERT_EQUAL_INT8(7, back.level);
    r.mode = HISTORY_MODE_COUNT;
    TEST_ASSERT_EQUAL_size_t(0, history_format(line, sizeof(line), &r));
}

static void test_player_names(void)
{
    history_rec_t r = {.mode = PRACTICE_GAME, .level = 2};
    history_set_player(&r, "Ana;\x01Lee\xd0\x90");
    TEST_ASSERT_EQUAL_STRING("Ana__Lee__", r.player);
    history_set_player(&r, "ABCDEFGHIJKLMNOPQRSTU");
    TEST_ASSERT_EQUAL_STRING("ABCDEFGHIJKLMNOP", r.player);
    char line[HISTORY_LINE_MAX];
    TEST_ASSERT_TRUE(history_format(line, sizeof(line), &r) > 0);
    history_rec_t back;
    TEST_ASSERT_TRUE(history_parse(line, strlen(line), &back));
    TEST_ASSERT_EQUAL_STRING("ABCDEFGHIJKLMNOP", back.player);
    TEST_ASSERT_EQUAL_INT8(2, back.level);
    // A name with the separator cannot be written (it would break the line)
    strcpy(r.player, "a;b");
    TEST_ASSERT_EQUAL_size_t(0, history_format(line, sizeof(line), &r));
}

static void test_from_run_counts(void)
{
    song_t s;
    song_init(&s);
    for (int i = 0; i < 3; i++) {
        song_note_t note = {.start = (uint32_t)i * 480, .dur = 480, .pitch = (uint8_t)(60 + i), .vel = 80,
                            .accidental = SONG_ACC_NONE};
        song_add_note(&s, &note);
    }
    song_finish(&s);
    practice_t p;
    practice_cfg_t c = practice_default_cfg(PRACTICE_FOLLOW);
    c.wait_for_notes = false;
    c.lead_in_ms = 0;
    practice_start(&p, &s, &c, 0);
    practice_note_on(&p, 60, 80, 0);            // on time
    practice_note_off(&p, 60, 340);
    practice_note_on(&p, 61, 80, 500 - 150);    // early
    practice_note_off(&p, 61, 900);
    practice_note_on(&p, 62, 80, 1000 + 120);   // late, too long
    practice_note_off(&p, 62, 2500);
    practice_tick(&p, 3000);
    history_rec_t r;
    history_from_run(&r, 1, "x", &p);
    TEST_ASSERT_EQUAL_UINT16(1, r.early);
    TEST_ASSERT_EQUAL_UINT16(1, r.on_time);
    TEST_ASSERT_EQUAL_UINT16(1, r.late);
    TEST_ASSERT_EQUAL_UINT16(p.stats.dur_short, r.dur_short);
    TEST_ASSERT_EQUAL_UINT16(p.stats.dur_good, r.dur_good);
    TEST_ASSERT_EQUAL_UINT16(p.stats.dur_long, r.dur_long);
    TEST_ASSERT_EQUAL_UINT32(3, (uint32_t)r.dur_short + r.dur_good + r.dur_long);
    TEST_ASSERT_EQUAL_UINT32(0, r.time);
    practice_free(&p);
    song_free(&s);
}

static void test_medals(void)
{
    TEST_ASSERT_EQUAL_INT(0, history_medals(-1));
    TEST_ASSERT_EQUAL_INT(0, history_medals(59));
    TEST_ASSERT_EQUAL_INT(1, history_medals(60));
    TEST_ASSERT_EQUAL_INT(2, history_medals(80));
    TEST_ASSERT_EQUAL_INT(2, history_medals(94));
    TEST_ASSERT_EQUAL_INT(3, history_medals(95));
    TEST_ASSERT_EQUAL_INT(3, history_medals(100));
}

static void test_days_and_week(void)
{
    TEST_ASSERT_EQUAL_INT32(0, history_day_number(1970, 1, 1));
    TEST_ASSERT_EQUAL_INT32(-1, history_day_number(1969, 12, 31));
    TEST_ASSERT_EQUAL_INT32(11016, history_day_number(2000, 2, 29));
    TEST_ASSERT_EQUAL_INT32(20741, history_day_number(2026, 10, 15));
    TEST_ASSERT_EQUAL_INT(3, history_weekday(0));                              // Thursday
    TEST_ASSERT_EQUAL_INT(3, history_weekday(history_day_number(2026, 10, 15)));   // Thursday
    TEST_ASSERT_EQUAL_INT(2, history_weekday(-1));                             // Wednesday
    int32_t today = history_day_number(2026, 10, 15);
    int32_t days[] = {today - 3, today - 2, today, today, today - 4, today + 1, today - 10};
    // Mon (12th), Tue (13th), Thu (15th); Sunday before, tomorrow and last week are out
    TEST_ASSERT_EQUAL_HEX8(0x0B, history_week_mask(days, 7, today));
    TEST_ASSERT_EQUAL_HEX8(0, history_week_mask(days, 0, today));
    // On Sunday the whole week counts
    int32_t sun = history_day_number(2026, 10, 18);
    int32_t d2[] = {sun, sun - 6};
    TEST_ASSERT_EQUAL_HEX8(0x41, history_week_mask(d2, 2, sun));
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
    RUN_TEST(test_player_names);
    RUN_TEST(test_beetles_line);
    RUN_TEST(test_from_run_counts);
    RUN_TEST(test_medals);
    RUN_TEST(test_days_and_week);
}
