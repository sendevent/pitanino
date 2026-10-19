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
    r->level = -1;
    r->accuracy = clamp16(s.accuracy_pct);
    r->timing_ms = clamp16(s.timing_mean_abs_ms);
    r->duration_pct = clamp16(s.duration_pct);
    r->tempo_bpm = clamp16(s.tempo_bpm);
    r->keys = p->stats.keys;
    r->elapsed_s = p->stats.elapsed_ms / 1000;
    r->best_streak = p->stats.best_streak;
    r->score = p->stats.score;
    const practice_stats_t *st = &p->stats;
    uint32_t c[6] = {st->early, st->on_time, st->late, st->dur_short, st->dur_good, st->dur_long};
    uint16_t *out[6] = {&r->early, &r->on_time, &r->late, &r->dur_short, &r->dur_good, &r->dur_long};
    for (int i = 0; i < 6; i++) *out[i] = (uint16_t)(c[i] > 65535 ? 65535 : c[i]);
}

static int16_t na(int16_t v)
{
    return v < -1 ? -1 : v;               // everything history_parse accepts back
}

size_t history_format(char *buf, size_t len, const history_rec_t *r)
{
    if (r->mode >= HISTORY_MODE_COUNT || memchr(r->song, ';', strnlen(r->song, HISTORY_SONG_LEN)) ||
        memchr(r->song, '\n', strnlen(r->song, HISTORY_SONG_LEN))) {
        if (len) buf[0] = '\0';
        return 0;
    }
    for (size_t i = 0; i < HISTORY_NAME_LEN && r->player[i]; i++) {
        unsigned char c = (unsigned char)r->player[i];
        if (c < 0x20 || c > 0x7E || c == ';') {
            if (len) buf[0] = '\0';
            return 0;
        }
    }
    int level = r->level >= 0 && r->level <= 15 ? r->level : -1;
    int profile = r->profile >= 0 && r->profile <= 7 ? r->profile : -1;
    int n = snprintf(buf, len, "%lu;%u;%s;%d;%d;%d;%d;%lu;%lu;%lu;%lu;%lu;%u;%u;%u;%u;%u;%u;%d;%.16s;%d\n", (unsigned long)r->seq,
                     (unsigned)r->mode, r->song, na(r->accuracy), na(r->timing_ms), na(r->duration_pct), na(r->tempo_bpm),
                     (unsigned long)r->keys, (unsigned long)r->elapsed_s, (unsigned long)r->best_streak,
                     (unsigned long)r->score, (unsigned long)r->time, r->early, r->on_time, r->late, r->dur_short,
                     r->dur_good, r->dur_long, level, r->player, profile);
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

void history_set_player(history_rec_t *r, const char *name)
{
    size_t i = 0;
    for (; name && name[i] && i < HISTORY_NAME_LEN - 1; i++) {
        unsigned char c = (unsigned char)name[i];
        r->player[i] = (c < 0x20 || c > 0x7E || c == ';') ? '_' : (char)c;
    }
    r->player[i] = '\0';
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
    if (!num(&p, end, false, 0, HISTORY_MODE_COUNT - 1, &v) || !sep(&p, end)) return false;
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
    r->level = -1;                                  // older lines: the game level is unknown
    r->profile = -1;                                // ... and whose run it was
    if (p == end) return true;                      // a line from older firmware
    if (!sep(&p, end) || !num(&p, end, false, 0, 4294967295LL, &v)) return false;
    r->time = (uint32_t)v;
    uint16_t *counts[6] = {&r->early, &r->on_time, &r->late, &r->dur_short, &r->dur_good, &r->dur_long};
    for (int i = 0; i < 6; i++) {
        if (!sep(&p, end) || !num(&p, end, false, 0, 65535, &v)) return false;
        *counts[i] = (uint16_t)v;
    }
    if (p == end) return true;                      // no level and player yet
    if (!sep(&p, end) || !num(&p, end, true, -1, 15, &v)) return false;
    r->level = (int8_t)v;
    if (!sep(&p, end)) return false;
    size_t k = 0;
    while (p < end && *p != ';') {
        unsigned char c = (unsigned char)*p;
        if (k >= HISTORY_NAME_LEN - 1 || c < 0x20 || c > 0x7E) return false;
        r->player[k++] = *p++;
    }
    r->player[k] = '\0';
    if (p == end) return true;                      // no profile yet
    if (*p != ';') return false;
    // The profile; something else there (fields of a newer layout): ignored, as the rest
    const char *q = p + 1;
    if (num(&q, end, true, -1, 7, &v) && (q == end || *q == ';')) r->profile = (int8_t)v;
    return true;
}

int history_medals(int best)
{
    return best >= 95 ? 3 : best >= 80 ? 2 : best >= 60 ? 1 : 0;
}

int32_t history_day_number(int y, int m, int d)
{
    // Howard Hinnant's days_from_civil
    y -= m <= 2;
    int32_t era = (y >= 0 ? y : y - 399) / 400;
    int32_t yoe = y - era * 400;
    int32_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

int history_weekday(int32_t day)
{
    int w = (int)((day + 3) % 7);                   // 1970-01-01 was a Thursday
    return w < 0 ? w + 7 : w;
}

uint8_t history_week_mask(const int32_t *days, int n, int32_t today)
{
    int32_t monday = today - history_weekday(today);
    uint8_t mask = 0;
    for (int i = 0; i < n; i++) {
        int32_t k = days[i] - monday;
        if (k >= 0 && k < 7 && days[i] <= today) mask |= (uint8_t)(1u << k);
    }
    return mask;
}
