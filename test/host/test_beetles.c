// Beetles: levels, rounds, scoring, the adaptive picker, hints
#include <string.h>
#include "unity.h"
#include "beetles.h"
#include "tests.h"

static bool black(int p)
{
    int pc = p % 12;
    return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}

static void test_levels(void)
{
    TEST_ASSERT_EQUAL_INT(10, bt_level_count());
    for (int i = 0; i < bt_level_count(); i++) {
        bt_round_t r;
        bt_start(&r, i, 1, NULL, 0);
        TEST_ASSERT_TRUE(r.n_pool >= 5);
        for (int k = 0; k < r.n_pool; k++) {
            if (!bt_level(i)->accidentals) TEST_ASSERT_FALSE(black(r.pool[k]));
            TEST_ASSERT_TRUE(r.pool[k] >= bt_level(i)->lo && r.pool[k] <= bt_level(i)->hi);
        }
    }
    bt_round_t r;
    bt_start(&r, 0, 1, NULL, 0);
    static const uint8_t first[] = {60, 62, 64, 65, 67};   // the right hand's five notes
    TEST_ASSERT_EQUAL_INT(5, r.n_pool);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(first, r.pool, 5);
    TEST_ASSERT_EQUAL_PTR(bt_level(0), bt_level(-3));        // clamped
    TEST_ASSERT_EQUAL_PTR(bt_level(9), bt_level(99));
}

// Twenty quick right answers: 100 %, passed; no note twice in a row
static void test_perfect_round(void)
{
    bt_round_t r;
    bt_start(&r, 1, 7, NULL, 0);
    uint32_t t = 0;
    int prev = -1;
    for (int k = 0; k < BT_ROUND; k++) {
        TEST_ASSERT_FALSE(bt_done(&r));
        TEST_ASSERT_NOT_EQUAL(prev, r.cur.pitch);
        prev = r.cur.pitch;
        t += 1200;
        TEST_ASSERT_EQUAL(BT_RIGHT, bt_answer(&r, r.cur.pitch, t));
    }
    TEST_ASSERT_TRUE(bt_done(&r));
    bt_result_t res = bt_result(&r);
    TEST_ASSERT_EQUAL_INT(100, res.pct);
    TEST_ASSERT_EQUAL_UINT32(1200, res.avg_ms);
    TEST_ASSERT_TRUE(res.passed);
    TEST_ASSERT_EQUAL_INT(BT_ROUND, r.best_streak);
    TEST_ASSERT_EQUAL(BT_WRONG, bt_answer(&r, 60, t + 10));   // nothing after the round
}

// Right but slow: not passed. Wrong first: the note stays and doesn't count as right.
static void test_slow_and_wrong(void)
{
    bt_round_t r;
    bt_start(&r, 0, 3, NULL, 0);
    uint32_t t = 0;
    for (int k = 0; k < BT_ROUND; k++) {
        t += 4000;
        bt_answer(&r, r.cur.pitch, t);
    }
    TEST_ASSERT_FALSE(bt_result(&r).passed);
    TEST_ASSERT_EQUAL_INT(100, bt_result(&r).pct);

    bt_start(&r, 0, 3, NULL, 0);
    uint8_t want = r.cur.pitch;
    uint8_t other = want == 60 ? 62 : 60;
    TEST_ASSERT_EQUAL(BT_WRONG, bt_answer(&r, other, 500));
    TEST_ASSERT_EQUAL_UINT8(want, r.cur.pitch);              // the same beetle waits
    TEST_ASSERT_TRUE(bt_hint_due(&r, 501));                   // and its key is shown
    TEST_ASSERT_EQUAL(BT_RIGHT, bt_answer(&r, want, 900));
    TEST_ASSERT_EQUAL_INT(0, r.right);                        // helped: not right first time
    TEST_ASSERT_EQUAL_INT(1, r.wrong_keys);
    TEST_ASSERT_EQUAL_INT(1, r.asked - 1);                    // the next one is up
}

// The right name an octave off: told to try again; on the staff that is a reading slip
// (not first try, the key is shown), on name-only levels just try again
static void test_octave(void)
{
    bt_round_t r;
    bt_start(&r, 0, 5, NULL, 0);
    uint8_t want = r.cur.pitch;
    TEST_ASSERT_EQUAL(BT_OCTAVE, bt_answer(&r, (uint8_t)(want + 12), 300));
    TEST_ASSERT_EQUAL_UINT8(want, r.cur.pitch);
    TEST_ASSERT_TRUE(bt_hint_due(&r, 301));
    TEST_ASSERT_EQUAL(BT_RIGHT, bt_answer(&r, want, 600));
    TEST_ASSERT_EQUAL_INT(0, r.right);
    bt_start(&r, 2, 5, NULL, 0);                              // name only
    want = r.cur.pitch;
    TEST_ASSERT_EQUAL(BT_OCTAVE, bt_answer(&r, (uint8_t)(want - 24), 300));
    TEST_ASSERT_EQUAL(BT_RIGHT, bt_answer(&r, want, 600));
    TEST_ASSERT_EQUAL_INT(1, r.right);
}

// The time of a note counts from when it really appears (after the caught one's moment)
static void test_shown_time(void)
{
    bt_round_t r;
    bt_start(&r, 0, 5, NULL, 0);
    bt_answer(&r, r.cur.pitch, 1000);                         // 1 s
    bt_shown(&r, 1600);                                       // the next one appears 600 ms later
    TEST_ASSERT_FALSE(bt_hint_due(&r, 1600 + bt_level(0)->hint_ms - 1));
    bt_answer(&r, r.cur.pitch, 1600 + 2000);                  // 2 s
    TEST_ASSERT_EQUAL_UINT32(1500, bt_result(&r).avg_ms);
}

