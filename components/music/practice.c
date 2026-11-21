// Practice engine (see practice.h).

#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "music_alloc.h"
#include "practice.h"

#define DUR_TOLERANCE      0.30f      // held length within +-30% of the written length...
#define DUR_TOLERANCE_MS   120        // ...or within this many ms, whichever is larger
#define GAME_HIT_POINTS    100
#define GAME_MIN_POINTS    20
#define GAME_DUR_BONUS     50
#define GAME_MAX_MULT      4

static const char *const s_mode_names[PRACTICE_MODE_COUNT] = {"Free play", "Follow", "Train", "Game"};

const char *practice_mode_name(practice_mode_t m)
{
    return (unsigned)m < PRACTICE_MODE_COUNT ? s_mode_names[m] : "?";
}

practice_cfg_t practice_default_cfg(practice_mode_t mode)
{
    practice_cfg_t c = {
        .mode = mode,
        .tempo_scale = 1.0f,
        .wait_for_notes = mode == PRACTICE_FOLLOW,
        .patience_ticks = mode == PRACTICE_TRAIN ? SONG_PPQ : 0,   // about a beat
        .hands = PRACTICE_HANDS_BOTH,
        .window_ms = 200,
        .lead_in_ms = mode == PRACTICE_FREE ? 0 : 2000,
        .lives = 5,                    // forgiving: a beginner misses a few at first
    };
    return c;
}

void practice_game_level(practice_cfg_t *c, int level)
{
    static const uint16_t window[PRACTICE_GAME_LEVELS] = {300, 200, 120};
    static const uint8_t lives[PRACTICE_GAME_LEVELS] = {7, 5, 3};
    static const float speed[PRACTICE_GAME_LEVELS] = {0.6f, 0.8f, 1.0f};
    if (level < 0) level = 0;
    if (level >= PRACTICE_GAME_LEVELS) level = PRACTICE_GAME_LEVELS - 1;
    static const uint16_t gap[PRACTICE_GAME_LEVELS] = {SONG_PPQ, SONG_PPQ / 2, 0};
    c->window_ms = window[level];
    c->lives = lives[level];
    c->tempo_scale *= speed[level];
    c->gap_ticks = gap[level];
    c->single = level == 0;
    c->endless = level == 0;
}

static bool is_timed(const practice_t *p)
{
    return p->cfg.mode == PRACTICE_GAME || !p->cfg.wait_for_notes;
}

// Engine clock for a caller timestamp: the signed difference keeps working when the
// caller's 32-bit millisecond clock wraps around, and a timestamp taken just before
// practice_start (a frame or key event already in flight) counts as the start
static uint32_t engine_ms(const practice_t *p, uint32_t raw)
{
    int32_t d = (int32_t)(raw - p->start_raw);
    return d < 0 ? 0 : (uint32_t)d;
}

int64_t practice_tick_time_ms(const practice_t *p, uint32_t tick)
{
    if (!p->song) return p->t0_ms;
    return p->t0_ms + (int64_t)((double)tick * p->ms_per_tick + 0.5);
}

int32_t practice_position(const practice_t *p)
{
    if (!p->song) return 0;
    if (p->waiting) return (int32_t)p->frozen_pos;
    // floor, not truncation: 1 ms before the first beat must not read as tick 0
    double ticks = floor((double)((int64_t)p->now_ms - p->t0_ms) / p->ms_per_tick + 1e-6);
    if (ticks > 2e9) ticks = 2e9;
    if (ticks < -2e9) ticks = -2e9;
    return (int32_t)ticks;
}

static uint32_t written_ms(const practice_t *p, uint32_t i)
{
    double ms = (double)p->song->notes[i].dur * p->ms_per_tick;
    if (ms > 4e9) ms = 4e9;
    return ms < 1.0 ? 1 : (uint32_t)(ms + 0.5);
}

// GAME levels: only notes at least gap_ticks after the last one to catch stay (and,
// single, only the highest of a chord); the others are skipped
static void thin_out(practice_t *p)
{
    if (!p->cfg.gap_ticks && !p->cfg.single) return;
    const song_t *s = p->song;
    int64_t last = INT64_MIN / 2;
    int32_t kept = -1;                 // the note kept at `last` (single: one per moment)
    for (uint32_t i = 0; i < s->n_notes; i++) {
        if (p->notes[i].state == NOTE_SKIPPED) continue;
        int64_t start = s->notes[i].start;
        bool skip;
        if (start == last) {
            skip = p->cfg.single;
            if (skip && kept >= 0 && s->notes[i].pitch > s->notes[kept].pitch) {
                p->notes[kept].state = NOTE_SKIPPED;    // a higher one of the same chord
                kept = (int32_t)i;
                skip = false;
                p->stats.expected--;
            }
        } else {
            skip = start - last < p->cfg.gap_ticks;
            if (!skip) {
                last = start;
                kept = (int32_t)i;
            }
        }
        if (skip) {
            p->notes[i].state = NOTE_SKIPPED;
            p->stats.expected--;
        }
    }
}

