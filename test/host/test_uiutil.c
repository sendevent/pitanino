#include <limits.h>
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

// The keyboard's lowest key follows keys that show it was shifted, by whole octaves
static void test_keyboard_follow(void)
{
    TEST_ASSERT_EQUAL_INT(36, uu_keyboard_follow(36, 36));      // C2..C6: no shift
    TEST_ASSERT_EQUAL_INT(36, uu_keyboard_follow(36, 84));
    TEST_ASSERT_EQUAL_INT(48, uu_keyboard_follow(36, 85));      // OCTAVE +
    TEST_ASSERT_EQUAL_INT(60, uu_keyboard_follow(36, 100));     // + twice
    TEST_ASSERT_EQUAL_INT(24, uu_keyboard_follow(36, 35));      // OCTAVE -
    TEST_ASSERT_EQUAL_INT(48, uu_keyboard_follow(48, 50));      // inside: stays
    TEST_ASSERT_EQUAL_INT(0, uu_keyboard_follow(36, 2));
    TEST_ASSERT_EQUAL_INT(72, uu_keyboard_follow(36, 127));
    TEST_ASSERT_EQUAL_INT(36, uu_keyboard_follow(40, -1));      // no key: the C below
}

// The leftmost white key tells the keyboard's shift; a later key beyond it, a change
static void test_offsets(void)
{
    TEST_ASSERT_EQUAL_INT(0, uu_start_offset(36));      // unshifted
    TEST_ASSERT_EQUAL_INT(12, uu_start_offset(24));     // shifted down one
    TEST_ASSERT_EQUAL_INT(-36, uu_start_offset(72));
    TEST_ASSERT_EQUAL_INT(36, uu_start_offset(0));
    TEST_ASSERT_EQUAL_INT(INT_MIN, uu_start_offset(38));   // not a C
    TEST_ASSERT_EQUAL_INT(INT_MIN, uu_start_offset(-1));
    TEST_ASSERT_EQUAL_INT(12, uu_offset_follow(12, 60));    // on the keyboard: stays
    TEST_ASSERT_EQUAL_INT(0, uu_offset_follow(12, 96));     // shifted up meanwhile
    TEST_ASSERT_EQUAL_INT(24, uu_offset_follow(12, 30));    // ... or down
    TEST_ASSERT_EQUAL_INT(5, uu_offset_follow(5, 200));
}

static void test_pot(void)
{
    // 47k track, 45k pull-up, 3300 mV: the top reads 3300 * 47 / 92 = 1686 mV
    float top = 47.0f / 45.0f;
    TEST_ASSERT_FLOAT_WITHIN(0.01f, top, uu_pot_ratio(1686, 3300));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, uu_pot_ratio(0, 3300));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, uu_pot_ratio(-5, 3300));
    TEST_ASSERT_TRUE(uu_pot_ratio(3000, 3300) < 0.0f);      // open: the wiper lifted
    TEST_ASSERT_TRUE(uu_pot_ratio(100, 0) < 0.0f);
    // Halfway along the track: R = 23.5k, 3300 * 23.5 / 68.5 = 1132 mV -> 0.5, linear in R
    float r = uu_pot_ratio(1132, 3300);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.5f, uu_pot_pos(r, top, false));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.5f, uu_pot_pos(r, top, true));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, uu_pot_pos(top * 1.2f, top, false));   // past the top
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, uu_pot_pos(top * 1.2f, top, true));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, uu_pot_pos(0.0f, top, true));
    // The top only rises, within the plausible range
    TEST_ASSERT_FLOAT_WITHIN(0.001f, UU_POT_TOP_MIN, uu_pot_learn(0.0f, 0.2f));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.2f, uu_pot_learn(1.0f, 1.2f));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, uu_pot_learn(1.0f, 0.8f));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, uu_pot_learn(1.0f, 3.0f));    // implausible: kept
}

static void test_knob(void)
{
    uu_knob_t k;
    uu_knob_init(&k);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.43f, uu_knob_step(&k, 0.43f));
    // What is left of a supply dip: +3 % for a while, then back; the output does not move
    for (int i = 0; i < 30; i++) TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.43f, uu_knob_step(&k, 0.46f));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.43f, uu_knob_step(&k, 0.43f));
    // A short spike past the wake threshold: too brief
    for (int i = 0; i < UU_KNOB_CONFIRM - 1; i++) TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.43f, uu_knob_step(&k, 0.60f));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.43f, uu_knob_step(&k, 0.43f));
    // A turn: past the threshold long enough, then followed exactly, also in small steps
    float x = 0.0f;
    for (int i = 0; i < UU_KNOB_CONFIRM; i++) x = uu_knob_step(&k, 0.55f);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.55f, x);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.57f, uu_knob_step(&k, 0.57f));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.58f, uu_knob_step(&k, 0.58f));
    // ... down to silence and up to full
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, uu_knob_step(&k, 0.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, uu_knob_step(&k, 1.0f));
    // Resting: after UU_KNOB_IDLE still reads it holds again
    for (int i = 0; i < UU_KNOB_IDLE; i++) uu_knob_step(&k, 1.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, uu_knob_step(&k, 0.95f));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, uu_knob_step(&k, 1.0f));
}

void run_uiutil_tests(void)
{
    RUN_TEST(test_name_tidy);
    RUN_TEST(test_name_for_keys);
    RUN_TEST(test_step_wrap);
    RUN_TEST(test_tick_pixels);
    RUN_TEST(test_first_note);
    RUN_TEST(test_keyboard_follow);
    RUN_TEST(test_offsets);
    RUN_TEST(test_pot);
    RUN_TEST(test_knob);
}
