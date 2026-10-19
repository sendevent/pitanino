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
static const uint8_t s_lines_spaces[] = {64, 65, 67, 69, 71, 72, 74, 76, 77, 0};   // E4 (the bottom line) up
static const uint8_t s_up_c[] = {60, 62, 64, 65, 67, 69, 71, 72, 0};
static const uint8_t s_g4[] = {67, 0};
static const uint8_t s_f3[] = {53, 0};
static const uint8_t s_c3_g3[] = {48, 50, 52, 53, 55, 0};
static const uint8_t s_c_sharp[] = {61, 0};
static const uint8_t s_cdedc[] = {60, 62, 64, 62, 60, 0};

#define PAGE(t, l) {CS_PAGE, l, t, 0, 0, 0, NULL, 0, NULL, false}
#define PAGE_PCS(t, p) {CS_PAGE, CS_LIT_PCS, t, p, 0, 0, NULL, 0, NULL, false}
#define PAGE_SEQ(t, s) {CS_PAGE, CS_LIT_SEQ, t, 0, 0, 0, s, 0, NULL, false}
#define MEET(t, key) {CS_MEET, CS_LIT_MEET, t, 0, key, 0, NULL, 0, NULL, false}
#define PAGE_PIC(t, pic, s) {CS_PAGE, CS_LIT_SEQ, t, 0, 0, 0, s, pic, NULL, false}
#define BEETLES(t, level) {CS_BEETLES, CS_LIT_NONE, t, 0, level, 1, NULL, 0, NULL, false}
#define SONG(t, file, mode, pct) {CS_SONG, CS_LIT_NONE, t, 0, mode, pct, NULL, 0, file, false}
#define BLACK_PCS (PC(1) | PC(3) | PC(6) | PC(8) | PC(10))

static const cs_step_t s_l1[] = {
    PAGE(S_CO_1P1, CS_LIT_BLACK),
    PAGE(S_CO_1P2, CS_LIT_GROUP2),
    {CS_GROUP, CS_LIT_NONE, S_CO_1T1, 0, 2, 3, NULL, 0, NULL, false},
    PAGE(S_CO_1P3, CS_LIT_GROUP3),
    {CS_GROUP, CS_LIT_NONE, S_CO_1T2, 0, 3, 3, NULL, 0, NULL, false},
};

static const cs_step_t s_l2[] = {
    PAGE_PCS(S_CO_2P1, WHITE_PCS),
    MEET(S_CO_2P2, 60),
    {CS_NAME, CS_LIT_NONE, S_CO_2T1, PC(0), 0, 3, NULL, 0, NULL, false},
    MEET(S_CO_MEET_D, 62),
    MEET(S_CO_MEET_E, 64),
    {CS_NAME, CS_LIT_NONE, S_CO_ASK, PC(0) | PC(2) | PC(4), 0, 6, NULL, 0, NULL, false},
};

static const cs_step_t s_l3[] = {
    PAGE_PCS(S_CO_3P1, PC(5) | PC(7) | PC(9) | PC(11)),
    MEET(S_CO_MEET_F, 65),
    MEET(S_CO_MEET_G, 67),
    MEET(S_CO_MEET_A, 69),
    MEET(S_CO_MEET_B, 71),
    {CS_NAME, CS_LIT_NONE, S_CO_ASK, PC(5) | PC(7) | PC(9) | PC(11), 0, 6, NULL, 0, NULL, false},
    PAGE_PCS(S_CO_3P2, WHITE_PCS),
    {CS_NAME, CS_LIT_NONE, S_CO_ASK, WHITE_PCS, 0, 10, NULL, 0, NULL, false},
};

static const cs_step_t s_l4[] = {
    PAGE_PCS(S_CO_4P1, PC(0)),
    {CS_EVERY, CS_LIT_NONE, S_CO_4T1, 0, 0, 4, NULL, 0, NULL, false},
    PAGE(S_CO_4P2, CS_LIT_NONE),
    {CS_EAR, CS_LIT_NONE, S_CO_4T2, 0, 0, 6, NULL, 0, NULL, false},
};

static const cs_step_t s_l5[] = {
    {CS_PAGE, CS_LIT_KEY, S_CO_5P1, 0, 60, 0, NULL, 0, NULL, false},
    {CS_KEY, CS_LIT_NONE, S_CO_5T1, 0, 60, 3, NULL, 0, NULL, false},
    {CS_SEQ, CS_LIT_NONE, S_CO_5T2, 0, 0, 2, s_mid_cde, 0, NULL, false},
};