bool practice_start(practice_t *p, const song_t *song, const practice_cfg_t *cfg, uint32_t now_ms)
{
    memset(p, 0, sizeof(*p));
    p->cfg = *cfg;
    if (!(p->cfg.tempo_scale > 0.05f && p->cfg.tempo_scale < 20.0f)) p->cfg.tempo_scale = 1.0f;
    if (p->cfg.hands == 0) p->cfg.hands = PRACTICE_HANDS_BOTH;
    if (p->cfg.mode == PRACTICE_FREE) song = NULL;
    p->start_raw = now_ms;
    p->t0_ms = p->cfg.lead_in_ms;
    p->stats.vel_min = 255;
    p->stats.lives = p->cfg.lives ? p->cfg.lives : 3;

    if (song && song->n_notes > 0) {
        p->notes = music_calloc(song->n_notes, sizeof(practice_note_t));
        if (!p->notes) {
            p->finished = true;      // nothing to play, but safe to tick/free
            return false;
        }
        p->song = song;
        uint32_t tempo = song->tempo_us ? song->tempo_us : 500000;
        p->ms_per_tick = (double)tempo / SONG_PPQ / 1000.0 / p->cfg.tempo_scale;
        p->start_scale = p->cfg.tempo_scale;
        for (uint32_t i = 0; i < song->n_notes; i++) {
            uint8_t hand = song->notes[i].staff == STAFF_BASS ? PRACTICE_HAND_LEFT : PRACTICE_HAND_RIGHT;
            if (p->cfg.hands & hand) {
                p->stats.expected++;
            } else {
                p->notes[i].state = NOTE_SKIPPED;
            }
        }
        if (p->cfg.mode == PRACTICE_GAME) thin_out(p);
    }
    return true;
}

void practice_set_tempo(practice_t *p, float scale, uint32_t now_raw)
{
    if (!p->song || !(scale > 0.05f && scale < 20.0f) || scale == p->cfg.tempo_scale) return;
    uint32_t now = engine_ms(p, now_raw);
    if (now > p->now_ms) p->now_ms = now;
    // Keep the exact (fractional) position at now: tick 0 moves instead. While
    // waiting the song stands at frozen_pos (the release re-bases t0 from it anyway)
    double pos = p->waiting ? (double)p->frozen_pos : ((double)((int64_t)p->now_ms - p->t0_ms)) / p->ms_per_tick;
    p->ms_per_tick = p->ms_per_tick * p->cfg.tempo_scale / scale;
    p->t0_ms = (int64_t)p->now_ms - (int64_t)floor(pos * p->ms_per_tick + 0.5);
    p->cfg.tempo_scale = scale;
}

void practice_free(practice_t *p)
{
    free(p->notes);
    p->notes = NULL;
    p->song = NULL;
}

static void break_streak(practice_t *p)
{
    p->stats.streak = 0;
    p->stats.combo = 0;
}

static int verdict(uint32_t held, uint32_t want)
{
    uint32_t tol = (uint32_t)(want * DUR_TOLERANCE);
    if (tol < DUR_TOLERANCE_MS) tol = DUR_TOLERANCE_MS;
    if ((uint64_t)held + tol < want) return -1;
    if (held > (uint64_t)want + tol) return 1;
    return 0;
}

// A key that belonged to written note `idx` went up: judge how long it was held
static void release(practice_t *p, uint32_t idx)
{
    practice_note_t *n = &p->notes[idx];
    n->held_ms = p->now_ms - n->press_ms;
    n->state = NOTE_DONE;

    practice_stats_t *st = &p->stats;
    int v = verdict(n->held_ms, written_ms(p, idx));
    st->dur_checked++;
    if (v < 0) {
        st->dur_short++;
    } else if (v > 0) {
        st->dur_long++;
    } else {
        st->dur_good++;
        if (p->cfg.mode == PRACTICE_GAME && st->lives > 0) st->score += GAME_DUR_BONUS;
    }
}

