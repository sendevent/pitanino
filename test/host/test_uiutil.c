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

void run_uiutil_tests(void)
{
    RUN_TEST(test_name_tidy);
    RUN_TEST(test_name_for_keys);
    RUN_TEST(test_step_wrap);
}
