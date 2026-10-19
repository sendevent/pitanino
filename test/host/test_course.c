// The course: lessons, task checking, the keys lit
#include <stdio.h>
#include <string.h>
#include "unity.h"
#include "course.h"
#include "tests.h"

// Pages (and notes met) are skipped until a task (or the end) comes
static void skip_pages(cs_run_t *r, uint32_t *t)
{
    while (cs_step(r) && (cs_step(r)->kind == CS_PAGE || cs_step(r)->kind == CS_MEET)) cs_next(r, (*t)++);
}

static void test_lessons(void)
{
    TEST_ASSERT_TRUE(cs_lesson_count() >= 7);
    for (int i = 0; i < cs_lesson_count(); i++) {
        const cs_lesson_t *l = cs_lesson(i);
        TEST_ASSERT_TRUE(l->n_steps > 0);
        TEST_ASSERT_EQUAL(CS_PAGE, l->steps[0].kind);           // each starts by explaining
        for (int k = 0; k < l->n_steps; k++) {
            const cs_step_t *s = &l->steps[k];
            if (s->kind != CS_PAGE && s->kind != CS_MEET) TEST_ASSERT_TRUE(s->count > 0);
            if (s->kind == CS_SEQ) TEST_ASSERT_NOT_NULL(s->seq);
            // Exact keys only where the keyboard's shift is asked first
            if (s->kind == CS_KEY || s->kind == CS_SEQ) TEST_ASSERT_TRUE(l->exact_keys);
        }
    }
    TEST_ASSERT_EQUAL_PTR(cs_lesson(0), cs_lesson(-1));
    TEST_ASSERT_EQUAL_PTR(cs_lesson(cs_lesson_count() - 1), cs_lesson(99));
}

static void test_groups(void)
{
    TEST_ASSERT_EQUAL_INT(2, cs_group_of(61));   // C#
    TEST_ASSERT_EQUAL_INT(2, cs_group_of(63));   // D#
    TEST_ASSERT_EQUAL_INT(3, cs_group_of(66));   // F#
    TEST_ASSERT_EQUAL_INT(3, cs_group_of(70));   // A#
    TEST_ASSERT_EQUAL_INT(0, cs_group_of(60));
    TEST_ASSERT_EQUAL_INT(0, cs_group_of(64));

    cs_run_t r;
    uint32_t t = 0;
    cs_start(&r, 0, 1, t);
    TEST_ASSERT_EQUAL(CS_IGNORED, cs_key(&r, 61, t));         // a page: keys don't count
    skip_pages(&r, &t);
    TEST_ASSERT_EQUAL(CS_GROUP, cs_step(&r)->kind);
    TEST_ASSERT_EQUAL(CS_WRONG, cs_key(&r, 66, t));            // three, not two
    TEST_ASSERT_EQUAL(CS_WRONG, cs_key(&r, 60, t));            // white
    TEST_ASSERT_EQUAL(CS_RIGHT, cs_key(&r, 61, t));
    TEST_ASSERT_EQUAL(CS_RIGHT, cs_key(&r, 75, t));            // any octave
    TEST_ASSERT_EQUAL(CS_STEP_DONE, cs_key(&r, 49, t));
    TEST_ASSERT_EQUAL_INT(2, r.wrong);
    skip_pages(&r, &t);
    for (int i = 0; i < 2; i++) TEST_ASSERT_EQUAL(CS_RIGHT, cs_key(&r, 78, t));
    TEST_ASSERT_EQUAL(CS_LESSON_DONE, cs_key(&r, 70, t));
    TEST_ASSERT_NULL(cs_step(&r));
}