static void finish(practice_t *p)
{
    if (p->finished) return;
    // Keys still down count as released now, so the numbers do not change afterwards
    if (p->song) {
        for (int k = 0; k < 128; k++) {
            if (p->held_note[k]) release(p, p->held_note[k] - 1);
            p->held_note[k] = 0;
        }
    }
    p->finished = true;
    p->stats.elapsed_ms = p->now_ms;
}

// Index of the next written note that still waits to be played (not skipped/resolved)
static uint32_t next_pending(practice_t *p)
{
    uint32_t n = p->song ? p->song->n_notes : 0;
    while (p->first_pending < n && p->notes[p->first_pending].state != NOTE_PENDING) p->first_pending++;
    return p->first_pending;
}

static void advance(practice_t *p, uint32_t raw)
{
    uint32_t t = engine_ms(p, raw);
    if (t < p->now_ms) t = p->now_ms;   // clock must not go backwards
    p->now_ms = t;
}

void practice_tick(practice_t *p, uint32_t now_raw)
{
    if (p->paused) return;
    advance(p, now_raw);
    if (p->finished) return;
    uint32_t now = p->now_ms;
    p->stats.elapsed_ms = now;
    if (!p->song) return;

    const song_t *s = p->song;
    for (int k = 0; k < 128; k++) {
        if (p->held_note[k]) {
            practice_note_t *n = &p->notes[p->held_note[k] - 1];
            n->held_ms = now - n->press_ms;
        }
    }

    if (is_timed(p)) {
        if (p->waiting) {
            // Standing at an overdue note (chord): until all of it is played or the
            // patience runs out; then the song goes on from where it stopped
            bool all = true;
            for (uint32_t i = next_pending(p); i < s->n_notes && s->notes[i].start == p->wait_tick; i++) {
                if (p->notes[i].state == NOTE_PENDING) all = false;
            }
            uint32_t stood = now - p->wait_since_ms;
            if (!all && (p->cfg.patience_ticks == PRACTICE_PATIENCE_ALWAYS ||
                         stood < (double)p->cfg.patience_ticks * p->ms_per_tick)) {
                return;
            }
            p->waiting = false;
            p->t0_ms = (int64_t)now - (int64_t)((double)p->frozen_pos * p->ms_per_tick + 0.5);
        }
        // Notes whose window has passed without their key are missed (after the song
        // stood at them for the patience, if any)
        for (uint32_t i = next_pending(p); i < s->n_notes; i++) {
            if (practice_tick_time_ms(p, s->notes[i].start) + p->cfg.window_ms >= (int64_t)now) break;
            if (p->notes[i].state != NOTE_PENDING) continue;
            if (p->cfg.patience_ticks && !(p->waited_valid && p->waited_tick == s->notes[i].start)) {
                p->frozen_pos = (uint32_t)(practice_position(p) > 0 ? practice_position(p) : 0);
                p->waiting = true;
                p->wait_tick = s->notes[i].start;
                p->wait_since_ms = now;
                p->waited_valid = true;
                p->waited_tick = s->notes[i].start;
                return;
            }
            p->notes[i].state = NOTE_MISSED;
            p->stats.missed++;
            break_streak(p);
            if (p->cfg.mode != PRACTICE_GAME) continue;
            // A missed chord costs one life, not one per note
            if (p->miss_tick_valid && p->miss_tick == s->notes[i].start) continue;
            p->miss_tick_valid = true;
            p->miss_tick = s->notes[i].start;
            if (p->stats.lives > 0 && --p->stats.lives == 0 && !p->cfg.endless) {
                finish(p);
                return;
            }
        }
        int64_t end = practice_tick_time_ms(p, s->length) + p->cfg.window_ms;
        if ((int64_t)now > end) finish(p);
        return;
    }

    // Wait mode: time runs until the next unplayed note, then stands still until all
    // notes written at that moment (a chord) have been pressed
    if (p->waiting) {
        bool all = true;
        for (uint32_t i = next_pending(p); i < s->n_notes && s->notes[i].start == p->wait_tick; i++) {
            if (p->notes[i].state == NOTE_PENDING) all = false;
        }
        if (!all) return;
        p->waiting = false;
        p->t0_ms = (int64_t)now - (int64_t)((double)p->wait_tick * p->ms_per_tick + 0.5);
    }
    uint32_t j = next_pending(p);
    int32_t pos = practice_position(p);
    if (j < s->n_notes) {
        if (pos >= 0 && (uint32_t)pos >= s->notes[j].start) {
            p->waiting = true;
            p->wait_tick = s->notes[j].start;
            p->frozen_pos = s->notes[j].start;
        }
    } else if (pos >= 0 && (uint32_t)pos >= s->length) {
        finish(p);
    }
}