// Middle C on the bass staff is caught on the bass staff
static void test_caught_staff(void)
{
    for (uint32_t seed = 1; seed < 400; seed++) {
        bt_round_t r;
        bt_start(&r, 7, seed, NULL, 0);
        for (int k = 0; k < BT_ROUND; k++) {
            bt_note_t n = r.cur;
            bt_answer(&r, n.pitch, (uint32_t)k * 1000 + 500);
            TEST_ASSERT_EQUAL_UINT8(n.staff, r.answered.staff);
            TEST_ASSERT_EQUAL_UINT8(n.pitch, r.answered.pitch);
        }
    }
}

// Hints: after the level's time, never on levels without one (unless a wrong key)
static void test_hints(void)
{
    bt_round_t r;
    bt_start(&r, 0, 9, NULL, 1000);
    TEST_ASSERT_FALSE(bt_hint_due(&r, 1000 + bt_level(0)->hint_ms - 1));
    TEST_ASSERT_TRUE(bt_hint_due(&r, 1000 + bt_level(0)->hint_ms));
    bt_start(&r, 4, 9, NULL, 1000);                           // no hint on this level
    TEST_ASSERT_EQUAL_UINT16(0, bt_level(4)->hint_ms);
    TEST_ASSERT_FALSE(bt_hint_due(&r, 999999));
}

// Missed notes come back more often; mastery remembers across rounds
static void test_adaptive(void)
{
    static uint8_t mastery[128];
    memset(mastery, 200, sizeof(mastery));
    mastery[64] = 0;                                          // E4 not known yet
    int e = 0, total = 0;
    for (uint32_t seed = 1; seed < 200; seed++) {
        bt_round_t r;
        bt_start(&r, 0, seed, mastery, 0);
        for (int k = 0; k < BT_ROUND; k++) {
            e += r.cur.pitch == 64;
            total++;
            bt_answer(&r, r.cur.pitch, (uint32_t)k * 5000 + 4000);   // slow: little gain
        }
        mastery[64] = 0;                                      // keep it unknown
        for (int p = 0; p < 128; p++) {
            if (p != 64) mastery[p] = 200;
        }
    }
    // Five notes: a fair share would be 20 %; the unknown one comes clearly more often
    TEST_ASSERT_TRUE_MESSAGE(e * 100 / total > 26, "unknown note not favoured");

    memset(mastery, 100, sizeof(mastery));
    bt_round_t r;
    bt_start(&r, 0, 11, mastery, 0);
    uint8_t want = r.cur.pitch;
    bt_answer(&r, (uint8_t)(want == 60 ? 62 : 60), 100);     // wrong: mastery down
    TEST_ASSERT_TRUE(mastery[want] < 100);
    uint8_t m = mastery[want];
    bt_answer(&r, want, 200);                                 // then right (helped): no gain
    TEST_ASSERT_EQUAL_UINT8(m, mastery[want]);
    uint8_t next = r.cur.pitch;
    bt_answer(&r, next, 200 + 800);                           // quick and right: up
    TEST_ASSERT_TRUE(mastery[next] > 100);
}

// Both clefs: below middle C on the bass staff, above on the treble; black keys spelled
static void test_staff_and_spelling(void)
{
    bt_round_t r;
    bt_start(&r, 9, 21, NULL, 0);
    TEST_ASSERT_TRUE(bt_level(9)->accidentals);
    int blacks = 0;
    for (int k = 0; k < BT_ROUND; k++) {
        bt_note_t n = r.cur;
        if (n.pitch < 60) TEST_ASSERT_EQUAL_UINT8(1, n.staff);
        if (n.pitch > 60) TEST_ASSERT_EQUAL_UINT8(0, n.staff);
        if (black(n.pitch)) {
            blacks++;
            TEST_ASSERT_TRUE(n.acc == 1 || n.acc == -1);
        } else {
            TEST_ASSERT_EQUAL_INT8(0, n.acc);
        }
        bt_answer(&r, n.pitch, (uint32_t)k * 1000 + 500);
    }
    TEST_ASSERT_TRUE(blacks > 0);
}

// Name-only levels: the name in any octave of the level's range is right
static void test_find_level(void)
{
    TEST_ASSERT_TRUE(bt_level(2)->find);
    bt_round_t r;
    bt_start(&r, 2, 4, NULL, 0);
    for (int k = 0; k < 50 && r.cur.pitch != 60 && r.cur.pitch != 72; k++) bt_answer(&r, r.cur.pitch, (uint32_t)k * 900 + 800);
    if (r.cur.pitch == 60 || r.cur.pitch == 72) {
        uint8_t other = r.cur.pitch == 60 ? 72 : 60;
        TEST_ASSERT_EQUAL(BT_RIGHT, bt_answer(&r, other, 99999));
        TEST_ASSERT_EQUAL_UINT8(other, r.answered.pitch);
    }
    // Outside the range: the other octave is still "try again"
    bt_start(&r, 2, 4, NULL, 0);
    uint8_t want = r.cur.pitch;
    TEST_ASSERT_EQUAL(BT_OCTAVE, bt_answer(&r, (uint8_t)(want - 24), 100));
}

void run_beetles_tests(void)
{
    RUN_TEST(test_levels);
    RUN_TEST(test_perfect_round);
    RUN_TEST(test_slow_and_wrong);
    RUN_TEST(test_octave);
    RUN_TEST(test_hints);
    RUN_TEST(test_adaptive);
    RUN_TEST(test_staff_and_spelling);
    RUN_TEST(test_find_level);
    RUN_TEST(test_shown_time);
    RUN_TEST(test_caught_staff);
}
