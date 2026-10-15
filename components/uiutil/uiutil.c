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

int uu_step_wrap(int value, int dir, int step, int lo, int hi)
{
    if (value < lo) value = lo;
    if (value > hi) value = hi;
    int v = value + dir * step;
    if (v > hi) return value == hi ? lo : hi;   // first to the end, then around
    if (v < lo) return value == lo ? hi : lo;
    return v;
}
