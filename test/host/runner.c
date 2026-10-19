// Runs every test group. Each test_*.c file defines one run_*_tests() function.
#include "unity.h"
#include "tests.h"

void setUp(void) {}
void tearDown(void)
{
    practice_tests_cleanup();
}

int main(void)
{
    UNITY_BEGIN();
    run_song_tests();
    run_abc_tests();
    run_midi_tests();
    run_practice_tests();
    run_notation_tests();
    run_history_tests();
    run_touch_cal_tests();
    run_builtin_song_tests();
    run_i18n_tests();
    run_netutil_tests();
    run_pianobank_tests();
    run_usbmidi_tests();
    run_uiutil_tests();
    run_beetles_tests();
    run_course_tests();
    return UNITY_END();
}
