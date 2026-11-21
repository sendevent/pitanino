// Song model: storage, sorting, timing helpers, format dispatch.

#include <stdlib.h>
#include <string.h>

#include "music_alloc.h"
#include "song.h"

void song_init(song_t *s)
{
    memset(s, 0, sizeof(*s));
    s->tempo_us = 500000;
    s->ts_num = 4;
    s->ts_den = 4;
}

void song_free(song_t *s)
{
    free(s->notes);
    song_init(s);
}

bool song_add_note(song_t *s, const song_note_t *n)
{
    if (s->n_notes >= SONG_MAX_NOTES) return false;
    if (s->n_notes == s->cap_notes) {
        uint32_t cap = s->cap_notes ? s->cap_notes * 2 : 64;
        if (cap > SONG_MAX_NOTES) cap = SONG_MAX_NOTES;
        song_note_t *p = music_realloc(s->notes, cap * sizeof(*p));
        if (p == NULL) return false;
        s->notes = p;
        s->cap_notes = cap;
    }
    s->notes[s->n_notes++] = *n;
    return true;
}

static int note_cmp(const void *a, const void *b)
{
    const song_note_t *x = a, *y = b;
    if (x->start != y->start) return x->start < y->start ? -1 : 1;
    if (x->pitch != y->pitch) return x->pitch < y->pitch ? -1 : 1;
    return 0;
}

void song_finish(song_t *s)
{
    if (s->n_notes > 1) qsort(s->notes, s->n_notes, sizeof(song_note_t), note_cmp);
    // The same key struck twice at once (unison voices, doubled MIDI tracks) is one key
    // press for the player: keep one note, with the longer duration
    uint32_t out = 0;
    for (uint32_t i = 0; i < s->n_notes; i++) {
        if (out > 0 && s->notes[out - 1].start == s->notes[i].start && s->notes[out - 1].pitch == s->notes[i].pitch) {
            if (s->notes[i].dur > s->notes[out - 1].dur) s->notes[out - 1].dur = s->notes[i].dur;
            continue;
        }
        s->notes[out++] = s->notes[i];
    }
    s->n_notes = out;
    uint32_t end = 0;
    for (uint32_t i = 0; i < s->n_notes; i++) {
        uint32_t e = s->notes[i].start + s->notes[i].dur;
        if (e > end) end = e;
    }
    if (end > s->length) s->length = end;
}

uint32_t song_ticks_per_bar(const song_t *s)
{
    uint32_t den = s->ts_den ? s->ts_den : 4;
    return (uint32_t)s->ts_num * SONG_PPQ * 4 / den;
}

static uint32_t bar_len(const song_t *s)
{
    uint32_t b = song_ticks_per_bar(s);
    return b ? b : SONG_PPQ * 4;
}

uint32_t song_bar_shift(const song_t *s)
{
    uint32_t b = bar_len(s);
    return (b - s->bar_offset % b) % b;
}

uint32_t song_bar_index(const song_t *s, uint32_t tick)
{
    uint32_t b = bar_len(s), off = s->bar_offset % b;
    if (off == 0) return tick / b;
    return tick < off ? 0 : (tick - off) / b + 1;
}

uint32_t song_bar_start(const song_t *s, uint32_t k)
{
    uint32_t b = bar_len(s), off = s->bar_offset % b;
    if (off == 0) return k * b;
    return k == 0 ? 0 : off + (k - 1) * b;
}

uint32_t song_ticks_to_ms(const song_t *s, uint32_t ticks, float tempo_scale)
{
    if (tempo_scale <= 0.0f) tempo_scale = 1.0f;
    double ms = (double)ticks * s->tempo_us / SONG_PPQ / tempo_scale / 1000.0 + 0.5;
    return ms >= 4294967295.0 ? UINT32_MAX : (uint32_t)ms;   // saturate instead of overflowing
}

float song_bpm(const song_t *s)
{
    return s->tempo_us ? 60000000.0f / (float)s->tempo_us : 120.0f;
}

float song_beat_bpm(const song_t *s)
{
    uint32_t bar = song_ticks_per_bar(s), per_bar = s->ts_num ? s->ts_num : 4;
    uint32_t beat = bar / per_bar;
    if (!beat) return song_bpm(s);
    return song_bpm(s) * (float)SONG_PPQ / (float)beat;
}

int song_level(const song_t *s)
{
    bool used[128] = {false};
    bool two_hands = false;
    uint32_t shortest = UINT32_MAX;
    int distinct = 0;
    for (uint32_t i = 0; i < s->n_notes; i++) {
        const song_note_t *n = &s->notes[i];
        if (!used[n->pitch & 0x7F]) distinct++;
        used[n->pitch & 0x7F] = true;
        if (n->staff == STAFF_BASS) two_hands = true;
        if (n->dur && n->dur < shortest) shortest = n->dur;
    }
    int points = 0;
    if (distinct > 7) points++;
    if (two_hands) points++;
    if (shortest < SONG_PPQ / 2 || song_bpm(s) > 132.0f) points++;
    if (s->n_notes > 80) points++;
    return points == 0 ? 1 : points < 3 ? 2 : 3;
}

const char *song_err_name(song_err_t e)
{
    switch (e) {
    case SONG_OK: return "ok";
    case SONG_ERR_NOMEM: return "out of memory";
    case SONG_ERR_FORMAT: return "unknown format";
    case SONG_ERR_UNSUPPORTED: return "unsupported";
    case SONG_ERR_TOO_BIG: return "too many notes";
    case SONG_ERR_EMPTY: return "no notes";
    }
    return "?";
}

song_err_t song_parse(const uint8_t *data, size_t len, song_t *out, song_status_t *st)
{
    if (len >= 4 && memcmp(data, "MThd", 4) == 0) return song_parse_midi(data, len, out, st);
    return song_parse_abc((const char *)data, len, out, st);
}