static void test_names(void)
{
    cs_run_t r;
    uint32_t t = 0;
    cs_start(&r, 2, 7, t);                                      // F G A B, then all seven
    skip_pages(&r, &t);
    TEST_ASSERT_EQUAL(CS_NAME, cs_step(&r)->kind);
    int prev = -1;
    for (int i = 0; i < 6; i++) {
        int asked = r.asked;
        TEST_ASSERT_TRUE(asked == 5 || asked == 7 || asked == 9 || asked == 11);
        TEST_ASSERT_TRUE(asked != prev);                        // not the same twice in a row
        prev = asked;
        TEST_ASSERT_EQUAL(CS_WRONG, cs_key(&r, (uint8_t)(48 + (asked + 1) % 12), t));
        cs_verdict_t v = cs_key(&r, (uint8_t)(72 + asked), t);  // another octave counts
        TEST_ASSERT_EQUAL(i < 5 ? CS_RIGHT : CS_STEP_DONE, v);
    }
    // The hint lights every key of the name asked
    skip_pages(&r, &t);
    uint8_t lit[128];
    cs_lit_keys(&r, false, lit);
    for (int p = 0; p < 128; p++) TEST_ASSERT_EQUAL_UINT8(0, lit[p]);
    cs_lit_keys(&r, true, lit);
    for (int p = 36; p <= 84; p++) TEST_ASSERT_EQUAL_UINT8(p % 12 == r.asked, lit[p]);
}

static void test_every_octave(void)
{
    cs_run_t r;
    uint32_t t = 0;
    cs_start(&r, 3, 1, t);
    skip_pages(&r, &t);
    TEST_ASSERT_EQUAL(CS_EVERY, cs_step(&r)->kind);
    TEST_ASSERT_EQUAL(CS_RIGHT, cs_key(&r, 48, t));
    TEST_ASSERT_EQUAL(CS_IGNORED, cs_key(&r, 48, t));          // the same C again
    TEST_ASSERT_EQUAL(CS_WRONG, cs_key(&r, 50, t));
    TEST_ASSERT_EQUAL(CS_RIGHT, cs_key(&r, 60, t));
    TEST_ASSERT_EQUAL(CS_RIGHT, cs_key(&r, 36, t));
    TEST_ASSERT_EQUAL(CS_STEP_DONE, cs_key(&r, 84, t));
}

static void test_ear(void)
{
    cs_run_t r;
    uint32_t t = 0;
    cs_start(&r, 3, 3, t);
    skip_pages(&r, &t);
    cs_key(&r, 36, t);
    cs_key(&r, 48, t);
    cs_key(&r, 60, t);
    cs_key(&r, 72, t);
    skip_pages(&r, &t);
    TEST_ASSERT_EQUAL(CS_EAR, cs_step(&r)->kind);
    TEST_ASSERT_EQUAL(CS_IGNORED, cs_key(&r, 60, t));
    for (int i = 0; i < 6; i++) {
        uint8_t a, b;
        cs_ear_notes(&r, &a, &b);
        TEST_ASSERT_TRUE(a != b);
        TEST_ASSERT_TRUE(a >= 48 && a <= 72 && b >= 48 && b <= 72);
        if (i == 0) TEST_ASSERT_EQUAL(CS_WRONG, cs_answer(&r, a > b, t));   // backwards
        cs_verdict_t v = cs_answer(&r, b > a, t);
        TEST_ASSERT_EQUAL(i < 5 ? CS_RIGHT : CS_LESSON_DONE, v);
    }
}

