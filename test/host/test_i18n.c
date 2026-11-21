// Translations: complete, the same printf conversions in every language, plurals
#include <stdio.h>
#include <string.h>
#include "unity.h"
#include "i18n.h"
#include "tests.h"

static int count_parts(const char *t)
{
    int n = 1;
    for (; *t; t++) n += *t == '|';
    return n;
}

// The printf conversions of a text ("%ld", "%s", "%.1f"), "%%" left out
static void conversions(const char *t, char *out, size_t len)
{
    size_t o = 0;
    out[0] = '\0';
    for (; *t && *t != '|'; t++) {
        if (*t != '%') continue;
        if (t[1] == '%') {
            t++;
            continue;
        }
        while (*t && !strchr("dlusfxc", *t) && o + 1 < len) out[o++] = *t++;
        while (*t && strchr("l", *t) && o + 1 < len) out[o++] = *t++;
        if (*t && o + 2 < len) {
            out[o++] = *t;
            out[o++] = ' ';
        }
        out[o] = '\0';
    }
}

static const char *part_start(const char *t, int i)
{
    for (int k = 0; k < i && t; k++) {
        t = strchr(t, '|');
        if (t) t++;
    }
    return t;
}

static void test_complete_and_formats_match(void)
{
    for (int id = 0; id < S_COUNT; id++) {
        const char *en = tr_lang(LANG_EN, (i18n_str_t)id);
        TEST_ASSERT_NOT_NULL(en);
        TEST_ASSERT_TRUE(en[0]);
        char want[64];
        conversions(en, want, sizeof(want));
        int en_parts = count_parts(en);
        for (int l = 0; l < LANG_COUNT; l++) {
            const char *t = tr_lang((i18n_lang_t)l, (i18n_str_t)id);
            char msg[160];
            snprintf(msg, sizeof(msg), "text %d, language %d: \"%s\"", id, l, t);
            TEST_ASSERT_NOT_NULL_MESSAGE(t, msg);
            TEST_ASSERT_TRUE_MESSAGE(t[0], msg);
            int parts = count_parts(t);
            // Plurals: English 2 forms, Russian and Montenegrin 3; lists: the same count
            if (en_parts == 2 && l != LANG_EN) TEST_ASSERT_EQUAL_INT_MESSAGE(3, parts, msg);
            else TEST_ASSERT_EQUAL_INT_MESSAGE(en_parts, parts, msg);
            for (int p = 0; p < parts; p++) {
                const char *s = part_start(t, p);
                char got[64];
                conversions(s, got, sizeof(got));
                TEST_ASSERT_EQUAL_STRING_MESSAGE(want, got, msg);
                const char *e = strchr(s, '|');
                size_t n = e ? (size_t)(e - s) : strlen(s);
                if (parts > 1) TEST_ASSERT_TRUE_MESSAGE(n < 160, msg);   // fits trn's buffers (one part: tr, no copy)
            }
        }
    }
}

static void test_plural_rules(void)
{
    static const struct { long n; int ru; int en; } cases[] = {
        {0, 2, 1}, {1, 0, 0}, {2, 1, 1}, {4, 1, 1}, {5, 2, 1}, {11, 2, 1}, {12, 2, 1}, {14, 2, 1},
        {21, 0, 1}, {22, 1, 1}, {25, 2, 1}, {101, 0, 1}, {111, 2, 1}, {112, 2, 1}, {-1, 0, 0},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        TEST_ASSERT_EQUAL_INT(cases[i].ru, i18n_plural(LANG_RU, cases[i].n));
        TEST_ASSERT_EQUAL_INT(cases[i].ru, i18n_plural(LANG_ME, cases[i].n));
        TEST_ASSERT_EQUAL_INT(cases[i].en, i18n_plural(LANG_EN, cases[i].n));
    }
}

static void test_trn_and_parts(void)
{
    char buf[64];
    i18n_set_lang(LANG_RU);
    snprintf(buf, sizeof(buf), trn(S_N_SONGS, 5), 5L);
    TEST_ASSERT_EQUAL_STRING("5 песен", buf);
    snprintf(buf, sizeof(buf), trn(S_N_SONGS, 22), 22L);
    TEST_ASSERT_EQUAL_STRING("22 песни", buf);
    snprintf(buf, sizeof(buf), trn(S_N_SONGS, 21), 21L);
    TEST_ASSERT_EQUAL_STRING("21 песня", buf);
    TEST_ASSERT_EQUAL_STRING("Ч", tr_part(S_WEEKDAYS, 3));
    i18n_set_lang(LANG_ME);
    snprintf(buf, sizeof(buf), trn(S_N_SONGS, 3), 3L);
    TEST_ASSERT_EQUAL_STRING("3 pjesme", buf);
    TEST_ASSERT_EQUAL_STRING("Č", tr_part(S_WEEKDAYS, 3));
    i18n_set_lang(LANG_EN);
    snprintf(buf, sizeof(buf), trn(S_N_SONGS, 1), 1L);
    TEST_ASSERT_EQUAL_STRING("1 song", buf);
    TEST_ASSERT_EQUAL_STRING("Songs", tr(S_SONGS));
    // Out of range falls back safely
    i18n_set_lang((i18n_lang_t)7);
    TEST_ASSERT_EQUAL_INT(LANG_EN, i18n_lang());
    TEST_ASSERT_EQUAL_STRING("", tr((i18n_str_t)S_COUNT));
}

