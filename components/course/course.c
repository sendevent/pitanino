// The course's lessons and the checking of their tasks (see course.h)

#include <string.h>
#include "course.h"

#define PC(x) (1u << (x))
#define WHITE_PCS (PC(0) | PC(2) | PC(4) | PC(5) | PC(7) | PC(9) | PC(11))

// --------------------------------------------------------------------------- the lessons

static const uint8_t s_rh_up[] = {60, 62, 64, 65, 67, 0};
static const uint8_t s_rh_down[] = {67, 65, 64, 62, 60, 0};
static const uint8_t s_rh_both[] = {60, 62, 64, 65, 67, 65, 64, 62, 60, 0};
static const uint8_t s_lh_up[] = {48, 50, 52, 53, 55, 0};
static const uint8_t s_lh_down[] = {55, 53, 52, 50, 48, 0};
static const uint8_t s_lh_both[] = {48, 50, 52, 53, 55, 53, 52, 50, 48, 0};
static const uint8_t s_mid_cde[] = {60, 62, 64, 0};

#define PAGE(t, l) {CS_PAGE, l, t, 0, 0, 0, NULL}
#define PAGE_PCS(t, p) {CS_PAGE, CS_LIT_PCS, t, p, 0, 0, NULL}
#define PAGE_SEQ(t, s) {CS_PAGE, CS_LIT_SEQ, t, 0, 0, 0, s}
#define MEET(t, key) {CS_MEET, CS_LIT_MEET, t, 0, key, 0, NULL}

static const cs_step_t s_l1[] = {
    PAGE(S_CO_1P1, CS_LIT_BLACK),
    PAGE(S_CO_1P2, CS_LIT_GROUP2),
    {CS_GROUP, CS_LIT_NONE, S_CO_1T1, 0, 2, 3, NULL},
    PAGE(S_CO_1P3, CS_LIT_GROUP3),
    {CS_GROUP, CS_LIT_NONE, S_CO_1T2, 0, 3, 3, NULL},
};

static const cs_step_t s_l2[] = {
    PAGE_PCS(S_CO_2P1, WHITE_PCS),
    MEET(S_CO_2P2, 60),
    {CS_NAME, CS_LIT_NONE, S_CO_2T1, PC(0), 0, 3, NULL},
    MEET(S_CO_MEET_D, 62),
    MEET(S_CO_MEET_E, 64),
    {CS_NAME, CS_LIT_NONE, S_CO_ASK, PC(0) | PC(2) | PC(4), 0, 6, NULL},
};

static const cs_step_t s_l3[] = {
    PAGE_PCS(S_CO_3P1, PC(5) | PC(7) | PC(9) | PC(11)),
    MEET(S_CO_MEET_F, 65),
    MEET(S_CO_MEET_G, 67),
    MEET(S_CO_MEET_A, 69),
    MEET(S_CO_MEET_B, 71),
    {CS_NAME, CS_LIT_NONE, S_CO_ASK, PC(5) | PC(7) | PC(9) | PC(11), 0, 6, NULL},
    PAGE_PCS(S_CO_3P2, WHITE_PCS),
    {CS_NAME, CS_LIT_NONE, S_CO_ASK, WHITE_PCS, 0, 10, NULL},
};

static const cs_step_t s_l4[] = {
    PAGE_PCS(S_CO_4P1, PC(0)),
    {CS_EVERY, CS_LIT_NONE, S_CO_4T1, 0, 0, 4, NULL},
    PAGE(S_CO_4P2, CS_LIT_NONE),
    {CS_EAR, CS_LIT_NONE, S_CO_4T2, 0, 0, 6, NULL},
};

static const cs_step_t s_l5[] = {
    {CS_PAGE, CS_LIT_KEY, S_CO_5P1, 0, 60, 0, NULL},
    {CS_KEY, CS_LIT_NONE, S_CO_5T1, 0, 60, 3, NULL},
    {CS_SEQ, CS_LIT_NONE, S_CO_5T2, 0, 0, 2, s_mid_cde},
};

static const cs_step_t s_l6[] = {
    PAGE(S_CO_6P1, CS_LIT_NONE),
    PAGE_SEQ(S_CO_6P2, s_rh_up),
    {CS_SEQ, CS_LIT_NONE, S_CO_6T1, 0, 0, 2, s_rh_up},
    {CS_SEQ, CS_LIT_NONE, S_CO_6T2, 0, 0, 2, s_rh_down},
    {CS_SEQ, CS_LIT_NONE, S_CO_STEADY, 0, 1, 2, s_rh_both},
};

static const cs_step_t s_l7[] = {
    PAGE_SEQ(S_CO_7P1, s_lh_up),
    {CS_SEQ, CS_LIT_NONE, S_CO_7T1, 0, 0, 2, s_lh_up},
    {CS_SEQ, CS_LIT_NONE, S_CO_7T2, 0, 0, 2, s_lh_down},
    {CS_SEQ, CS_LIT_NONE, S_CO_STEADY, 0, 1, 2, s_lh_both},
};