static void test_sequences(void)
{
    cs_run_t r;
    uint32_t t = 0;
    cs_start(&r, 6, 1, t);                                      // the right hand
    skip_pages(&r, &t);
    const uint8_t up[] = {60, 62, 64, 65, 67};
    // A wrong key starts that run over
    TEST_ASSERT_EQUAL(CS_RIGHT, cs_key(&r, 60, t));
    TEST_ASSERT_EQUAL(CS_WRONG, cs_key(&r, 64, t));
    TEST_ASSERT_EQUAL_INT(0, r.seq_pos);
    uint8_t lit[128];
    cs_lit_keys(&r, true, lit);
    TEST_ASSERT_EQUAL_UINT8(1, lit[60]);                        // the hint: the next key
    TEST_ASSERT_EQUAL_UINT8(0, lit[62]);
    for (int run = 0; run < 2; run++) {
        for (int i = 0; i < 5; i++) {
            cs_verdict_t v = cs_key(&r, up[i], t += 400);
            TEST_ASSERT_EQUAL(i < 4 ? CS_RIGHT : run == 0 ? CS_RIGHT : CS_STEP_DONE, v);
        }
    }
    // Down twice (no timing asked)
    const uint8_t down[] = {67, 65, 64, 62, 60};
    for (int run = 0; run < 2; run++) {
        for (int i = 0; i < 5; i++) cs_key(&r, down[i], t += (i == 2 ? 2000 : 300));
    }
    TEST_ASSERT_EQUAL(CS_SEQ, cs_step(&r)->kind);
    TEST_ASSERT_EQUAL_UINT8(1, cs_step(&r)->arg);              // steadily now
    const uint8_t both[] = {60, 62, 64, 65, 67, 65, 64, 62, 60};
    // Uneven: one gap three times another
    cs_verdict_t v = CS_IGNORED;
    for (int i = 0; i < 9; i++) v = cs_key(&r, both[i], t += (i == 4 ? 1200 : 400));
    TEST_ASSERT_EQUAL(CS_UNEVEN, v);
    TEST_ASSERT_EQUAL_INT(0, r.done);
    for (int run = 0; run < 2; run++) {
        for (int i = 0; i < 9; i++) v = cs_key(&r, both[i], t += 400 + (i % 2) * 100);
    }
    TEST_ASSERT_EQUAL(CS_LESSON_DONE, v);
}

// Each white note is met once, in lessons 2 and 3, at its key above middle C
static void test_meet(void)
{
    uint16_t met = 0;
    for (int i = 0; i < cs_lesson_count(); i++) {
        const cs_lesson_t *l = cs_lesson(i);
        for (int k = 0; k < l->n_steps; k++) {
            if (l->steps[k].kind != CS_MEET) continue;
            TEST_ASSERT_TRUE(i == 1 || i == 2);
            TEST_ASSERT_TRUE(l->steps[k].arg >= 60 && l->steps[k].arg < 72);
            TEST_ASSERT_EQUAL_INT(0, cs_group_of(l->steps[k].arg));
            met |= (uint16_t)(1u << (l->steps[k].arg % 12));
        }
    }
    TEST_ASSERT_EQUAL_HEX16(0xAB5, met);                        // C D E F G A B

    cs_run_t r;
    uint8_t lit[128];
    uint32_t t = 0;
    cs_start(&r, 1, 1, t);
    cs_next(&r, t++);
    TEST_ASSERT_EQUAL(CS_MEET, cs_step(&r)->kind);              // C
    cs_lit_keys(&r, false, lit);
    TEST_ASSERT_EQUAL_UINT8(CS_LIT_MAIN, lit[60]);
    TEST_ASSERT_EQUAL_UINT8(CS_LIT_TWIN, lit[48]);
    TEST_ASSERT_EQUAL_UINT8(CS_LIT_TWIN, lit[84]);
    TEST_ASSERT_EQUAL_UINT8(CS_LIT_VARIANT, lit[61]);           // C#: just right
    TEST_ASSERT_EQUAL_UINT8(0, lit[59]);                        // B: white, no flat
    TEST_ASSERT_EQUAL_UINT8(0, lit[73]);                        // C# elsewhere: not lit
    TEST_ASSERT_EQUAL_UINT8(0, lit[62]);
    // Other keys just sound; the note met, in any octave, goes on
    TEST_ASSERT_EQUAL(CS_IGNORED, cs_key(&r, 61, t));
    TEST_ASSERT_EQUAL(CS_IGNORED, cs_key(&r, 64, t));
    TEST_ASSERT_EQUAL(CS_MEET, cs_step(&r)->kind);
    TEST_ASSERT_EQUAL(CS_STEP_DONE, cs_key(&r, 72, t));
    TEST_ASSERT_EQUAL(CS_NAME, cs_step(&r)->kind);
    TEST_ASSERT_EQUAL_INT(0, r.wrong);
    skip_pages(&r, &t);
    for (int i = 0; i < 3; i++) cs_key(&r, (uint8_t)(48 + r.asked), t);
    TEST_ASSERT_EQUAL(CS_MEET, cs_step(&r)->kind);              // D: both sides
    cs_lit_keys(&r, false, lit);
    TEST_ASSERT_EQUAL_UINT8(CS_LIT_VARIANT, lit[61]);
    TEST_ASSERT_EQUAL_UINT8(CS_LIT_VARIANT, lit[63]);
    TEST_ASSERT_EQUAL(CS_STEP_DONE, cs_next(&r, t));            // a tap goes on too

    int flat, sharp;
    cs_variants(64, &flat, &sharp);                             // E: a flat only
    TEST_ASSERT_EQUAL_INT(63, flat);
    TEST_ASSERT_EQUAL_INT(-1, sharp);
    cs_variants(65, &flat, &sharp);                             // F: a sharp only
    TEST_ASSERT_EQUAL_INT(-1, flat);
    TEST_ASSERT_EQUAL_INT(66, sharp);
}

