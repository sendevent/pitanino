// Practice history lines (see history.h).

#include <stdio.h>
#include <string.h>

#include "history.h"

static int16_t clamp16(float v)
{
    if (!(v >= 0.0f)) return -1;          // negative or NaN: not applicable
    if (v > 32767.0f) return 32767;
    return (int16_t)(v + 0.5f);
}

void history_from_run(history_rec_t *r, uint32_t seq, const char *song, const practice_t *p)
{
    memset(r, 0, sizeof(*r));
    practice_summary_t s = practice_summarize(p);
    r->seq = seq;
    r->mode = (uint8_t)p->cfg.mode;
    // The separator and control characters cannot appear in the stored name
    size_t i = 0;
    for (; song && song[i] && i < HISTORY_SONG_LEN - 1; i++) {
        unsigned char c = (unsigned char)song[i];
        r->song[i] = (c == ';' || c < 0x20 || c == 0x7F) ? '_' : (char)c;
    }
    // Don't cut a multi-byte UTF-8 character in half: if the copy stopped early and its
    // last character is incomplete, drop that character
    if (song && song[i]) {
        size_t lead = i;
        while (lead > 0 && ((unsigned char)r->song[lead - 1] & 0xC0) == 0x80) lead--;
        if (lead > 0 && ((unsigned char)r->song[lead - 1] & 0xC0) == 0xC0) {
            unsigned char b = (unsigned char)r->song[lead - 1];
            size_t need = b >= 0xF0 ? 4 : b >= 0xE0 ? 3 : 2;
            if (i - (lead - 1) < need) i = lead - 1;
        }
    }
    r->song[i] = '\0';
    r->accuracy = clamp16(s.accuracy_pct);
    r->timing_ms = clamp16(s.timing_mean_abs_ms);
    r->duration_pct = clamp16(s.duration_pct);
    r->tempo_bpm = clamp16(s.tempo_bpm);
    r->keys = p->stats.keys;
    r->elapsed_s = p->stats.elapsed_ms / 1000;
    r->best_streak = p->stats.best_streak;
    r->score = p->stats.score;
}

static int16_t na(int16_t v)
{
    return v < -1 ? -1 : v;               // everything history_parse accepts back
}

size_t history_format(char *buf, size_t len, const history_rec_t *r)
{
    if (r->mode >= PRACTICE_MODE_COUNT || memchr(r->song, ';', strnlen(r->song, HISTORY_SONG_LEN)) ||
        memchr(r->song, '\n', strnlen(r->song, HISTORY_SONG_LEN))) {
        if (len) buf[0] = '\0';
        return 0;
    }
    int n = snprintf(buf, len, "%lu;%u;%s;%d;%d;%d;%d;%lu;%lu;%lu;%lu\n", (unsigned long)r->seq,
                     (unsigned)r->mode, r->song, na(r->accuracy), na(r->timing_ms), na(r->duration_pct), na(r->tempo_bpm),
                     (unsigned long)r->keys, (unsigned long)r->elapsed_s, (unsigned long)r->best_streak,
                     (unsigned long)r->score);
    if (n < 0 || (size_t)n >= len) {
        if (len) buf[0] = '\0';
        return 0;
    }
    return (size_t)n;
}

// Parse a decimal number from [*p, end); accepts a leading '-' when `neg_ok`
static bool num(const char **p, const char *end, bool neg_ok, long long lo, long long hi, long long *out)
{
    const char *s = *p;
    bool neg = false;
    if (s < end && *s == '-' && neg_ok) {
        neg = true;
        s++;
    }
    if (s >= end || *s < '0' || *s > '9') return false;
    long long v = 0;
    while (s < end && *s >= '0' && *s <= '9') {
        v = v * 10 + (*s - '0');
        if (v > 4294967295LL) return false;
        s++;
    }
    if (neg) v = -v;
    if (v < lo || v > hi) return false;
    *out = v;
    *p = s;
    return true;
}

static bool sep(const char **p, const char *end)
{
    if (*p >= end || **p != ';') return false;
    (*p)++;
    return true;
}

bool history_parse(const char *line, size_t len, history_rec_t *r)
{
    const char *p = line, *end = line + len;
    while (end > p && (end[-1] == '\n' || end[-1] == '\r')) end--;
    memset(r, 0, sizeof(*r));
    long long v;
    if (!num(&p, end, false, 0, 4294967295LL, &v) || !sep(&p, end)) return false;
    r->seq = (uint32_t)v;
    if (!num(&p, end, false, 0, PRACTICE_MODE_COUNT - 1, &v) || !sep(&p, end)) return false;
    r->mode = (uint8_t)v;
    size_t n = 0;
    while (p < end && *p != ';') {
        if (n >= HISTORY_SONG_LEN - 1) return false;
        r->song[n++] = *p++;
    }
    r->song[n] = '\0';
    if (!sep(&p, end)) return false;
    int16_t *small[4] = {&r->accuracy, &r->timing_ms, &r->duration_pct, &r->tempo_bpm};
    for (int i = 0; i < 4; i++) {
        if (!num(&p, end, true, -1, 32767, &v) || !sep(&p, end)) return false;
        *small[i] = (int16_t)v;
    }
    uint32_t *big[4] = {&r->keys, &r->elapsed_s, &r->best_streak, &r->score};
    for (int i = 0; i < 4; i++) {
        if (!num(&p, end, false, 0, 4294967295LL, &v)) return false;
        *big[i] = (uint32_t)v;
        if (i < 3 && !sep(&p, end)) return false;
    }
    // Fields added by newer firmware may follow: ignore them
    return p == end || *p == ';';
}
