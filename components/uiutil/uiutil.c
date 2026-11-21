#include <limits.h>
// See uiutil.h.

#include "uiutil.h"

void uu_name_tidy(const char *in, char *out, size_t len)
{
    if (!out || len == 0) return;
    size_t o = 0;
    bool word_start = true;
    for (; in && *in && o + 1 < len; in++) {
        char c = *in;
        if (c == ' ') {
            if (o > 0 && out[o - 1] != ' ') out[o++] = ' ';
            word_start = true;
            continue;
        }
        if (c >= 'A' && c <= 'Z' && !word_start) c = (char)(c - 'A' + 'a');
        else if (c >= 'a' && c <= 'z' && word_start) c = (char)(c - 'a' + 'A');
        out[o++] = c;
        word_start = false;
    }
    while (o > 0 && out[o - 1] == ' ') o--;
    out[o] = '\0';
}

void uu_name_for_keys(const char *in, char *out, size_t len)
{
    if (!out || len == 0) return;
    size_t o = 0;
    for (; in && *in && o + 1 < len; in++) {
        char c = *in;
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        if ((c >= 'A' && c <= 'Z') || (c == ' ' && o > 0 && out[o - 1] != ' ')) out[o++] = c;
    }
    out[o] = '\0';
}

int64_t uu_tick_px(int64_t tick, int px_per_beat)
{
    int64_t a = tick * px_per_beat;
    return a >= 0 ? a / SONG_PPQ : -((-a + SONG_PPQ - 1) / SONG_PPQ);
}

uint32_t uu_first_note(const song_t *s, int64_t tick)
{
    uint32_t lo = 0, hi = s ? s->n_notes : 0;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        if ((int64_t)s->notes[mid].start < tick) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

uint32_t uu_longest_note(const song_t *s)
{
    uint32_t m = 0;
    for (uint32_t i = 0; s && i < s->n_notes; i++) {
        if (s->notes[i].dur > m) m = s->notes[i].dur;
    }
    return m;
}

int uu_step_wrap(int value, int dir, int step, int lo, int hi)
{
    if (value < lo) value = lo;
    if (value > hi) value = hi;
    int v = value + dir * step;
    if (v > hi) return value == hi ? lo : hi;   // first to the end, then around
    if (v < lo) return value == lo ? hi : lo;
    return v;
}

int uu_keyboard_follow(int low, int pitch)
{
    if (low < 0) low = 0;
    low -= low % 12;
    if (pitch >= 0 && pitch < 128) {
        while (pitch > low + UU_KEYS - 1) low += 12;
        while (pitch < low) low -= 12;
    }
    if (low < 0) low = 0;
    if (low > 72) low = 72;                    // (C5: the top key is G9, MIDI's last)
    return low;
}

int uu_start_offset(int raw)
{
    if (raw < 0 || raw > 127 || raw % 12 != 0) return INT_MIN;
    return UU_KEYBOARD_LO - raw;
}

int uu_offset_follow(int offset, int pitch)
{
    if (pitch < 0 || pitch > 127) return offset;
    return offset + UU_KEYBOARD_LO - uu_keyboard_follow(UU_KEYBOARD_LO, pitch);
}

float uu_pot_ratio(int mv, int vdd_mv)
{
    if (vdd_mv <= 0) return -1.0f;
    if (mv < 0) mv = 0;
    if (mv * 100 > vdd_mv * 85) return -1.0f;  // R above ~5.7 x the pull-up: open
    return (float)mv / (float)(vdd_mv - mv);
}

float uu_pot_pos(float ratio, float top, bool reversed)
{
    if (top < UU_POT_TOP_MIN) top = UU_POT_TOP_MIN;
    float x = ratio / top;
    if (x < 0.0f) x = 0.0f;
    if (x > 1.0f) x = 1.0f;
    return reversed ? 1.0f - x : x;
}

float uu_pot_learn(float top, float ratio)
{
    if (top < UU_POT_TOP_MIN) top = UU_POT_TOP_MIN;
    if (ratio > top && ratio <= UU_POT_TOP_MAX) top = ratio;
    return top;
}

void uu_knob_init(uu_knob_t *k)
{
    k->out = -1.0f;
    k->ref = 0.0f;
    k->beyond = 0;
    k->still = 0;
    k->following = false;
}

static float knob_abs(float x)
{
    return x < 0.0f ? -x : x;
}

float uu_knob_step(uu_knob_t *k, float pos)
{
    if (k->out < 0.0f) {                       // the first reading is where the knob is
        k->out = k->ref = pos;
        return k->out;
    }
    if (!k->following) {
        if (knob_abs(pos - k->out) >= UU_KNOB_WAKE) {
            if (++k->beyond < UU_KNOB_CONFIRM) return k->out;
            k->following = true;
            k->ref = pos;
            k->still = 0;
        } else {
            k->beyond = 0;
            return k->out;
        }
    }
    k->out = pos;
    if (knob_abs(pos - k->ref) >= UU_KNOB_STILL) {
        k->ref = pos;
        k->still = 0;
    } else if (++k->still >= UU_KNOB_IDLE) {
        k->following = false;
        k->beyond = 0;
    }
    return k->out;
}