// How to sit, press and let go; the keys found by feel
static const cs_step_t s_touch[] = {
    PAGE_PIC(S_CO_TP1, CS_PIC_SIT, NULL),
    PAGE_PIC(S_CO_TP2, CS_PIC_HAND, NULL),
    PAGE(S_CO_TP3, CS_LIT_NONE),
    {CS_DETACH, CS_LIT_NONE, S_CO_TT1, 0, 0, 2, s_cdedc, 0, NULL, false},
    {CS_EVEN, CS_LIT_NONE, S_CO_TT2, 0, 0, 5, NULL, 0, NULL, false},
    PAGE(S_CO_TP4, CS_LIT_NONE),
    PAGE(S_CO_TP5, CS_LIT_GROUP2),
    {CS_NAME, CS_LIT_NONE, S_CO_TT3, PC(0), 0, 3, NULL, 0, NULL, true},
    {CS_NAME, CS_LIT_NONE, S_CO_TT4, PC(2) | PC(5) | PC(7), 0, 4, NULL, 0, NULL, true},
};

static const cs_step_t s_l6[] = {
    PAGE(S_CO_6P1, CS_LIT_NONE),
    PAGE_SEQ(S_CO_6P2, s_rh_up),
    {CS_SEQ, CS_LIT_NONE, S_CO_6T1, 0, 0, 2, s_rh_up, 0, NULL, false},
    {CS_SEQ, CS_LIT_NONE, S_CO_6T2, 0, 0, 2, s_rh_down, 0, NULL, false},
    {CS_SEQ, CS_LIT_NONE, S_CO_STEADY, 0, 1, 2, s_rh_both, 0, NULL, false},
};

static const cs_step_t s_l7[] = {
    PAGE_SEQ(S_CO_7P1, s_lh_up),
    {CS_SEQ, CS_LIT_NONE, S_CO_7T1, 0, 0, 2, s_lh_up, 0, NULL, false},
    {CS_SEQ, CS_LIT_NONE, S_CO_7T2, 0, 0, 2, s_lh_down, 0, NULL, false},
    {CS_SEQ, CS_LIT_NONE, S_CO_STEADY, 0, 1, 2, s_lh_both, 0, NULL, false},
};

// Phase 2: reading, lengths, black keys, the bass, songs - each ends in the mode that
// trains it (Beetles levels, a song in Follow / Train), passed there

static const cs_step_t s_l8[] = {
    PAGE_PIC(S_CO_8P1, CS_PIC_STAFF, s_lines_spaces),
    PAGE_PIC(S_CO_8P2, CS_PIC_TREBLE, s_g4),
    PAGE_PIC(S_CO_8P3, CS_PIC_TREBLE, s_up_c),
    BEETLES(S_CO_8T1, 0),
    PAGE(S_CO_8P4, CS_LIT_NONE),
    BEETLES(S_CO_8T2, 1),
};

static const cs_step_t s_l9[] = {
    PAGE(S_CO_9P1, CS_LIT_NONE),
    {CS_BEAT, CS_LIT_NONE, S_CO_9T1, 0, 0, 8, NULL, 0, NULL, false},
    PAGE_PIC(S_CO_9P2, CS_PIC_LENGTHS, NULL),
    {CS_HOLD, CS_LIT_NONE, S_CO_9T2, 0, 4, 2, NULL, 0, NULL, false},
    {CS_HOLD, CS_LIT_NONE, S_CO_9T3, 0, 2, 2, NULL, 0, NULL, false},
    {CS_HOLD, CS_LIT_NONE, S_CO_9T4, 0, 1, 3, NULL, 0, NULL, false},
    BEETLES(S_CO_9T5, 10),
};

static const cs_step_t s_l10[] = {
    {CS_PAGE, CS_LIT_BLACK, S_CO_10P1, 0, 0, 0, NULL, 0, NULL, false},
    PAGE_PIC(S_CO_10P2, CS_PIC_ACC, s_c_sharp),
    {CS_NAME, CS_LIT_NONE, S_CO_ASK, BLACK_PCS, 0, 5, NULL, 0, NULL, false},
    {CS_NAME, CS_LIT_NONE, S_CO_ASK, BLACK_PCS, 1, 5, NULL, 0, NULL, false},
    {CS_NAME, CS_LIT_NONE, S_CO_ASK, BLACK_PCS, 2, 6, NULL, 0, NULL, false},
    BEETLES(S_CO_10T1, 8),
};