// Finds the first step of a kind in a lesson; the run is put there
static void go_to(cs_run_t *r, int lesson, int kind, uint32_t t)
{
    cs_start(r, lesson, 3, t);
    int k = 0;
    while (k < cs_lesson(lesson)->n_steps && cs_lesson(lesson)->steps[k].kind != kind) k++;
    TEST_ASSERT_TRUE(k > 0 && k < cs_lesson(lesson)->n_steps);
    r->step = k - 1;                                            // the page before it: read
    TEST_ASSERT_EQUAL(CS_PAGE, cs_step(r)->kind);
    TEST_ASSERT_EQUAL(CS_STEP_DONE, cs_next(r, t));
}

static int find_lesson(int kind)
{
    for (int i = 0; i < cs_lesson_count(); i++) {
        for (int k = 0; k < cs_lesson(i)->n_steps; k++) {
            if (cs_lesson(i)->steps[k].kind == kind) return i;
        }
    }
    return -1;
}

static void test_beat(void)
{
    cs_run_t r;
    int l = find_lesson(CS_BEAT);
    TEST_ASSERT_TRUE(l >= 7);                                    // (after the first seven: stored progress stays)
    go_to(&r, l, CS_BEAT, 1000);
    uint32_t t0 = 1000 + CS_BEAT_LEAD_MS;
    TEST_ASSERT_EQUAL_INT(-1, cs_beat_index(&r, t0 - 1));
    TEST_ASSERT_EQUAL_INT(0, cs_beat_index(&r, t0));
    TEST_ASSERT_EQUAL_INT(2, cs_beat_index(&r, t0 + 2 * CS_BEAT_MS + 10));
    TEST_ASSERT_EQUAL(CS_IGNORED, cs_key(&r, 60, 1000));          // before the ticks
    TEST_ASSERT_EQUAL(CS_RIGHT, cs_key(&r, 60, t0 + 50));
    TEST_ASSERT_EQUAL(CS_IGNORED, cs_key(&r, 60, t0 + 120));      // the same tick again
    TEST_ASSERT_EQUAL(CS_RIGHT, cs_key(&r, 60, t0 + CS_BEAT_MS - 100));   // a bit early: fine
    TEST_ASSERT_EQUAL(CS_WRONG, cs_key(&r, 60, t0 + CS_BEAT_MS + CS_BEAT_MS / 2));   // between ticks
    TEST_ASSERT_EQUAL_INT(0, r.done);
    // A tick left out starts the count over
    cs_key(&r, 60, t0 + 3 * CS_BEAT_MS);
    cs_key(&r, 60, t0 + 5 * CS_BEAT_MS);
    TEST_ASSERT_EQUAL_INT(1, r.done);
    cs_verdict_t v = CS_IGNORED;
    int n = cs_step(&r)->count;
    for (int k = 6; k < 5 + n; k++) v = cs_key(&r, 64, t0 + (uint32_t)k * CS_BEAT_MS + 30);
    TEST_ASSERT_EQUAL(CS_STEP_DONE, v);
}

