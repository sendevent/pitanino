// Screen helpers: names typed with the keys, stepper wrapping
#include "unity.h"
#include "uiutil.h"
#include "tests.h"

static void test_name_tidy(void)
{
    char out[17];
    uu_name_tidy("  ANNA  MARIA ", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Anna Maria", out);
    uu_name_tidy("bob", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Bob", out);
    uu_name_tidy("   ", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("", out);
    uu_name_tidy("ABCDEFGHIJKLMNOPQRST", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Abcdefghijklmnop", out);
    uu_name_tidy(NULL, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("", out);
}

static void test_name_for_keys(void)
{
    char out[17];
    uu_name_for_keys("Ana-2 Lee", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("ANA LEE", out);
    uu_name_for_keys(" McKay", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("MCKAY", out);
    uu_name_for_keys("", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("", out);
}

static void test_step_wrap(void)
{
    // Tempo 40..150 in 10s
    TEST_ASSERT_EQUAL_INT(110, uu_step_wrap(100, 1, 10, 40, 150));
    TEST_ASSERT_EQUAL_INT(150, uu_step_wrap(145, 1, 10, 40, 150));  // to the end first
    TEST_ASSERT_EQUAL_INT(40, uu_step_wrap(150, 1, 10, 40, 150));   // then around
    TEST_ASSERT_EQUAL_INT(40, uu_step_wrap(45, -1, 10, 40, 150));
    TEST_ASSERT_EQUAL_INT(150, uu_step_wrap(40, -1, 10, 40, 150));
    TEST_ASSERT_EQUAL_INT(40, uu_step_wrap(7, 0, 10, 40, 150));     // out of range: clamped
}

static void test_tick_pixels(void)
{
    // A quarter (SONG_PPQ) is 24 px: whole pixels, floor also below zero
    TEST_ASSERT_EQUAL_INT64(0, uu_tick_px(0, 24));
    TEST_ASSERT_EQUAL_INT64(24, uu_tick_px(SONG_PPQ, 24));
    TEST_ASSERT_EQUAL_INT64(0, uu_tick_px(19, 24));        // 19 * 24 / 480 = 0.95
    TEST_ASSERT_EQUAL_INT64(1, uu_tick_px(20, 24));
    TEST_ASSERT_EQUAL_INT64(-1, uu_tick_px(-1, 24));       // the lead-in: floor, not toward 0
    TEST_ASSERT_EQUAL_INT64(-1, uu_tick_px(-20, 24));
    TEST_ASSERT_EQUAL_INT64(-2, uu_tick_px(-21, 24));
    // 36 px per beat: exact where floating point would round (40 * 0.075 = 3)
    TEST_ASSERT_EQUAL_INT64(3, uu_tick_px(40, 36));
    for (int64_t t = -5000; t < 5000; t += 7) {
        int64_t px = uu_tick_px(t, 36);
        TEST_ASSERT_TRUE(px * SONG_PPQ <= t * 36 && (px + 1) * SONG_PPQ > t * 36);
    }
}

static void test_first_note(void)
{
    song_t s;
    song_init(&s);
    for (int i = 0; i < 6; i++) {
        song_note_t n = {.start = (uint32_t)i * 100, .dur = (uint32_t)(i == 3 ? 900 : 50), .pitch = 60, .vel = 80,
                         .accidental = SONG_ACC_NONE};
        TEST_ASSERT_TRUE(song_add_note(&s, &n));
    }
    song_finish(&s);
    TEST_ASSERT_EQUAL_UINT32(0, uu_first_note(&s, -50));
    TEST_ASSERT_EQUAL_UINT32(0, uu_first_note(&s, 0));
    TEST_ASSERT_EQUAL_UINT32(1, uu_first_note(&s, 1));
    TEST_ASSERT_EQUAL_UINT32(3, uu_first_note(&s, 300));
    TEST_ASSERT_EQUAL_UINT32(6, uu_first_note(&s, 501));
    TEST_ASSERT_EQUAL_UINT32(900, uu_longest_note(&s));
    TEST_ASSERT_EQUAL_UINT32(0, uu_first_note(NULL, 10));
    song_free(&s);
}

// The key strip moves by octaves just enough to show the next notes
static void test_strip_follow(void)
{
    TEST_ASSERT_EQUAL_INT(48, uu_strip_follow(48, 60, 64));     // shown: stays
    TEST_ASSERT_EQUAL_INT(60, uu_strip_follow(48, 87, 87));     // D#6 above C3..B5: up one
    TEST_ASSERT_EQUAL_INT(72, uu_strip_follow(48, 100, 100));
    TEST_ASSERT_EQUAL_INT(36, uu_strip_follow(48, 40, 40));     // down one
    TEST_ASSERT_EQUAL_INT(36, uu_strip_follow(48, 40, 90));     // wider: the lowest shows
    TEST_ASSERT_EQUAL_INT(48, uu_strip_follow(48, 1, 0));       // nothing to show
    TEST_ASSERT_EQUAL_INT(0, uu_strip_follow(12, 2, 2));
    TEST_ASSERT_EQUAL_INT(84, uu_strip_follow(48, 127, 127));
}

static void test_keyboard_shifted(void)
{
    TEST_ASSERT_FALSE(uu_keyboard_shifted(36));
    TEST_ASSERT_FALSE(uu_keyboard_shifted(64));
    TEST_ASSERT_FALSE(uu_keyboard_shifted(96));
    TEST_ASSERT_TRUE(uu_keyboard_shifted(35));
    TEST_ASSERT_TRUE(uu_keyboard_shifted(97));
}

void run_uiutil_tests(void)
{
    RUN_TEST(test_name_tidy);
    RUN_TEST(test_name_for_keys);
    RUN_TEST(test_step_wrap);
    RUN_TEST(test_tick_pixels);
    RUN_TEST(test_first_note);
    RUN_TEST(test_strip_follow);
    RUN_TEST(test_keyboard_shifted);
}