// The written note a pressed key belongs to, or UINT32_MAX
static uint32_t match(practice_t *p, uint8_t pitch)
{
    const song_t *s = p->song;
    uint32_t now = p->now_ms;
    if (!is_timed(p)) {
        // Wait mode: the notes we are waiting at, or (while the song still moves) the
        // next ones up to one timing window early. Never notes further ahead.
        int64_t window_ticks = (int64_t)(p->cfg.window_ms / p->ms_per_tick);
        int64_t limit = p->waiting ? (int64_t)p->wait_tick : (int64_t)practice_position(p) + window_ticks;
        for (uint32_t i = next_pending(p); i < s->n_notes && (int64_t)s->notes[i].start <= limit; i++) {
            if (p->notes[i].state == NOTE_PENDING && s->notes[i].pitch == pitch) return i;
        }
        return UINT32_MAX;
    }
    if (p->waiting) {
        // Standing at an overdue note: only that moment's notes, however late now
        for (uint32_t i = next_pending(p); i < s->n_notes && s->notes[i].start <= p->wait_tick; i++) {
            if (p->notes[i].state == NOTE_PENDING && s->notes[i].pitch == pitch) return i;
        }
        return UINT32_MAX;
    }
    // Timed: the closest unplayed note of this pitch within the window
    int64_t best_diff = INT64_MAX;
    uint32_t best = UINT32_MAX;
    for (uint32_t i = next_pending(p); i < s->n_notes; i++) {
        int64_t diff = (int64_t)now - practice_tick_time_ms(p, s->notes[i].start);   // + late
        if (diff < -(int64_t)p->cfg.window_ms) break;     // later notes are even further away
        if (p->notes[i].state != NOTE_PENDING || s->notes[i].pitch != pitch) continue;
        if (diff > p->cfg.window_ms) continue;            // too late (tick() marks it missed)
        int64_t ad = diff < 0 ? -diff : diff;
        if (ad < best_diff) {
            best_diff = ad;
            best = i;
        }
    }
    return best;
}

void practice_note_on(practice_t *p, uint8_t pitch, uint8_t vel, uint32_t now_raw)
{
    if (p->paused) return;
    pitch &= 0x7F;
    practice_tick(p, now_raw);
    if (p->finished) return;
    if (p->held_note[pitch]) practice_note_off(p, pitch, now_raw);   // missed key-up

    practice_stats_t *st = &p->stats;
    st->keys++;
    if (vel < st->vel_min) st->vel_min = vel;
    if (vel > st->vel_max) st->vel_max = vel;
    st->vel_sum += vel;
    if (!p->song) return;

    uint32_t best = match(p, pitch);
    if (best == UINT32_MAX) {
        st->wrong++;
        break_streak(p);
        return;
    }

    const song_t *s = p->song;
    practice_note_t *n = &p->notes[best];
    n->state = NOTE_HELD;
    n->press_ms = p->now_ms;
    n->held_ms = 0;
    p->held_note[pitch] = best + 1;
    st->hit++;
    st->streak++;
    if (st->streak > st->best_streak) st->best_streak = st->streak;

    if (is_timed(p)) {
        int64_t diff = (int64_t)p->now_ms - practice_tick_time_ms(p, s->notes[best].start);
        n->timing_ms = (int16_t)(diff > 32767 ? 32767 : diff < -32768 ? -32768 : diff);
        st->timed_hits++;
        st->timing_sum_ms += diff;
        st->timing_abs_sum_ms += (uint64_t)(diff < 0 ? -diff : diff);
        if (diff < -PRACTICE_ON_TIME_MS) st->early++;
        else if (diff > PRACTICE_ON_TIME_MS) st->late++;
        else st->on_time++;
    }
    if (p->cfg.mode == PRACTICE_GAME) {
        int64_t ad = n->timing_ms < 0 ? -n->timing_ms : n->timing_ms;
        int32_t pts = GAME_HIT_POINTS - (int32_t)(ad * GAME_HIT_POINTS / (p->cfg.window_ms ? p->cfg.window_ms : 1));
        if (pts < GAME_MIN_POINTS) pts = GAME_MIN_POINTS;
        st->combo++;
        uint32_t mult = 1 + st->combo / 10;
        if (mult > GAME_MAX_MULT) mult = GAME_MAX_MULT;
        st->score += (uint32_t)pts * mult;
        if (p->cfg.speed_up && st->combo % PRACTICE_SPEEDUP_EVERY == 0) {
            float limit = p->start_scale * PRACTICE_SPEEDUP_MAX;
            float next = p->cfg.tempo_scale * PRACTICE_SPEEDUP_STEP;
            if (next > limit) next = limit;
            if (next > p->cfg.tempo_scale) {
                practice_set_tempo(p, next, now_raw);
                st->speedups++;
            }
        }
    }
    practice_tick(p, now_raw);   // a completed chord may release the wait right away
}