static void test_hold(void)
{
    cs_run_t r;
    go_to(&r, find_lesson(CS_HOLD), CS_HOLD, 0);
    TEST_ASSERT_EQUAL_UINT8(4, cs_step(&r)->arg);                // a whole note first
    uint32_t want = cs_hold_want_ms(&r);
    TEST_ASSERT_EQUAL_UINT32(4 * CS_BEAT_MS, want);
    TEST_ASSERT_EQUAL(CS_IGNORED, cs_key(&r, 60, 1000));
    TEST_ASSERT_TRUE(r.holding);
    TEST_ASSERT_EQUAL(CS_IGNORED, cs_release(&r, 62, 1500));      // another key
    TEST_ASSERT_EQUAL(CS_SHORT, cs_release(&r, 60, 1000 + want / 2));
    cs_key(&r, 60, 5000);
    TEST_ASSERT_EQUAL(CS_IGNORED, cs_tick(&r, 5000 + want + cs_hold_tolerance(want)));
    TEST_ASSERT_EQUAL(CS_LONG, cs_tick(&r, 5000 + want + cs_hold_tolerance(want) + CS_BEAT_MS + 1));
    TEST_ASSERT_FALSE(r.holding);
    TEST_ASSERT_EQUAL(CS_IGNORED, cs_release(&r, 60, 9000));      // (already judged)
    TEST_ASSERT_EQUAL_INT(2, r.wrong);
    cs_key(&r, 60, 10000);
    TEST_ASSERT_EQUAL(CS_RIGHT, cs_release(&r, 60, 10000 + want + 200));
    cs_key(&r, 60, 20000);
    TEST_ASSERT_EQUAL(CS_STEP_DONE, cs_release(&r, 60, 20000 + want - 300));
    TEST_ASSERT_EQUAL_UINT8(2, cs_step(&r)->arg);                // then a half
    TEST_ASSERT_EQUAL_UINT32(250, cs_hold_tolerance(CS_BEAT_MS));   // (a quarter: at least 250 ms)
}

static void test_handoffs(void)
{
    // Every song asked for is built in; every Beetles level is one of its
    for (int i = 0; i < cs_lesson_count(); i++) {
        for (int k = 0; k < cs_lesson(i)->n_steps; k++) {
            const cs_step_t *s = &cs_lesson(i)->steps[k];
            if (s->kind == CS_SONG) {
                char path[96];
                snprintf(path, sizeof(path), "../../assets/songs/%s", s->song);
                FILE *f = fopen(path, "rb");
                TEST_ASSERT_NOT_NULL_MESSAGE(f, path);
                fclose(f);
                TEST_ASSERT_TRUE(s->arg == 1 || s->arg == 2);
                TEST_ASSERT_TRUE(s->count > 0 && s->count <= 100);
            }
            if (s->kind == CS_BEETLES) TEST_ASSERT_TRUE(s->arg < 13);
            if (s->kind == CS_PAGE && s->pic)
                TEST_ASSERT_TRUE(s->pic == CS_PIC_LENGTHS || s->pic == CS_PIC_SIT || s->pic == CS_PIC_HAND || s->seq);
        }
    }
    cs_run_t r;
    go_to(&r, find_lesson(CS_BEETLES), CS_BEETLES, 0);
    TEST_ASSERT_EQUAL(CS_IGNORED, cs_key(&r, 60, 1));             // played there, not here
    TEST_ASSERT_EQUAL(CS_IGNORED, cs_next(&r, 1));
    TEST_ASSERT_EQUAL(CS_WRONG, cs_result(&r, 95, false, 2));     // Beetles' own rule
    TEST_ASSERT_NOT_EQUAL(CS_WRONG, cs_result(&r, 50, true, 3));
    go_to(&r, find_lesson(CS_SONG), CS_SONG, 0);
    TEST_ASSERT_EQUAL(CS_WRONG, cs_result(&r, cs_step(&r)->count - 1, true, 1));
    TEST_ASSERT_EQUAL(CS_STEP_DONE, cs_result(&r, cs_step(&r)->count, false, 2));
    TEST_ASSERT_EQUAL(CS_PAGE, cs_step(&r)->kind);               // then Train is explained
    go_to(&r, 0, CS_GROUP, 0);
    TEST_ASSERT_EQUAL(CS_IGNORED, cs_result(&r, 100, true, 1));   // not a hand-off
}

