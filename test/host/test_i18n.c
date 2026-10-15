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
                TEST_ASSERT_TRUE_MESSAGE(n < 160, msg);   // fits trn's buffers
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
    TEST_ASSERT_EQUAL_STRING("Фа#4", out);
    i18n_note_name("G4", true, false, false, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Соль", out);
    i18n_note_name("Bb3", false, true, false, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Bb3", out);
    TEST_ASSERT_EQUAL_STRING("Со", i18n_pc_name(7, true, true));
    i18n_note_name("G#3", true, true, true, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Со#3", out);
    TEST_ASSERT_EQUAL_STRING("До#", i18n_pc_name(1, true, false));
    TEST_ASSERT_EQUAL_STRING("A#", i18n_pc_name(10, false, true));
    i18n_set_lang(LANG_ME);
    i18n_note_name("Bb3", true, true, false, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Sib3", out);
    i18n_note_name("C-1", true, true, false, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Do-1", out);
    i18n_note_name("Ebb5", true, false, false, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Mibb", out);
    TEST_ASSERT_EQUAL_STRING("Sol", i18n_pc_name(7, true, false));
    i18n_note_name("", true, true, false, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("", out);
    i18n_set_lang(LANG_EN);
}

void run_i18n_tests(void)
{
    RUN_TEST(test_complete_and_formats_match);
    RUN_TEST(test_plural_rules);
    RUN_TEST(test_trn_and_parts);
    RUN_TEST(test_note_names);
}
