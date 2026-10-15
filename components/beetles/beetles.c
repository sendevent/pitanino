// See beetles.h.

#include <string.h>

#include "beetles.h"

// From easy to hard. Treble first (the right hand around middle C), then the name
// alone (find the key, see where the beetle sits), wider ranges, ledger lines, the
// bass clef, both clefs, and black keys last.
// Then note lengths: the key is held for the note's value (whole, half, quarter...).
// The first levels forgive the octave (the name is what is learnt there).
static const bt_level_t s_levels[] = {
    {60, 67, BT_CLEF_TREBLE, false, false, 3000, 0, true},  // 1: C4..G4 (5 white keys)
    {60, 72, BT_CLEF_TREBLE, false, false, 3000, 0, true},  // 2: C4..C5
    {60, 72, BT_CLEF_TREBLE, false, true, 6000, 0, false},  // 3: the name only, C4..C5
    {60, 79, BT_CLEF_TREBLE, false, false, 6000, 0, true},  // 4: C4..G5
    {57, 83, BT_CLEF_TREBLE, false, false, 6000, 0, false}, // 5: A3..B5 (ledger lines; fits the key strip)
    {43, 60, BT_CLEF_BASS, false, false, 5000, 0, false},   // 6: bass G2..C4
    {40, 64, BT_CLEF_BASS, false, false, 0, 0, false},      // 7: bass E2..E4 (ledger lines)
    {48, 72, BT_CLEF_BOTH, false, false, 0, 0, false},      // 8: both clefs C3..C5
    {60, 72, BT_CLEF_TREBLE, true, false, 6000, 0, false},  // 9: sharps and flats C4..C5
    {48, 83, BT_CLEF_BOTH, true, false, 0, 0, false},       // 10: everything C3..B5 (three octaves)
    {60, 67, BT_CLEF_TREBLE, false, false, 3000,            // 11: lengths: whole, half, quarter
     BT_L_WHOLE | BT_L_HALF | BT_L_QUARTER, false},
    {60, 72, BT_CLEF_TREBLE, false, false, 0,               // 12: ... and eighths
     BT_L_WHOLE | BT_L_HALF | BT_L_QUARTER | BT_L_EIGHTH, false},
    {48, 72, BT_CLEF_BOTH, false, false, 0,                 // 13: all lengths, both clefs
     BT_L_WHOLE | BT_L_DOTTED_HALF | BT_L_HALF | BT_L_QUARTER | BT_L_EIGHTH, false},
};

static const uint8_t s_len_of_bit[5] = {BT_LEN_EIGHTH, BT_LEN_QUARTER, BT_LEN_HALF, BT_LEN_DOTTED_HALF, BT_LEN_WHOLE};

int bt_level_count(void)
{
    return (int)(sizeof(s_levels) / sizeof(s_levels[0]));
}

const bt_level_t *bt_level(int i)
{
    if (i < 0) i = 0;
    if (i >= bt_level_count()) i = bt_level_count() - 1;
    return &s_levels[i];
}

static bool is_black(int p)
{
    int pc = p % 12;
    return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}

static uint32_t next_rand(bt_round_t *r)
{
    // xorshift32: small, and repeatable from a seed for the tests
    uint32_t x = r->rng ? r->rng : 0x9E3779B9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    r->rng = x;
    return x;
}

// Weight of a note: more for what is not mastered yet, and for what was missed now
static uint32_t weight(const bt_round_t *r, int i)
{
    uint32_t m = r->mastery ? r->mastery[r->pool[i]] : 0;
    return 4 + (255 - m) / 32 + 6u * r->misses[i];
}

static void show_next(bt_round_t *r, uint32_t now_ms)
{
    const bt_level_t *lv = bt_level(r->level);
    uint32_t total = 0;
    for (int i = 0; i < r->n_pool; i++) {
        if (i != r->cur_idx || r->n_pool == 1) total += weight(r, i);
    }
    uint32_t pick = next_rand(r) % (total ? total : 1);
    int idx = 0;
    for (int i = 0; i < r->n_pool; i++) {
        if (i == r->cur_idx && r->n_pool > 1) continue;   // never the same note twice in a row
        uint32_t w = weight(r, i);
        if (pick < w) {
            idx = i;
            break;
        }
        pick -= w;
    }
    r->cur_idx = idx;
    uint8_t p = r->pool[idx];
    r->cur.pitch = p;
    r->cur.acc = is_black(p) ? ((next_rand(r) & 1) ? 1 : -1) : 0;
    r->cur.staff = lv->clef == BT_CLEF_BASS ? 1 : lv->clef == BT_CLEF_BOTH ? (p < 60 ? 1 : (p == 60 ? (uint8_t)(next_rand(r) & 1) : 0)) : 0;
    // A length from the level's ones (none: only the key counts)
    r->cur.len = 0;
    if (lv->lengths) {
        uint8_t opts[5];
        int n = 0;
        for (int b = 0; b < 5; b++) {
            if (lv->lengths & (1 << b)) opts[n++] = s_len_of_bit[b];
        }
        r->cur.len = opts[next_rand(r) % (uint32_t)n];
    }
    r->cur_wrong = false;
    r->cur_octave = false;
    r->holding = false;
    r->shown_ms = now_ms;
    r->stat[idx].asked++;
    r->asked++;
}