static void test_black_names(void)
{
    cs_run_t r;
    int l;
    for (l = 0; l < cs_lesson_count(); l++) {
        const cs_step_t *s = cs_lesson(l)->steps;
        bool black = false;
        for (int k = 0; k < cs_lesson(l)->n_steps; k++) black |= s[k].kind == CS_NAME && s[k].pcs == 0x54A;
        if (black) break;
    }
    TEST_ASSERT_TRUE(l < cs_lesson_count());
    go_to(&r, l, CS_NAME, 0);
    int flats[2] = {0, 0};
    for (int step = 0; step < 3; step++) {
        TEST_ASSERT_EQUAL(CS_NAME, cs_step(&r)->kind);
        int arg = cs_step(&r)->arg, n = cs_step(&r)->count;
        for (int i = 0; i < n; i++) {
            TEST_ASSERT_TRUE(cs_group_of(r.asked) != 0);
            if (arg == 0) TEST_ASSERT_FALSE(r.asked_flat);
            if (arg == 1) TEST_ASSERT_TRUE(r.asked_flat);
            if (arg == 2) flats[r.asked_flat]++;
            cs_key(&r, (uint8_t)(48 + r.asked), 1);
        }
    }
    TEST_ASSERT_TRUE(flats[0] + flats[1] > 0);
}

// The lesson of sitting and touch: after middle C, before the right hand
static int touch_lesson(void)
{
    for (int i = 0; i < cs_lesson_count(); i++) {
        if (cs_lesson(i)->steps[0].pic == CS_PIC_SIT) return i;
    }
    return -1;
}

static void to_kind(cs_run_t *r, uint32_t *t, int kind)
{
    while (cs_step(r) && cs_step(r)->kind != kind) {
        TEST_ASSERT_EQUAL(CS_PAGE, cs_step(r)->kind);
        cs_next(r, (*t)++);
    }
    TEST_ASSERT_NOT_NULL(cs_step(r));
}

static void test_detach(void)
{
    int l = touch_lesson();
    TEST_ASSERT_EQUAL_INT(5, l);
    cs_run_t r;
    uint32_t t = 0;
    cs_start(&r, l, 1, t);
    to_kind(&r, &t, CS_DETACH);
    // C D with C still down: smudged, the run starts over
    TEST_ASSERT_EQUAL(CS_RIGHT, cs_key(&r, 60, t));
    TEST_ASSERT_EQUAL(CS_SMUDGE, cs_key(&r, 62, t));
    TEST_ASSERT_EQUAL_INT(0, r.seq_pos);
    cs_release(&r, 62, t);
    TEST_ASSERT_EQUAL_INT(0, r.detach_down);                    // (C's note-off: no matter now)
    cs_release(&r, 60, t);
    // Any octave counts; each let go before the next
    const uint8_t run[] = {48, 50, 52, 50, 48};
    cs_verdict_t v = CS_IGNORED;
    for (int k = 0; k < 2; k++) {
        for (int i = 0; i < 5; i++) {
            v = cs_key(&r, run[i], t += 300);
            cs_release(&r, run[i], t += 100);
        }
    }
    TEST_ASSERT_EQUAL(CS_STEP_DONE, v);
    TEST_ASSERT_EQUAL(CS_EVEN, cs_step(&r)->kind);
    uint8_t lit[128];
    cs_lit_keys(&r, true, lit);                                 // the hint: every C
    TEST_ASSERT_EQUAL_UINT8(1, lit[60]);
    TEST_ASSERT_EQUAL_UINT8(1, lit[72]);
}

