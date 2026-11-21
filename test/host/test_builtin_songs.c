// Every built-in song (assets/songs) parses without errors, has notes and fits the
// keyboard's 49 keys (C2..C6) without an octave shift
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "unity.h"
#include "song.h"
#include "tests.h"

#define SONGS_DIR "../../assets/songs"

static void test_all_parse(void)
{
    DIR *d = opendir(SONGS_DIR);
    TEST_ASSERT_NOT_NULL_MESSAGE(d, "run from test/host");
    int n = 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.') continue;
        char path[512];
        snprintf(path, sizeof(path), "%s/%s", SONGS_DIR, e->d_name);
        FILE *f = fopen(path, "rb");
        TEST_ASSERT_NOT_NULL(f);
        static uint8_t buf[65536];
        size_t len = fread(buf, 1, sizeof(buf), f);
        fclose(f);
        song_t s;
        song_init(&s);
        song_status_t st;
        song_err_t err = song_parse(buf, len, &s, &st);
        char msg[400];
        snprintf(msg, sizeof(msg), "%s: line %d: %s", e->d_name, st.line, st.msg);
        TEST_ASSERT_EQUAL_INT_MESSAGE(SONG_OK, err, msg);
        TEST_ASSERT_TRUE_MESSAGE(s.n_notes > 0, e->d_name);
        for (uint32_t i = 0; i < s.n_notes; i++) {
            TEST_ASSERT_TRUE_MESSAGE(s.notes[i].pitch >= 36 && s.notes[i].pitch <= 84, e->d_name);
        }
        song_free(&s);
        n++;
    }
    closedir(d);
    TEST_ASSERT_TRUE(n >= 19);
}

// Für Elise: the theme twice (repeat with endings), right hand starting E5 D#5
static void test_fur_elise(void)
{
    FILE *f = fopen(SONGS_DIR "/09_fur_elise.abc", "rb");
    TEST_ASSERT_NOT_NULL(f);
    static uint8_t buf[8192];
    size_t len = fread(buf, 1, sizeof(buf), f);
    fclose(f);
    song_t s;
    song_init(&s);
    song_status_t st;
    TEST_ASSERT_EQUAL_INT(SONG_OK, song_parse(buf, len, &s, &st));
    TEST_ASSERT_EQUAL_STRING("Für Elise (theme)", s.title);
    TEST_ASSERT_EQUAL_UINT8(3, s.ts_num);
    TEST_ASSERT_EQUAL_UINT8(8, s.ts_den);
    // Treble notes in order: E5 D#5 E5 D#5 E5 B4 D5 C5 A4
    static const uint8_t start[] = {76, 75, 76, 75, 76, 71, 74, 72, 69};
    int k = 0;
    for (uint32_t i = 0; i < s.n_notes && k < 9; i++) {
        if (s.notes[i].staff != STAFF_TREBLE) continue;
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(start[k], s.notes[i].pitch, "theme opening");
        k++;
    }
    TEST_ASSERT_EQUAL_INT(9, k);
    // The pickup is padded to a whole bar, so bar lines (every 3/8 from 0) fall
    // right: the first note starts after 4 sixteenths, the first full bar at 3/8
    uint32_t first = UINT32_MAX;
    for (uint32_t i = 0; i < s.n_notes; i++) {
        if (s.notes[i].start < first) first = s.notes[i].start;
    }
    TEST_ASSERT_EQUAL_UINT32(SONG_PPQ, first);
    TEST_ASSERT_EQUAL_UINT32(SONG_PPQ * 3 / 2, song_ticks_per_bar(&s));
    // Played twice: the opening bar's B4 appears 4 times (two phrases x two passes)
    int b4 = 0;
    for (uint32_t i = 0; i < s.n_notes; i++) b4 += s.notes[i].pitch == 71 && s.notes[i].staff == STAFF_TREBLE;
    TEST_ASSERT_TRUE(b4 >= 8);
    song_free(&s);
}

void run_builtin_song_tests(void)
{
    RUN_TEST(test_all_parse);
    RUN_TEST(test_fur_elise);
}