void bt_start(bt_round_t *r, int level, uint32_t seed, uint8_t *mastery, uint32_t now_ms)
{
    memset(r, 0, sizeof(*r));
    if (level < 0) level = 0;
    if (level >= bt_level_count()) level = bt_level_count() - 1;
    r->level = level;
    r->rng = seed ? seed : 1;
    r->mastery = mastery;
    r->cur_idx = -1;
    const bt_level_t *lv = bt_level(level);
    for (int p = lv->lo; p <= lv->hi && r->n_pool < BT_MAX_POOL; p++) {
        if (is_black(p) && !lv->accidentals) continue;
        r->stat[r->n_pool].pitch = (uint8_t)p;
        r->pool[r->n_pool++] = (uint8_t)p;
    }
    show_next(r, now_ms);
}

bool bt_done(const bt_round_t *r)
{
    return r->asked > BT_ROUND || (r->asked == BT_ROUND && r->cur_idx < 0);
}

// The current note is done: counted (right only when the key was right first time
// and, on length levels, held right), then the next one or the end of the round.
// `len` is how the length went (BT_RIGHT when there is none).
static void complete(bt_round_t *r, uint8_t pitch, uint32_t reaction_ms, bt_answer_t len, uint32_t now_ms)
{
    bool length_ok = len == BT_RIGHT;
    int i = r->cur_idx;
    const bt_level_t *lv = bt_level(r->level);
    // Shown where it was asked (middle C may be on either staff); a name-only answer
    // in another octave goes where that key is written
    r->answered = r->cur;
    if (pitch != r->cur.pitch) {
        r->answered.pitch = pitch;
        r->answered.staff = lv->clef == BT_CLEF_BASS || (lv->clef == BT_CLEF_BOTH && pitch < 60) ? 1 : 0;
    }
    if (!r->cur_wrong) {
        // The key was found at once (the note's mastery and reaction count from that)
        if (r->mastery) {
            int gain = reaction_ms < 1500 ? 30 : reaction_ms < 3000 ? 15 : 5;
            int m = r->mastery[pitch] + gain;
            r->mastery[pitch] = (uint8_t)(m > 255 ? 255 : m);
        }
    }
    if (!r->cur_wrong && length_ok) {
        r->right++;
        r->stat[i].first_try++;
        r->streak++;
        if (r->streak > r->best_streak) r->best_streak = r->streak;
    } else {
        r->streak = 0;
        if (!length_ok) r->misses[i]++;                 // a length wrong: this note comes back too
    }
    if (r->n_log < BT_ROUND) {
        bt_log_t *l = &r->log[r->n_log++];
        l->pitch = r->cur.pitch;
        l->acc = r->cur.acc;
        l->ms = (uint16_t)(reaction_ms > BT_CAP_MS ? BT_CAP_MS : reaction_ms);
        l->outcome = r->cur_wrong || len == BT_LONG ? BT_OUT_HELP
                   : len == BT_SHORT || r->cur_octave || reaction_ms > BT_SLOW_MS ? BT_OUT_SLOW : BT_OUT_FAST;
    }
    r->holding = false;
    if (r->asked >= BT_ROUND) {
        r->cur_idx = -1;                                // the round is over
        r->asked = BT_ROUND;
        return;
    }
    show_next(r, now_ms);
}