static void test_even(void)
{
    cs_run_t r;
    uint32_t t = 0;
    cs_start(&r, touch_lesson(), 1, t);
    to_kind(&r, &t, CS_DETACH);
    r.step++;                                                   // (on to the loudness task)
    TEST_ASSERT_EQUAL(CS_EVEN, cs_step(&r)->kind);
    TEST_ASSERT_EQUAL(CS_WRONG, cs_key_vel(&r, 62, 70, t));
    // One far louder: that run starts over
    const uint8_t loud[] = {60, 64, 110, 62, 66};
    cs_verdict_t v = CS_IGNORED;
    for (int i = 0; i < 5; i++) v = cs_key_vel(&r, 60, loud[i], t);
    TEST_ASSERT_EQUAL(CS_UNEVEN_LOUD, v);
    TEST_ASSERT_EQUAL_INT(0, r.done);
    // Barely touched: too soft, however even
    for (int i = 0; i < 5; i++) v = cs_key_vel(&r, 48, 8, t);
    TEST_ASSERT_EQUAL(CS_UNEVEN_LOUD, v);
    const uint8_t even[] = {70, 80, 64, 76, 72};
    for (int i = 0; i < 5; i++) {
        v = cs_key_vel(&r, 72, even[i], t);
        TEST_ASSERT_EQUAL(i < 4 ? CS_RIGHT : CS_STEP_DONE, v);
    }
}

static void test_blind(void)
{
    cs_run_t r;
    uint32_t t = 0;
    cs_start(&r, touch_lesson(), 1, t);
    int blind = 0;
    for (int k = 0; k < cs_lesson(r.lesson)->n_steps; k++) blind += cs_lesson(r.lesson)->steps[k].blind;
    TEST_ASSERT_EQUAL_INT(2, blind);
    while (!cs_step(&r)->blind) r.step++;
    cs_step(&r);
    r.done = 0;
    r.asked = 0;
    uint8_t lit[128];
    cs_lit_keys(&r, true, lit);                                 // no hint, ever
    for (int p = 0; p < 128; p++) TEST_ASSERT_EQUAL_UINT8(0, lit[p]);
    TEST_ASSERT_EQUAL(CS_RIGHT, cs_key(&r, 48, t));
}

static void test_pages_light(void)
{
    cs_run_t r;
    uint8_t lit[128];
    cs_start(&r, 0, 1, 0);
    cs_lit_keys(&r, false, lit);                                // all black keys
    for (int p = 36; p <= 84; p++) TEST_ASSERT_EQUAL_UINT8(cs_group_of(p) != 0, lit[p]);
    cs_next(&r, 1);
    cs_lit_keys(&r, false, lit);                                // the groups of two
    TEST_ASSERT_EQUAL_UINT8(1, lit[61]);
    TEST_ASSERT_EQUAL_UINT8(0, lit[66]);
    cs_start(&r, 4, 1, 0);
    cs_lit_keys(&r, false, lit);                                // middle C only
    for (int p = 0; p < 128; p++) TEST_ASSERT_EQUAL_UINT8(p == 60, lit[p]);
}

void run_course_tests(void)
{
    RUN_TEST(test_lessons);
    RUN_TEST(test_groups);
    RUN_TEST(test_names);
    RUN_TEST(test_every_octave);
    RUN_TEST(test_ear);
    RUN_TEST(test_sequences);
    RUN_TEST(test_meet);
    RUN_TEST(test_beat);
    RUN_TEST(test_hold);
    RUN_TEST(test_handoffs);
    RUN_TEST(test_black_names);
    RUN_TEST(test_detach);
    RUN_TEST(test_even);
    RUN_TEST(test_blind);
    RUN_TEST(test_pages_light);
}