static void test_note_names(void)
{
    char out[16];
    i18n_set_lang(LANG_RU);
    i18n_note_name("F#4", true, true, false, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Фа♯4", out);
    i18n_note_name("G4", true, false, false, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Соль", out);
    i18n_note_name("Bb3", false, true, false, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("B♭3", out);
    TEST_ASSERT_EQUAL_STRING("Со", i18n_pc_name(7, true, true));
    i18n_note_name("G#3", true, true, true, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Со♯3", out);
    TEST_ASSERT_EQUAL_STRING("До♯", i18n_pc_name(1, true, false));
    TEST_ASSERT_EQUAL_STRING("A♯", i18n_pc_name(10, false, true));
    i18n_set_lang(LANG_ME);
    i18n_note_name("Bb3", true, true, false, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Si♭3", out);
    i18n_note_name("C-1", true, true, false, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Do-1", out);
    i18n_note_name("Ebb5", true, false, false, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Mi♭♭", out);
    TEST_ASSERT_EQUAL_STRING("Sol", i18n_pc_name(7, true, false));
    i18n_note_name("", true, true, false, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("", out);
    i18n_set_lang(LANG_EN);
}

// The printf conversions each text must have (the C call sites pass these types). A
// change here needs the call site checked too: changing all three languages the same
// way would otherwise pass the "languages agree" test and break the call.
static const struct {
    i18n_str_t id;
    const char *conv;
} s_formats[] = {
    {S_RUNS_SO_FAR, "%ld"},
    {S_DAYS_THIS_WEEK, "%ld"},
    {S_HI_NAME, "%s"},
    {S_PLAY_HANDS, "%s %s"},
    {S_METRO_BPM, "%d"},
    {S_SONG_N_OF, "%d %d"},
    {S_WIFI_NETWORK, "%s"},
    {S_WIFI_CONNECTED, "%s"},
    {S_WIFI_TRYING, "%d"},
    {S_WIFI_FAIL_CODE, "%d"},
    {S_BEST_PCT, "%d"},
    {S_CHOOSE_SONG, "%d"},
    {S_FOR_MODE, "%s"},
    {S_BT_LEVEL, "%d"},
    {S_BT_WHERE, "%s"},
    {S_BT_N_CAUGHT, "%d %d"},
    {S_BT_HERE_IS, "%s"},
    {S_BT_FIND_ON, "%s"},
    {S_BT_ON_LINE, "%s %d"},
    {S_BT_IN_SPACE, "%s %d"},
    {S_BT_BELOW, "%s"},
    {S_BT_ABOVE, "%s"},
    {S_BT_OPEN, "%d %s"},
    {S_BT_NEED, "%d"},
    {S_N_SONGS, "%ld"},
    {S_N_SONGS_ON_DEVICE, "%ld"},
    {S_MB_FREE, "%.1f"},
    {S_USB_INTO_PORT, "%s"},
    {S_OCT_BEYOND, "%s"},
    {S_OCT_HIGHER, "%s %ld"},
    {S_OCT_LOWER, "%s %ld"},
    {S_FASTER, "%d"},
    {S_COUNTIN_INFO, "%d %d %d"},
    {S_SOUND_N_OF, "%d %d"},
    {S_VOICES, "%d"},
    {S_COUNTIN_BARS, "%ld"},
    {S_HITS_N, "%lu"},
    {S_MISSED_N, "%lu"},
    {S_SPL_STARTS_IN, "%d"},
    {S_CO_LESSON_N, "%d"},
    {S_CO_TODAY, "%s"},
    {S_CO_LEG_HERE, "%s"},
    {S_CO_LEG_TWINS, "%s"},
    {S_CO_LEG_FLAT, "%s"},
    {S_CO_LEG_SHARP, "%s"},
    {S_CO_THAT_IS, "%s"},
    {S_CO_BEETLES_LEVEL, "%d"},
    {S_STREAK_N, "%lu"},
    {S_SHORT_N, "%lu"},
    {S_RIGHT_N, "%lu"},
    {S_LONG_N, "%lu"},
    {S_BAR_N, "%lu %lu"},
    {S_BEST_SO_FAR, "%d"},
    {S_LAST_RUNS, "%ld"},
    {S_NEW_RECORD, "%lu"},
    {S_RECORD_BY, "%lu %s"},
    {S_RECORD, "%lu"},
    {S_OF_N, "%d"},
};

static void format_of(const char *t, char *out, size_t len)
{
    size_t o = 0;
    out[0] = '\0';
    for (; *t && *t != '|'; t++) {
        if (*t != '%') continue;
        if (t[1] == '%') {
            t++;
            continue;
        }
        if (o && o + 1 < len) out[o++] = ' ';
        do {
            if (o + 1 < len) out[o++] = *t;
        } while (*t && !strchr("dusfxc", *t++));
        t--;
        out[o] = '\0';
    }
}

static void test_format_types(void)
{
    for (int id = 0; id < S_COUNT; id++) {
        const char *want = "";
        for (size_t k = 0; k < sizeof(s_formats) / sizeof(s_formats[0]); k++) {
            if ((int)s_formats[k].id == id) want = s_formats[k].conv;
        }
        char got[64], msg[96];
        format_of(tr_lang(LANG_EN, (i18n_str_t)id), got, sizeof(got));
        snprintf(msg, sizeof(msg), "text %d: \"%s\"", id, tr_lang(LANG_EN, (i18n_str_t)id));
        TEST_ASSERT_EQUAL_STRING_MESSAGE(want, got, msg);
    }
}

void run_i18n_tests(void)
{
    RUN_TEST(test_complete_and_formats_match);
    RUN_TEST(test_format_types);
    RUN_TEST(test_plural_rules);
    RUN_TEST(test_trn_and_parts);
    RUN_TEST(test_note_names);
}