#define LESSON(t, s, exact) {t, s, sizeof(s) / sizeof(s[0]), exact}
static const cs_lesson_t s_lessons[] = {
    LESSON(S_CO_L1, s_l1, false),
    LESSON(S_CO_L2, s_l2, false),
    LESSON(S_CO_L3, s_l3, false),
    LESSON(S_CO_L4, s_l4, false),
    LESSON(S_CO_L5, s_l5, true),
    LESSON(S_CO_L6, s_l6, true),
    LESSON(S_CO_L7, s_l7, true),
};

int cs_lesson_count(void)
{
    return (int)(sizeof(s_lessons) / sizeof(s_lessons[0]));
}

const cs_lesson_t *cs_lesson(int i)
{
    if (i < 0) i = 0;
    if (i >= cs_lesson_count()) i = cs_lesson_count() - 1;
    return &s_lessons[i];
}

// --------------------------------------------------------------------------- checking

static uint32_t next_rand(cs_run_t *r)
{
    r->rng = r->rng * 1664525u + 1013904223u;
    return r->rng >> 8;
}

void cs_variants(int pitch, int *flat, int *sharp)
{
    *flat = pitch > 0 && cs_group_of(pitch - 1) ? pitch - 1 : -1;
    *sharp = pitch < 127 && cs_group_of(pitch + 1) ? pitch + 1 : -1;
}

int cs_group_of(int pitch)
{
    int pc = ((pitch % 12) + 12) % 12;
    return pc == 1 || pc == 3 ? 2 : pc == 6 || pc == 8 || pc == 10 ? 3 : 0;
}

const cs_step_t *cs_step(const cs_run_t *r)
{
    const cs_lesson_t *l = cs_lesson(r->lesson);
    return r->step < l->n_steps ? &l->steps[r->step] : NULL;
}

static int popcount(uint32_t v)
{
    int n = 0;
    for (; v; v &= v - 1) n++;
    return n;
}

// A new question in the current task (the name asked, the two notes)
static void ask(cs_run_t *r, uint32_t now)
{
    const cs_step_t *s = cs_step(r);
    r->task_ms = now;
    r->seq_pos = 0;
    if (!s) return;
    if (s->kind == CS_NAME) {
        // One of the task's names; not the one just asked (when there is a choice)
        int n = popcount(s->pcs), prev = r->asked;
        for (int tries = 0; tries < 8; tries++) {
            int k = (int)(next_rand(r) % (uint32_t)n);
            for (int pc = 0; pc < 12; pc++) {
                if (!(s->pcs & PC(pc))) continue;
                if (k-- == 0) {
                    r->asked = (uint8_t)pc;
                    break;
                }
            }
            if (n == 1 || r->asked != prev) break;
        }
    } else if (s->kind == CS_EAR) {
        // Two white keys around middle C, at least a third apart (a beginner's ear)
        static const uint8_t whites[] = {53, 55, 57, 59, 60, 62, 64, 65, 67, 69, 71, 72};
        int a, b;
        do {
            a = (int)(next_rand(r) % sizeof(whites));
            b = (int)(next_rand(r) % sizeof(whites));
        } while (a == b || (a > b ? a - b : b - a) < 2);
        r->ear_lo = whites[a < b ? a : b];
        r->ear_hi = whites[a < b ? b : a];
        r->ear_first_high = next_rand(r) & 1;
    }
}

static cs_verdict_t advance(cs_run_t *r, uint32_t now)
{
    r->step++;
    r->done = 0;
    r->octaves = 0;
    if (r->step >= cs_lesson(r->lesson)->n_steps) return CS_LESSON_DONE;
    ask(r, now);
    return CS_STEP_DONE;
}

// One right answer: the next question, or the task is done
static cs_verdict_t count_right(cs_run_t *r, uint32_t now)
{
    if (++r->done >= cs_step(r)->count) return advance(r, now);
    ask(r, now);
    return CS_RIGHT;
}

void cs_start(cs_run_t *r, int lesson, uint32_t seed, uint32_t now)
{
    memset(r, 0, sizeof(*r));
    r->lesson = lesson < 0 ? 0 : lesson >= cs_lesson_count() ? cs_lesson_count() - 1 : lesson;
    r->rng = seed ? seed : 1;
    r->asked = 0xFF;
    ask(r, now);
}

cs_verdict_t cs_next(cs_run_t *r, uint32_t now)
{
    const cs_step_t *s = cs_step(r);
    if (!s || (s->kind != CS_PAGE && s->kind != CS_MEET)) return CS_IGNORED;
    return advance(r, now);
}

// Steady: no gap between notes more than twice another (the first and last runs of a
// beginner are slow; the middle ones count)
static bool steady(const uint32_t *ms, int n)
{
    uint32_t lo = UINT32_MAX, hi = 0;
    for (int i = 1; i < n; i++) {
        uint32_t d = ms[i] - ms[i - 1];
        if (d < lo) lo = d;
        if (d > hi) hi = d;
    }
    return n < 3 || hi <= 2 * lo;
}