void practice_note_off(practice_t *p, uint8_t pitch, uint32_t now_raw)
{
    if (p->paused) now_raw = p->paused_raw;    // a key let go during a pause: at the pause
    pitch &= 0x7F;
    uint32_t idx = p->held_note[pitch];
    p->held_note[pitch] = 0;
    if (p->finished) return;           // results are final once the run is over
    advance(p, now_raw);
    if (idx != 0 && p->song) release(p, idx - 1);
    practice_tick(p, now_raw);
}

void practice_pause(practice_t *p, uint32_t now_raw)
{
    if (p->paused || p->finished) return;
    practice_tick(p, now_raw);
    p->paused = true;
    p->paused_raw = now_raw;
}

void practice_resume(practice_t *p, uint32_t now_raw)
{
    if (!p->paused) return;
    p->paused = false;
    // The engine clock is the caller's clock minus start_raw: moving the start by the
    // paused time makes the pause not exist for the song
    p->start_raw += now_raw - p->paused_raw;
}

bool practice_paused(const practice_t *p)
{
    return p->paused;
}

void practice_stop(practice_t *p, uint32_t now_raw)
{
    if (p->paused) practice_resume(p, now_raw);
    practice_tick(p, now_raw);
    p->stopped = true;
    finish(p);
}

bool practice_finished(const practice_t *p)
{
    return p->finished;
}

float practice_fill(const practice_t *p, uint32_t i)
{
    if (!p->song || !p->notes || i >= p->song->n_notes) return 0.0f;
    const practice_note_t *n = &p->notes[i];
    if (n->state != NOTE_HELD && n->state != NOTE_DONE) return 0.0f;
    uint32_t held = n->state == NOTE_HELD ? p->now_ms - n->press_ms : n->held_ms;
    return (float)held / (float)written_ms(p, i);
}

int practice_length_verdict(const practice_t *p, uint32_t i)
{
    if (!p->song || !p->notes || i >= p->song->n_notes) return -1;
    const practice_note_t *n = &p->notes[i];
    if (n->state != NOTE_HELD && n->state != NOTE_DONE) return -1;
    uint32_t held = n->state == NOTE_HELD ? p->now_ms - n->press_ms : n->held_ms;
    return verdict(held, written_ms(p, i));
}

practice_summary_t practice_summarize(const practice_t *p)
{
    const practice_stats_t *st = &p->stats;
    practice_summary_t r = {
        .accuracy_pct = -1.0f,
        .timing_mean_abs_ms = -1.0f,
        .timing_bias_ms = 0.0f,
        .duration_pct = -1.0f,
        .tempo_bpm = -1.0f,
        .notes_per_min = 0.0f,
        .vel_mean = st->keys ? (float)st->vel_sum / st->keys : 0.0f,
    };
    if (p->song && st->expected + st->wrong > 0) {
        r.accuracy_pct = 100.0f * st->hit / (float)(st->expected + st->wrong);
    }
    if (st->timed_hits) {
        r.timing_mean_abs_ms = (float)st->timing_abs_sum_ms / st->timed_hits;
        r.timing_bias_ms = (float)st->timing_sum_ms / st->timed_hits;
    }
    if (st->dur_checked) r.duration_pct = 100.0f * st->dur_good / st->dur_checked;

    uint32_t playing_ms = st->elapsed_ms > p->cfg.lead_in_ms ? st->elapsed_ms - p->cfg.lead_in_ms : 0;
    if (playing_ms > 0) r.notes_per_min = st->keys * 60000.0f / playing_ms;
    if (p->song) {
        if (is_timed(p)) {
            r.tempo_bpm = song_bpm(p->song) * p->cfg.tempo_scale;
        } else if (playing_ms > 0) {
            // Wait mode: the pace the song was actually played at
            int32_t pos = practice_position(p);
            uint32_t played = pos > 0 ? (uint32_t)pos : 0;
            if (played > p->song->length) played = p->song->length;
            r.tempo_bpm = (float)played / SONG_PPQ * 60000.0f / playing_ms;
        }
    }
    return r;
}