bt_answer_t bt_answer(bt_round_t *r, uint8_t pitch, uint32_t now_ms)
{
    if (bt_done(r) || r->cur_idx < 0 || r->holding) return BT_WRONG;
    int i = r->cur_idx;
    uint8_t want = r->cur.pitch;
    // Name-only levels: the name fits every octave in the level's range ("C": C4 or C5)
    const bt_level_t *lv = bt_level(r->level);
    if (lv->find && pitch != want && pitch % 12 == want % 12 && pitch >= lv->lo && pitch <= lv->hi) want = pitch;
    if (pitch != want) {
        bool octave = pitch % 12 == want % 12;
        // On the staff the octave is part of reading the note: a slip like any other
        // (name-only levels outside their range, and the first levels: just try again)
        bool slip = !octave || (!lv->find && !lv->octave_ok);
        if (octave) r->cur_octave = true;
        if (!r->cur_wrong && slip) {
            r->misses[i]++;
            r->wrong_keys++;
            if (r->mastery) r->mastery[want] = r->mastery[want] > 40 ? (uint8_t)(r->mastery[want] - 40) : 0;
        }
        if (slip) {
            r->cur_wrong = true;
            r->streak = 0;
        }
        return octave ? BT_OCTAVE : BT_WRONG;
    }
    uint32_t took = now_ms - r->shown_ms;
    if (r->cur.len) {
        // Now it has to be held for the note's length
        r->holding = true;
        r->hold_pitch = pitch;
        r->press_ms = now_ms;
        r->reaction_ms = took;
        return BT_HOLD;
    }
    complete(r, pitch, took, BT_RIGHT, now_ms);
    return BT_RIGHT;
}

uint32_t bt_len_tolerance(uint32_t want_ms)
{
    // 30 %, but at least 250 ms - or 40 % for short notes, so an eighth (375 ms) and a
    // quarter (750 ms) barely overlap
    uint32_t t = want_ms * 3 / 10, floor = want_ms * 4 / 10;
    if (floor > 250) floor = 250;
    return t < floor ? floor : t;
}

static bt_answer_t judge(bt_round_t *r, uint32_t held, uint32_t now_ms)
{
    uint32_t want = (uint32_t)r->cur.len * BT_BEAT_MS / 2;
    uint32_t tol = bt_len_tolerance(want);
    bt_answer_t v = held + tol < want ? BT_SHORT : held > want + tol ? BT_LONG : BT_RIGHT;
    if (v == BT_RIGHT) r->len_good++;
    else if (v == BT_SHORT) r->len_short++;
    else r->len_long++;
    complete(r, r->hold_pitch, r->reaction_ms, v, now_ms);
    return v;
}

bt_answer_t bt_release(bt_round_t *r, uint8_t pitch, uint32_t now_ms)
{
    if (!r->holding || pitch != r->hold_pitch) return BT_WRONG;
    return judge(r, now_ms - r->press_ms, now_ms);
}

bt_answer_t bt_tick(bt_round_t *r, uint32_t now_ms)
{
    if (!r->holding) return BT_WRONG;
    uint32_t want = (uint32_t)r->cur.len * BT_BEAT_MS / 2;
    uint32_t held = now_ms - r->press_ms;
    // Still down well past the window: it was too long whatever comes; go on
    if (held > want + bt_len_tolerance(want) + 600) return judge(r, held, now_ms);
    return BT_WRONG;
}

bool bt_hold(const bt_round_t *r, uint32_t now_ms, uint32_t *held_ms, uint32_t *want_ms)
{
    if (!r->holding) return false;
    *held_ms = now_ms - r->press_ms;
    *want_ms = (uint32_t)r->cur.len * BT_BEAT_MS / 2;
    return true;
}

void bt_shown(bt_round_t *r, uint32_t now_ms)
{
    if (r->cur_idx >= 0) r->shown_ms = now_ms;
}

bool bt_hint_due(const bt_round_t *r, uint32_t now_ms)
{
    if (r->cur_idx < 0 || r->holding) return false;
    if (r->cur_wrong || r->cur_octave) return true;
    uint16_t h = bt_level(r->level)->hint_ms;
    return h && now_ms - r->shown_ms >= h;
}

void bt_resume(bt_round_t *r, uint32_t now_ms)
{
    if (r->cur_idx < 0) return;
    r->holding = false;
    r->shown_ms = now_ms;
}

bt_result_t bt_result(const bt_round_t *r)
{
    bt_result_t res = {0};
    if (r->asked > 0) res.pct = r->right * 100 / r->asked;
    // The median: one note that took ages doesn't spoil the round
    uint16_t ms[BT_ROUND];
    int n = r->n_log;
    for (int i = 0; i < n; i++) {
        int j = i;
        for (; j > 0 && ms[j - 1] > r->log[i].ms; j--) ms[j] = ms[j - 1];
        ms[j] = r->log[i].ms;
    }
    if (n > 0) res.median_ms = n % 2 ? ms[n / 2] : ((uint32_t)ms[n / 2 - 1] + ms[n / 2]) / 2;
    res.passed = bt_done(r) && res.pct >= BT_PASS_PCT && res.median_ms <= BT_PASS_MS;
    return res;
}