cs_verdict_t cs_key(cs_run_t *r, uint8_t pitch, uint32_t now)
{
    const cs_step_t *s = cs_step(r);
    if (!s) return CS_IGNORED;
    int pc = pitch % 12;
    switch (s->kind) {
    case CS_GROUP:
        if (cs_group_of(pitch) == s->arg) return count_right(r, now);
        r->wrong++;
        return CS_WRONG;
    case CS_NAME:
        if (pc == r->asked) return count_right(r, now);
        r->wrong++;
        return CS_WRONG;
    case CS_EVERY: {
        if (pc != s->arg) {
            r->wrong++;
            return CS_WRONG;
        }
        uint8_t bit = (uint8_t)(1u << ((pitch / 12) & 7));
        if (r->octaves & bit) return CS_IGNORED;          // that one again: no news
        r->octaves |= bit;
        return count_right(r, now);
    }
    case CS_KEY:
        if (pitch == s->arg) return count_right(r, now);
        r->wrong++;
        return CS_WRONG;
    case CS_MEET:
        // The note met, anywhere: on; another key just sounds (the screen names it)
        return pc == s->arg % 12 ? advance(r, now) : CS_IGNORED;
    case CS_SEQ: {
        if (pitch != s->seq[r->seq_pos]) {
            r->wrong++;
            r->seq_pos = 0;                                // that run starts over
            return CS_WRONG;
        }
        if (r->seq_pos < CS_SEQ_MAX) r->seq_ms[r->seq_pos] = now;
        r->seq_pos++;
        if (s->seq[r->seq_pos]) return CS_RIGHT;
        int n = r->seq_pos < CS_SEQ_MAX ? r->seq_pos : CS_SEQ_MAX;
        r->seq_pos = 0;
        if (s->arg && !steady(r->seq_ms, n)) return CS_UNEVEN;
        return count_right(r, now);
    }
    default:
        return CS_IGNORED;
    }
}

cs_verdict_t cs_answer(cs_run_t *r, bool higher, uint32_t now)
{
    const cs_step_t *s = cs_step(r);
    if (!s || s->kind != CS_EAR) return CS_IGNORED;
    bool second_higher = !r->ear_first_high;
    if (higher == second_higher) return count_right(r, now);
    r->wrong++;
    return CS_WRONG;
}

void cs_ear_notes(const cs_run_t *r, uint8_t *first, uint8_t *second)
{
    *first = r->ear_first_high ? r->ear_hi : r->ear_lo;
    *second = r->ear_first_high ? r->ear_lo : r->ear_hi;
}

void cs_lit_keys(const cs_run_t *r, bool hint, uint8_t lit[128])
{
    memset(lit, 0, 128);
    const cs_step_t *s = cs_step(r);
    if (!s) return;
    uint8_t mode = s->lit;
    uint16_t pcs = s->pcs;
    const uint8_t *seq = s->seq;
    int key = s->arg;
    if (s->kind != CS_PAGE && s->kind != CS_MEET) {
        if (!hint) return;
        // The answer, as a page would show it
        switch (s->kind) {
        case CS_GROUP: mode = s->arg == 2 ? CS_LIT_GROUP2 : CS_LIT_GROUP3; break;
        case CS_NAME: mode = CS_LIT_PCS; pcs = (uint16_t)PC(r->asked); break;
        case CS_EVERY: mode = CS_LIT_PCS; pcs = (uint16_t)PC(s->arg); break;
        case CS_KEY: mode = CS_LIT_KEY; break;
        case CS_SEQ: mode = CS_LIT_KEY; key = s->seq[r->seq_pos]; break;   // the next one
        default: return;
        }
    }
    for (int p = 0; p < 128; p++) {
        int pc = p % 12;
        switch (mode) {
        case CS_LIT_BLACK: lit[p] = cs_group_of(p) != 0; break;
        case CS_LIT_GROUP2: lit[p] = cs_group_of(p) == 2; break;
        case CS_LIT_GROUP3: lit[p] = cs_group_of(p) == 3; break;
        case CS_LIT_PCS: lit[p] = (pcs >> pc) & 1; break;
        case CS_LIT_KEY: lit[p] = p == key; break;
        case CS_LIT_MEET: lit[p] = p == key ? CS_LIT_MAIN : pc == key % 12 ? CS_LIT_TWIN : 0; break;
        default: break;
        }
    }
    if (mode == CS_LIT_MEET) {
        int flat, sharp;
        cs_variants(key, &flat, &sharp);
        if (flat >= 0) lit[flat] = CS_LIT_VARIANT;
        if (sharp >= 0) lit[sharp] = CS_LIT_VARIANT;
    }
    if (mode == CS_LIT_SEQ && seq) {
        for (int i = 0; seq[i]; i++) lit[seq[i]] = 1;
    }
}