static const cs_step_t s_l11[] = {
    PAGE_PIC(S_CO_11P1, CS_PIC_BASS, s_f3),
    PAGE_PIC(S_CO_11P2, CS_PIC_BASS, s_c3_g3),
    BEETLES(S_CO_11T1, 5),
};

static const cs_step_t s_l12[] = {
    PAGE(S_CO_12P1, CS_LIT_NONE),
    SONG(S_CO_SONG_FOLLOW, "06_jingle_bells.abc", 1, 80),
    PAGE(S_CO_12P2, CS_LIT_NONE),
    SONG(S_CO_SONG_TRAIN, "06_jingle_bells.abc", 2, 70),
    PAGE(S_CO_12P3, CS_LIT_NONE),
    SONG(S_CO_SONG_FOLLOW, "07_happy_birthday.abc", 1, 80),
};

#define LESSON(t, s, exact) {t, s, sizeof(s) / sizeof(s[0]), exact}
static const cs_lesson_t s_lessons[] = {
    LESSON(S_CO_L1, s_l1, false),
    LESSON(S_CO_L2, s_l2, false),
    LESSON(S_CO_L3, s_l3, false),
    LESSON(S_CO_L4, s_l4, false),
    LESSON(S_CO_L5, s_l5, true),
    LESSON(S_CO_LT, s_touch, false),
    LESSON(S_CO_L6, s_l6, true),
    LESSON(S_CO_L7, s_l7, true),
    LESSON(S_CO_L8, s_l8, false),
    LESSON(S_CO_L9, s_l9, false),
    LESSON(S_CO_L10, s_l10, false),
    LESSON(S_CO_L11, s_l11, false),
    LESSON(S_CO_L12, s_l12, false),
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
        // A black key: named as a sharp, a flat, or either (arg 0, 1, 2)
        r->asked_flat = s->arg == 1 || (s->arg == 2 && (next_rand(r) & 1));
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

// A step begins: its first question; the ticks from a moment on
static void begin_step(cs_run_t *r, uint32_t now)
{
    r->done = 0;
    r->octaves = 0;
    r->holding = false;
    r->detach_down = 0;
    r->beat_t0 = now + CS_BEAT_LEAD_MS;
    r->last_beat = -1;
    ask(r, now);
}

static cs_verdict_t advance(cs_run_t *r, uint32_t now)
{
    r->step++;
    if (r->step >= cs_lesson(r->lesson)->n_steps) return CS_LESSON_DONE;
    begin_step(r, now);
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
    begin_step(r, now);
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
    return cs_key_vel(r, pitch, 64, now);
}

// CS_EVEN: this run's presses about as loud, none barely touched
static bool even(const uint8_t *vel, int n)
{
    uint8_t lo = 127, hi = 0;
    for (int i = 0; i < n; i++) {
        if (vel[i] < lo) lo = vel[i];
        if (vel[i] > hi) hi = vel[i];
    }
    return lo >= CS_EVEN_MIN && hi - lo <= CS_EVEN_BAND;
}

cs_verdict_t cs_key_vel(cs_run_t *r, uint8_t pitch, uint8_t velocity, uint32_t now)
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
    case CS_BEAT: {
        // On a tick (the nearest one), each tick once; a tick missed starts the count over
        if ((int32_t)(now - r->beat_t0) < -CS_BEAT_TOL_MS) return CS_IGNORED;
        int32_t since = (int32_t)(now - r->beat_t0) + CS_BEAT_MS / 2;
        int k = since < 0 ? 0 : since / CS_BEAT_MS;
        int32_t err = (int32_t)(now - r->beat_t0) - k * CS_BEAT_MS;
        if (err < 0) err = -err;
        if (err > CS_BEAT_TOL_MS) {
            r->wrong++;
            r->done = 0;
            r->last_beat = -1;
            return CS_WRONG;
        }
        if (k == r->last_beat) return CS_IGNORED;           // a second tap on the same tick
        if (r->last_beat >= 0 && k != r->last_beat + 1) r->done = 0;
        r->last_beat = k;
        if (++r->done >= s->count) return advance(r, now);
        return CS_RIGHT;
    }
    case CS_HOLD:
        if (r->holding) return CS_IGNORED;                  // (another key with it: no matter)
        r->holding = true;
        r->hold_pitch = pitch;
        r->hold_ms = now;
        return CS_IGNORED;
    case CS_DETACH: {
        if (r->detach_down) {
            // Pressed with the last one still down: smudged, that run starts over
            r->wrong++;
            r->seq_pos = 0;
            r->detach_down = pitch;
            return CS_SMUDGE;
        }
        r->detach_down = pitch;
        if (pc != s->seq[r->seq_pos] % 12) {
            r->wrong++;
            r->seq_pos = 0;
            return CS_WRONG;
        }
        if (s->seq[++r->seq_pos]) return CS_RIGHT;
        r->seq_pos = 0;
        return count_right(r, now);
    }
    case CS_EVEN: {
        if (pc != s->arg) {
            r->wrong++;
            return CS_WRONG;
        }
        int n = r->done < CS_SEQ_MAX ? r->done : CS_SEQ_MAX - 1;
        r->vel[n] = velocity;
        if (r->done + 1 < s->count) {
            r->done++;
            return CS_RIGHT;
        }
        if (!even(r->vel, n + 1)) {
            r->wrong++;
            r->done = 0;
            return CS_UNEVEN_LOUD;
        }
        return advance(r, now);
    }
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

uint32_t cs_hold_want_ms(const cs_run_t *r)
{
    const cs_step_t *s = cs_step(r);
    return s && s->kind == CS_HOLD ? (uint32_t)s->arg * CS_BEAT_MS : 0;
}

uint32_t cs_hold_tolerance(uint32_t want_ms)
{
    uint32_t t = want_ms * 30 / 100;
    return t < 250 ? 250 : t;
}

static cs_verdict_t judge_hold(cs_run_t *r, uint32_t held, uint32_t now)
{
    r->holding = false;
    uint32_t want = cs_hold_want_ms(r), tol = cs_hold_tolerance(want);
    if (held + tol < want) {
        r->wrong++;
        return CS_SHORT;
    }
    if (held > want + tol) {
        r->wrong++;
        return CS_LONG;
    }
    return count_right(r, now);
}

cs_verdict_t cs_release(cs_run_t *r, uint8_t pitch, uint32_t now)
{
    const cs_step_t *s = cs_step(r);
    if (s && s->kind == CS_DETACH && pitch == r->detach_down) r->detach_down = 0;
    if (!s || s->kind != CS_HOLD || !r->holding || pitch != r->hold_pitch) return CS_IGNORED;
    return judge_hold(r, now - r->hold_ms, now);
}

cs_verdict_t cs_tick(cs_run_t *r, uint32_t now)
{
    const cs_step_t *s = cs_step(r);
    if (!s || s->kind != CS_HOLD || !r->holding) return CS_IGNORED;
    uint32_t want = cs_hold_want_ms(r), held = now - r->hold_ms;
    if (held <= want + cs_hold_tolerance(want) + CS_BEAT_MS) return CS_IGNORED;
    return judge_hold(r, held, now);
}

int cs_beat_index(const cs_run_t *r, uint32_t now)
{
    if ((int32_t)(now - r->beat_t0) < 0) return -1;
    return (int)((now - r->beat_t0) / CS_BEAT_MS);
}

cs_verdict_t cs_result(cs_run_t *r, int pct, bool passed, uint32_t now)
{
    const cs_step_t *s = cs_step(r);
    if (!s) return CS_IGNORED;
    bool ok = s->kind == CS_BEETLES ? passed : s->kind == CS_SONG ? pct >= s->count : false;
    if (s->kind != CS_BEETLES && s->kind != CS_SONG) return CS_IGNORED;
    if (!ok) return CS_WRONG;
    return advance(r, now);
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
        if (!hint || s->blind) return;
        // The answer, as a page would show it
        switch (s->kind) {
        case CS_GROUP: mode = s->arg == 2 ? CS_LIT_GROUP2 : CS_LIT_GROUP3; break;
        case CS_NAME: mode = CS_LIT_PCS; pcs = (uint16_t)PC(r->asked); break;
        case CS_EVERY: mode = CS_LIT_PCS; pcs = (uint16_t)PC(s->arg); break;
        case CS_KEY: mode = CS_LIT_KEY; break;
        case CS_SEQ: mode = CS_LIT_KEY; key = s->seq[r->seq_pos]; break;   // the next one
        case CS_DETACH: mode = CS_LIT_PCS; pcs = (uint16_t)PC(s->seq[r->seq_pos] % 12); break;
        case CS_EVEN: mode = CS_LIT_PCS; pcs = (uint16_t)PC(s->arg); break;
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
