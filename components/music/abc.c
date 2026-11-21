// ABC notation parser: the subset described in docs/SONG_FORMAT.md.
//
// One pass over the text, line by line. Every voice collects "raw" notes on its own
// timeline plus repeat/ending markers at bar lines; a second step expands the repeats
// voice by voice into the song so playback is linear. All parser state lives in one
// heap block (reentrant, and keeps the ESP32 task stack small). The input is not
// NUL-terminated, so every scan is bounded by an explicit end index.

#include <stdlib.h>
#include <string.h>

#include "music_alloc.h"
#include "song.h"

#define MAX_VOICES   16
#define MAX_CHORD    16                // notes kept per chord / tie group
#define MAX_MARKERS  512               // repeat and ending markers, all voices (RAM)
#define MAX_DUR      (1u << 28)        // longest single note or rest, ticks
#define MAX_TICKS    (1u << 30)        // longest raw voice timeline, ticks
#define MAX_OUT      (1u << 31)        // longest expanded song, ticks
#define NUM_CAP      1000000u          // numbers in the music saturate just above this
#define ACC_UNSET    127
#define WHOLE        (4u * SONG_PPQ)
#define DEFAULT_TEMPO_US 600000u       // Q:1/4=100, the documented default

enum { MK_START, MK_END, MK_ENDING };
enum { CLEF_NONE, CLEF_TREBLE, CLEF_BASS };

typedef struct {
    uint32_t start, dur;
    int16_t base;                      // pitch without accidental: ties carry accidentals
    uint8_t pitch;
    int8_t acc;
} raw_note_t;

typedef struct {
    uint32_t t;
    uint8_t kind;
    uint16_t mask;                     // MK_ENDING: bit n set = plays on pass n
} marker_t;

typedef struct {
    char id[16];
    bool named;
    uint8_t staff;
    raw_note_t *notes;
    uint32_t n_notes, cap_notes;
    marker_t *marks;
    uint32_t n_marks, cap_marks;
    uint32_t cursor, bar_start, overlay_end;
    int8_t key_acc[7];                 // by letter index C..B
    int8_t bar_acc[128];               // accidentals written in this bar, by base pitch
    uint32_t tup_p, tup_q, tup_left;
    uint32_t brk_num, brk_den;         // broken-rhythm factor for the next group
    // Last note group (note, chord or rest): target of '>' '<' and '-'
    bool last_valid;
    uint32_t last_dur;
    uint32_t grp[MAX_CHORD], n_grp;
    uint32_t ties[MAX_CHORD], n_ties;  // notes waiting for a tie partner
    uint32_t cand[MAX_CHORD], n_cand;  // the same, while the next group is parsed
} voice_t;

typedef struct {
    const char *s;
    size_t len;
    song_t *song;
    int line;
    song_err_t err;
    int err_line;
    char msg[sizeof(((song_status_t *)0)->msg)];
    bool in_body, seen_x, done;
    bool blank;                        // blank line(s) seen since the last music line
    bool have_title, have_m, have_l, have_q, have_k;
    bool bar_offset_set;               // the first bar line was seen (pickup measured)
    uint32_t l_num, l_den;             // unit note length
    uint32_t m_num, m_den;             // current meter (multi-measure rests, tuplets)
    int key_fifths;                    // key for voices created from now on
    bool key_exp;                      // ... "exp": only the listed accidentals
    int8_t key_mods[7];                // ... explicit accidentals per letter (ACC_UNSET: none)
    bool field_inline;                 // the field being read is inline ([K:...])
    bool default_bass;                 // K: clef=bass before any voice exists
    uint32_t total_notes, total_marks;
    voice_t v[MAX_VOICES];
    int nv, cur;
} abc_t;

typedef struct {
    int base, letter;
    int8_t acc;                        // as written, SONG_ACC_NONE if not
    uint32_t num, den;                 // length as a multiple of L
} note_tok_t;

typedef struct { uint64_t n, d; } frac_t;

// ---------------------------------------------------------------- small helpers

static bool fail(abc_t *p, song_err_t e, const char *msg)
{
    if (p->err == SONG_OK) {
        p->err = e;
        p->err_line = p->line;
        size_t n = strlen(msg);
        if (n >= sizeof(p->msg)) n = sizeof(p->msg) - 1;
        memcpy(p->msg, msg, n);
        p->msg[n] = '\0';
    }
    return false;
}

static bool is_digit(char c) { return c >= '0' && c <= '9'; }
static bool is_space(char c) { return c == ' ' || c == '\t'; }
static bool is_alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
static char lower(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }

static int letter_index(char c)
{
    switch (lower(c)) {
    case 'c': return 0;
    case 'd': return 1;
    case 'e': return 2;
    case 'f': return 3;
    case 'g': return 4;
    case 'a': return 5;
    case 'b': return 6;
    }
    return -1;
}

static int clampi(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }

// Reads digits, saturating at NUM_CAP + 1 so huge numbers cannot overflow
static uint32_t read_num(const char *s, size_t *i, size_t e)
{
    uint32_t n = 0;
    while (*i < e && is_digit(s[*i])) {
        if (n <= NUM_CAP) n = n * 10 + (uint32_t)(s[*i] - '0');
        (*i)++;
    }
    return n > NUM_CAP ? NUM_CAP + 1 : n;
}

static size_t find(const char *s, size_t i, size_t e, char c)
{
    while (i < e && s[i] != c) i++;
    return i;
}

// Where a comment starts: a '%' that is not written as "\%" and not inside "quotes"
// (chord symbols and annotations, e.g. "50%")
static size_t comment_start(const char *s, size_t i, size_t e)
{
    bool quoted = false;
    for (; i < e; i++) {
        if (s[i] == '\\' && i + 1 < e && s[i + 1] == '%') {
            i++;
            continue;
        }
        if (s[i] == '"') quoted = !quoted;
        else if (s[i] == '%' && !quoted) return i;
    }
    return e;
}

static size_t skip_space(const char *s, size_t i, size_t e)
{
    while (i < e && is_space(s[i])) i++;
    return i;
}

static bool prefix_ci(const char *s, size_t a, size_t b, const char *w)
{
    size_t n = strlen(w);
    if (b - a < n) return false;
    for (size_t k = 0; k < n; k++)
        if (lower(s[a + k]) != lower(w[k])) return false;
    return true;
}

// Next whitespace-separated token; quoted parts may contain spaces
static bool next_token(const char *s, size_t *i, size_t e, size_t *ta, size_t *tb)
{
    *i = skip_space(s, *i, e);
    if (*i >= e) return false;
    *ta = *i;
    bool quoted = false;
    while (*i < e && (quoted || !is_space(s[*i]))) {
        if (s[*i] == '"') quoted = !quoted;
        (*i)++;
    }
    *tb = *i;
    return true;
}

static uint64_t gcd64(uint64_t a, uint64_t b)
{
    while (b) {
        uint64_t t = a % b;
        a = b;
        b = t;
    }
    return a;
}

// a *= n/d. False when the numerator overflows (far too long anyway); a denominator
// overflow means "vanishingly short" and yields 0.
static bool fmul(frac_t *a, uint64_t n, uint64_t d)
{
    uint64_t g = gcd64(n, a->d);
    if (g > 1) { n /= g; a->d /= g; }
    g = gcd64(a->n, d);
    if (g > 1) { a->n /= g; d /= g; }
    if (n && a->n > UINT64_MAX / n) return false;
    a->n *= n;
    if (d && a->d > UINT64_MAX / d) {
        a->n = 0;
        a->d = 1;
        return true;
    }
    a->d *= d;
    return true;
}

static bool grow(void **ptr, uint32_t *cap, uint32_t need, size_t elem)
{
    if (need <= *cap) return true;
    uint32_t c = *cap ? *cap * 2 : 64;
    if (c < need) c = need;
    void *q = music_realloc(*ptr, (size_t)c * elem);
    if (q == NULL) return false;
    *ptr = q;
    *cap = c;
    return true;
}

// ---------------------------------------------------------------- header fields

static void key_accidentals(int fifths, int8_t acc[7])
{
    static const uint8_t sharp_order[7] = {3, 0, 4, 1, 5, 2, 6};   // F C G D A E B
    memset(acc, 0, 7);
    for (int k = 0; k < fifths && k < 7; k++) acc[sharp_order[k]] = 1;
    for (int k = 0; k < -fifths && k < 7; k++) acc[sharp_order[6 - k]] = -1;
}

// Clef name (value of clef= when `full`, otherwise a bare word in V:/K:)
static int clef_value(const char *s, size_t a, size_t b, bool full)
{
    if (a < b && s[a] == '"') a++;
    if (prefix_ci(s, a, b, "bass")) return CLEF_BASS;
    if (prefix_ci(s, a, b, "treble") || prefix_ci(s, a, b, "alto") || prefix_ci(s, a, b, "tenor"))
        return CLEF_TREBLE;
    if (full && a < b) {
        if (s[a] == 'F') return CLEF_BASS;
        if (s[a] == 'G' || s[a] == 'C' || prefix_ci(s, a, b, "perc") || prefix_ci(s, a, b, "none"))
            return CLEF_TREBLE;
    }
    return CLEF_NONE;
}

static int scan_clef(const char *s, size_t i, size_t e)
{
    int clef = CLEF_NONE;
    size_t ta, tb;
    while (next_token(s, &i, e, &ta, &tb)) {
        int c = prefix_ci(s, ta, tb, "clef=") ? clef_value(s, ta + 5, tb, true)
                                              : clef_value(s, ta, tb, false);
        if (c != CLEF_NONE) clef = c;
    }
    return clef;
}

typedef struct {
    bool tonic;                        // false: K: without a key (e.g. only clef=)
    int fifths;
    bool minor;
    int clef;
    bool exp;                          // "exp": the key has only the listed accidentals
    int8_t mods[7];                    // "^f _b =c": per letter C..B, ACC_UNSET when not listed
} key_info_t;

// A key's accidentals per letter: from the fifths (none with "exp"), then the listed ones
static void key_set(int fifths, bool exp, const int8_t mods[7], int8_t acc[7])
{
    key_accidentals(exp ? 0 : fifths, acc);
    for (int l = 0; l < 7; l++) {
        if (mods[l] != ACC_UNSET) acc[l] = mods[l];
    }
}

// Key modifiers after the key and mode: "exp", "^f", "__b", "=c" (each a word)
static void key_mods(const char *s, size_t i, size_t e, key_info_t *k)
{
    size_t ta, tb;
    while (next_token(s, &i, e, &ta, &tb)) {
        if (tb - ta == 3 && prefix_ci(s, ta, tb, "exp")) {
            k->exp = true;
            continue;
        }
        size_t j = ta;
        int acc = 0;
        if (s[j] == '=') {
            j++;
        } else {
            while (j < tb && (s[j] == '^' || s[j] == '_') && j - ta < 2) acc += s[j++] == '^' ? 1 : -1;
            if (acc == 0) continue;
        }
        if (j + 1 != tb) continue;                     // exactly one letter after the signs
        char c = (char)(s[j] & ~0x20);
        if (c < 'A' || c > 'G') continue;
        k->mods[letter_index(c)] = (int8_t)acc;
    }
}

// "clef=bass", "middle=d": a word followed by '=' is a setting, not a key
static bool is_setting(const char *s, size_t i, size_t e)
{
    while (i < e && is_alpha(s[i])) i++;
    return i < e && s[i] == '=';
}

static key_info_t parse_key(const char *s, size_t i, size_t e)
{
    static const int8_t letter_fifths[7] = {0, 2, 4, -1, 1, 3, 5};    // C D E F G A B
    key_info_t k = {.clef = CLEF_NONE};
    memset(k.mods, ACC_UNSET, sizeof(k.mods));
    i = skip_space(s, i, e);
    if (i >= e || prefix_ci(s, i, e, "none")) {
        k.tonic = true;                // "K:" and "K:none" mean C
        if (i < e) i += 4;
    } else if (s[i] == 'H' && i + 1 < e && lower(s[i + 1]) == 'p') {
        k.tonic = true;                // Highland pipes: played as written
        i += 2;
    } else if ((s[i] >= 'A' && s[i] <= 'G') || (s[i] >= 'a' && s[i] <= 'g' && !is_setting(s, i, e))) {
        k.tonic = true;                // "K:em" is E minor too
        int f = letter_fifths[letter_index((char)(s[i] & ~0x20))];
        i++;
        if (i < e && s[i] == '#') { f += 7; i++; }
        else if (i < e && s[i] == 'b') { f -= 7; i++; }
        size_t w = skip_space(s, i, e), we = w;
        while (we < e && is_alpha(s[we])) we++;
        int shift = 0;
        bool mode = true;
        if (we - w == 1 && lower(s[w]) == 'm') { shift = -3; k.minor = true; }
        else if (we - w < 3) mode = false;
        else if (prefix_ci(s, w, we, "min") || prefix_ci(s, w, we, "aeo")) { shift = -3; k.minor = true; }
        else if (prefix_ci(s, w, we, "maj") || prefix_ci(s, w, we, "ion")) shift = 0;
        else if (prefix_ci(s, w, we, "mix")) shift = -1;
        else if (prefix_ci(s, w, we, "dor")) shift = -2;
        else if (prefix_ci(s, w, we, "phr")) shift = -4;
        else if (prefix_ci(s, w, we, "lyd")) shift = 1;
        else if (prefix_ci(s, w, we, "loc")) shift = -5;
        else mode = false;
        if (mode) i = we;              // otherwise the word is scanned for a clef below
        k.fifths = clampi(f + shift, -7, 7);
        key_mods(s, i, e, &k);
    }
    k.clef = scan_clef(s, i, e);
    return k;
}

static bool parse_meter(const char *s, size_t i, size_t e, uint32_t *num, uint32_t *den)
{
    i = skip_space(s, i, e);
    while (e > i && is_space(s[e - 1])) e--;
    if (i >= e) return false;
    if (e - i == 1 && s[i] == 'C') { *num = 4; *den = 4; return true; }
    if (e - i == 2 && s[i] == 'C' && s[i + 1] == '|') { *num = 2; *den = 2; return true; }
    if (prefix_ci(s, i, e, "none")) { *num = 4; *den = 4; return true; }
    uint32_t n = 0;
    bool any = false;
    while (i < e && s[i] != '/') {     // numerator, maybe "2+3" or "(2+3)"
        if (is_digit(s[i])) {
            n += read_num(s, &i, e);
            if (n > 1000) n = 1000;
            any = true;
        } else if (s[i] == '+' || s[i] == '(' || s[i] == ')' || is_space(s[i])) {
            i++;
        } else {
            return false;
        }
    }
    if (!any || i >= e) return false;
    i = skip_space(s, i + 1, e);
    if (i >= e || !is_digit(s[i])) return false;
    uint32_t d = read_num(s, &i, e);
    if (n < 1 || n > 255 || d < 1 || d > 64) return false;
    *num = n;
    *den = d;
    return true;
}

static bool parse_unit(const char *s, size_t i, size_t e, uint32_t *num, uint32_t *den)
{
    i = skip_space(s, i, e);
    if (i >= e || !is_digit(s[i])) return false;
    uint32_t n = read_num(s, &i, e), d = 1;
    i = skip_space(s, i, e);
    if (i < e && s[i] == '/') {
        i = skip_space(s, i + 1, e);
        if (i >= e || !is_digit(s[i])) return false;
        d = read_num(s, &i, e);
    }
    if (n < 1 || n > 64 || d < 1 || d > 1024) return false;
    *num = n;
    *den = d;
    return true;
}

// "1/4=100", "3/8=60", "1/4 1/8=60", "\"Allegro\" 1/4=120", or a plain "100" (quarters)
static bool parse_tempo(const char *s, size_t i, size_t e, uint32_t *us)
{
    size_t eq = e;
    bool quoted = false;
    for (size_t k = i; k < e; k++) {
        if (s[k] == '"') quoted = !quoted;
        else if (!quoted && s[k] == '=') { eq = k; break; }
    }
    uint64_t bn = 0, bd = 1, bpm = 0;
    int terms = 0;
    if (eq < e) {
        quoted = false;
        for (size_t k = i; k < eq;) {
            if (s[k] == '"') { quoted = !quoted; k++; continue; }
            if (quoted || !is_digit(s[k])) { k++; continue; }
            uint64_t a = read_num(s, &k, eq), b = 1;
            if (k < eq && s[k] == '/') {
                k++;
                b = read_num(s, &k, eq);
            }
            if (a == 0 || b == 0 || a > 64 || b > 1024 || bd > 1u << 20 || ++terms > 8) return false;
            bn = bn * b + a * bd;      // sum of beat fractions
            bd *= b;
        }
        if (bn == 0) { bn = 1; bd = 4; }
        size_t k = skip_space(s, eq + 1, e);
        if (k >= e || !is_digit(s[k])) return false;
        bpm = read_num(s, &k, e);
    } else {
        quoted = false;
        for (size_t k = i; k < e; k++) {
            if (s[k] == '"') quoted = !quoted;
            else if (!quoted && is_digit(s[k])) { bpm = read_num(s, &k, e); break; }
        }
        bn = 1;
        bd = 4;
    }
    if (bpm == 0 || bpm > 10000) return false;
    uint64_t t = 60000000ull * bd / (bpm * 4 * bn);
    if (t < 1000 || t > 60000000ull) return false;
    *us = (uint32_t)t;
    return true;
}

static void set_title(abc_t *p, size_t a, size_t b)
{
    const char *s = p->s;
    a = skip_space(s, a, b);
    while (b > a && is_space(s[b - 1])) b--;
    size_t n = b - a;
    if (n >= SONG_TITLE_LEN) {
        n = SONG_TITLE_LEN - 1;
        // Don't cut a UTF-8 sequence in half
        while (n > 0 && ((unsigned char)s[a + n] & 0xC0) == 0x80) n--;
    }
    // "\%" is a written percent sign (a bare % starts a comment)
    size_t o = 0;
    for (size_t k = 0; k < n; k++) {
        if (s[a + k] == '\\' && k + 1 < n && s[a + k + 1] == '%') continue;
        p->song->title[o++] = s[a + k];
    }
    p->song->title[o] = '\0';
    p->have_title = true;
}

// ---------------------------------------------------------------- voices

static void voice_init(abc_t *p, voice_t *v)
{
    memset(v, 0, sizeof(*v));
    key_set(p->key_fifths, p->key_exp, p->key_mods, v->key_acc);
    memset(v->bar_acc, ACC_UNSET, sizeof(v->bar_acc));
    v->brk_num = v->brk_den = 1;
}

static voice_t *voice_cur(abc_t *p)
{
    if (p->cur < 0) {                  // music before any V: goes to an unnamed voice
        voice_init(p, &p->v[0]);
        p->v[0].staff = p->default_bass ? STAFF_BASS : STAFF_TREBLE;
        p->nv = 1;
        p->cur = 0;
    }
    return &p->v[p->cur];
}

static void voice_switch(abc_t *p, const char *id, size_t n, int clef)
{
    if (n >= sizeof(p->v[0].id)) n = sizeof(p->v[0].id) - 1;
    for (int k = 0; k < p->nv; k++) {
        voice_t *v = &p->v[k];
        if (v->named && strlen(v->id) == n && memcmp(v->id, id, n) == 0) {
            if (clef != CLEF_NONE) v->staff = clef == CLEF_BASS ? STAFF_BASS : STAFF_TREBLE;
            p->cur = k;
            return;
        }
    }
    int k;
    voice_t *v0 = &p->v[0];
    if (p->nv == 1 && !v0->named && v0->n_notes == 0 && v0->n_marks == 0 && v0->cursor == 0) {
        k = 0;                         // an empty unnamed voice becomes the first one
    } else {
        if (p->nv >= MAX_VOICES) {
            fail(p, SONG_ERR_UNSUPPORTED, "too many voices");
            return;
        }
        k = p->nv++;
        voice_init(p, &p->v[k]);
    }
    voice_t *v = &p->v[k];
    memcpy(v->id, id, n);
    v->id[n] = '\0';
    v->named = true;
    // Without a clef: first voice right hand, second left hand
    if (clef != CLEF_NONE) v->staff = clef == CLEF_BASS ? STAFF_BASS : STAFF_TREBLE;
    else v->staff = k == 1 ? STAFF_BASS : STAFF_TREBLE;
    p->cur = k;
}

static void apply_key(abc_t *p, size_t a, size_t b)
{
    key_info_t k = parse_key(p->s, a, b);
    // The song's key signature: from the first K: that names a key ("K:clef=bass"
    // alone doesn't)
    if (!p->have_k && k.tonic) {
        p->have_k = true;
        p->song->key_fifths = (int8_t)(k.tonic ? k.fifths : 0);
        p->song->key_minor = k.tonic && k.minor;
    }
    if (k.tonic) {
        p->key_fifths = k.fifths;
        p->key_exp = k.exp;
        memcpy(p->key_mods, k.mods, sizeof(p->key_mods));
    }
    // A header K:, or a K: line in the body before any voice is chosen, is the key of
    // every voice; after a V: (or inline [K:...]) it is that voice's own key
    if (!p->in_body || (!p->field_inline && p->cur < 0 && k.tonic)) {
        for (int i = 0; i < p->nv; i++) {
            if (k.tonic) key_set(k.fifths, k.exp, k.mods, p->v[i].key_acc);
        }
    }
    if (!p->in_body) {
        if (k.clef != CLEF_NONE) {
            if (p->nv > 0) p->v[p->nv - 1].staff = k.clef == CLEF_BASS ? STAFF_BASS : STAFF_TREBLE;
            else p->default_bass = k.clef == CLEF_BASS;
        }
    } else if (p->cur >= 0) {
        voice_t *v = &p->v[p->cur];
        if (k.tonic) key_set(k.fifths, k.exp, k.mods, v->key_acc);
        if (k.clef != CLEF_NONE) v->staff = k.clef == CLEF_BASS ? STAFF_BASS : STAFF_TREBLE;
    } else if (k.clef != CLEF_NONE) {
        p->default_bass = k.clef == CLEF_BASS;
    }
}

// Header and inline fields; [a, b) is the value after "X:"
static void field(abc_t *p, char f, size_t a, size_t b)
{
    const char *s = p->s;
    uint32_t n, d, us;
    switch (f) {
    case 'T':
        if (!p->have_title) set_title(p, a, b);
        break;
    case 'M':
        if (parse_meter(s, a, b, &n, &d)) {
            p->m_num = n;
            p->m_den = d;
            if (!p->have_m) {          // the model has one meter: keep the first
                p->have_m = true;
                p->song->ts_num = (uint8_t)n;
                p->song->ts_den = (uint8_t)d;
            }
        }
        break;
    case 'L':
        if (parse_unit(s, a, b, &n, &d)) {
            p->l_num = n;
            p->l_den = d;
            p->have_l = true;
        }
        break;
    case 'Q':
        if (!p->have_q && parse_tempo(s, a, b, &us)) {
            p->have_q = true;
            p->song->tempo_us = us;
        }
        break;
    case 'K':
        apply_key(p, a, b);
        break;
    case 'V': {
        size_t i = a, ta, tb;
        if (next_token(s, &i, b, &ta, &tb)) voice_switch(p, s + ta, tb - ta, scan_clef(s, i, b));
        break;
    }
    default:                           // other fields carry no music
        break;
    }
}

static void begin_body(abc_t *p)
{
    p->in_body = true;
    if (!p->have_l) {                  // ABC 2.1: 1/16 when the meter is below 0.75
        bool small = p->m_num * 4 < p->m_den * 3;
        p->l_num = 1;
        p->l_den = small ? 16 : 8;
    }
    if (p->nv > 0) p->cur = 0;
}

// ---------------------------------------------------------------- music

static uint32_t tuplet_default_q(const abc_t *p, uint32_t n)
{
    switch (n) {
    case 2: return 3;
    case 3: return 2;
    case 4: return 3;
    case 6: return 2;
    case 8: return 3;
    }
    bool compound = p->m_num > 3 && p->m_num % 3 == 0;
    return compound ? 3 : 2;
}

// Length in ticks of num/den units, times chord multiplier cn/cd and the voice's
// tuplet and broken-rhythm factors
static bool group_ticks(abc_t *p, const voice_t *v, uint32_t num, uint32_t den,
                        uint32_t cn, uint32_t cd, uint32_t *out)
{
    if (num > NUM_CAP || cn > NUM_CAP) return fail(p, SONG_ERR_UNSUPPORTED, "note length too long");
    frac_t f = {(uint64_t)WHOLE * p->l_num, p->l_den};
    bool ok = fmul(&f, num, den) && fmul(&f, cn, cd) && fmul(&f, v->brk_num, v->brk_den);
    if (ok && v->tup_left) ok = fmul(&f, v->tup_q, v->tup_p);
    if (!ok || f.n / f.d > MAX_DUR) return fail(p, SONG_ERR_UNSUPPORTED, "note length too long");
    *out = (uint32_t)(f.n / f.d);
    return true;
}

static bool advance(abc_t *p, voice_t *v, uint64_t dur)
{
    if (v->cursor + dur > MAX_TICKS) return fail(p, SONG_ERR_TOO_BIG, "song too long");
    v->cursor += (uint32_t)dur;
    return true;
}

static void group_begin(voice_t *v)
{
    memcpy(v->cand, v->ties, v->n_ties * sizeof(v->ties[0]));
    v->n_cand = v->n_ties;
    v->n_ties = 0;
    v->n_grp = 0;
    v->last_valid = false;
}

static bool group_end(abc_t *p, voice_t *v, uint32_t dur)
{
    v->last_valid = true;
    v->last_dur = dur;
    v->n_cand = 0;                     // ties not continued by this group are dropped
    if (v->tup_left) v->tup_left--;
    v->brk_num = v->brk_den = 1;
    return advance(p, v, dur);
}

static uint8_t resolve_pitch(voice_t *v, const note_tok_t *t)
{
    int slot = clampi(t->base, 0, 127);
    int acc;
    if (t->acc != SONG_ACC_NONE) {
        acc = t->acc;
        v->bar_acc[slot] = t->acc;
    } else if (v->bar_acc[slot] != ACC_UNSET) {
        acc = v->bar_acc[slot];
    } else {
        acc = v->key_acc[t->letter];
    }
    return (uint8_t)clampi(t->base + acc, 0, 127);
}

// Adds a note at the group start (the voice cursor), or extends a tied one.
// Returns the raw note index, UINT32_MAX for a zero-length note or on error.
static uint32_t group_add(abc_t *p, voice_t *v, const note_tok_t *t, uint32_t ticks)
{
    if (ticks == 0) return UINT32_MAX;
    // The accidental as it reads: written on this note, or carried from earlier in the
    // bar (so the note is spelled like the written one: Bb, Bb - not Bb, A#)
    int slot = clampi(t->base, 0, 127);
    int8_t written = t->acc != SONG_ACC_NONE ? t->acc
                   : v->bar_acc[slot] != ACC_UNSET ? (int8_t)v->bar_acc[slot] : SONG_ACC_NONE;
    // The staff spells unmarked notes from the song's key signature. Where this voice's
    // key says otherwise (key modifiers like "K:Dm ^c", "exp", a later key change), the
    // note carries that accidental, so C# in D minor reads C#, not Db
    if (written == SONG_ACC_NONE) {
        int8_t sig[7];
        key_accidentals(p->song->key_fifths, sig);
        if (v->key_acc[t->letter] != sig[t->letter]) written = v->key_acc[t->letter];
    }
    uint8_t pitch = resolve_pitch(v, t);
    uint32_t idx = UINT32_MAX;
    for (uint32_t k = 0; k < v->n_cand; k++) {
        raw_note_t *r = &v->notes[v->cand[k]];
        // A tie carries an accidental across the bar line, so compare base pitches too
        if (r->pitch == pitch || (t->acc == SONG_ACC_NONE && r->base == t->base)) {
            uint32_t end = v->cursor + ticks;
            if (end > r->start) r->dur = end - r->start;
            idx = v->cand[k];
            v->cand[k] = v->cand[--v->n_cand];
            break;
        }
    }
    if (idx == UINT32_MAX) {
        if (p->total_notes >= SONG_MAX_NOTES) {
            fail(p, SONG_ERR_TOO_BIG, "too many notes");
            return UINT32_MAX;
        }
        if (!grow((void **)&v->notes, &v->cap_notes, v->n_notes + 1, sizeof(raw_note_t))) {
            fail(p, SONG_ERR_NOMEM, "out of memory");
            return UINT32_MAX;
        }
        idx = v->n_notes++;
        p->total_notes++;
        v->notes[idx] = (raw_note_t){
            .start = v->cursor, .dur = ticks, .base = (int16_t)t->base, .pitch = pitch, .acc = written,
        };
    }
    if (v->n_grp < MAX_CHORD) v->grp[v->n_grp++] = idx;
    return idx;
}

static void read_len(const char *s, size_t *i, size_t e, uint32_t *num, uint32_t *den)
{
    *num = 1;
    *den = 1;
    if (*i < e && is_digit(s[*i])) *num = read_num(s, i, e);
    while (*i < e && s[*i] == '/') {   // "/" halves, "/n" divides
        (*i)++;
        uint32_t d = 2;
        if (*i < e && is_digit(s[*i])) {
            d = read_num(s, i, e);
            if (d == 0) d = 1;
        }
        *den = *den > NUM_CAP / d ? NUM_CAP + 1 : *den * d;
    }
}

// [accidentals] letter [octave marks] [length]; false if no letter follows
static bool note_tok(const char *s, size_t *i, size_t e, note_tok_t *t)
{
    static const uint8_t semis[7] = {0, 2, 4, 5, 7, 9, 11};
    int acc = 0;
    bool has_acc = false;
    while (*i < e && (s[*i] == '^' || s[*i] == '_' || s[*i] == '=')) {
        char c = s[*i];
        if (c == '=') acc = 0;
        else if (c == '^') acc = (has_acc && acc > 0) ? 2 : 1;
        else acc = (has_acc && acc < 0) ? -2 : -1;
        has_acc = true;
        (*i)++;
    }
    if (*i >= e) return false;
    int li = letter_index(s[*i]);
    if (li < 0 || !is_alpha(s[*i])) return false;
    int oct = s[*i] >= 'a' ? 1 : 0;
    (*i)++;
    while (*i < e && (s[*i] == '\'' || s[*i] == ',')) {
        oct = clampi(oct + (s[*i] == '\'' ? 1 : -1), -11, 11);
        (*i)++;
    }
    t->base = 60 + 12 * oct + semis[li];
    t->letter = li;
    t->acc = has_acc ? (int8_t)acc : SONG_ACC_NONE;
    read_len(s, i, e, &t->num, &t->den);
    return true;
}

static size_t note(abc_t *p, size_t i, size_t e)
{
    note_tok_t t;
    if (!note_tok(p->s, &i, e, &t)) return i;
    voice_t *v = voice_cur(p);
    uint32_t ticks;
    group_begin(v);
    if (!group_ticks(p, v, t.num, t.den, 1, 1, &ticks)) return e;
    group_add(p, v, &t, ticks);
    group_end(p, v, ticks);
    return i;
}

static size_t chord(abc_t *p, size_t i, size_t e)
{
    const char *s = p->s;
    note_tok_t nt[MAX_CHORD];
    bool tie[MAX_CHORD];
    uint32_t n = 0;
    while (i < e && s[i] != ']') {
        char c = s[i];
        if (c == '^' || c == '_' || c == '=' || letter_index(c) >= 0) {
            note_tok_t t;
            if (note_tok(s, &i, e, &t) && n < MAX_CHORD) {     // always advances i
                nt[n] = t;
                tie[n++] = false;
            }
        } else if (c == '-') {
            if (n) tie[n - 1] = true;
            i++;
        } else if (c == '"' || c == '!' || c == '+') {
            size_t j = find(s, i + 1, e, c);
            i = j < e ? j + 1 : i + 1;
        } else {
            i++;
        }
    }
    if (i < e) i++;                    // ']'
    uint32_t cn, cd, ticks, first = 0;
    read_len(s, &i, e, &cn, &cd);
    voice_t *v = voice_cur(p);
    group_begin(v);
    for (uint32_t k = 0; k < n; k++) {
        if (!group_ticks(p, v, nt[k].num, nt[k].den, cn, cd, &ticks)) return e;
        if (k == 0) first = ticks;     // the chord lasts as long as its first note
        uint32_t idx = group_add(p, v, &nt[k], ticks);
        if (p->err) return e;
        if (tie[k] && idx != UINT32_MAX && v->n_ties < MAX_CHORD) v->ties[v->n_ties++] = idx;
    }
    group_end(p, v, first);
    return i;
}

static size_t rest(abc_t *p, size_t i, size_t e)
{
    uint32_t num, den, ticks;
    read_len(p->s, &i, e, &num, &den);
    voice_t *v = voice_cur(p);
    group_begin(v);
    if (!group_ticks(p, v, num, den, 1, 1, &ticks)) return e;
    group_end(p, v, ticks);
    return i;
}

static size_t multirest(abc_t *p, size_t i, size_t e)
{
    uint32_t bars = 1;
    if (i < e && is_digit(p->s[i])) bars = read_num(p->s, &i, e);
    voice_t *v = voice_cur(p);
    uint64_t ticks = (uint64_t)bars * (p->m_num * WHOLE / p->m_den);
    group_begin(v);
    if (ticks > MAX_TICKS) {
        fail(p, SONG_ERR_TOO_BIG, "song too long");
        return e;
    }
    group_end(p, v, (uint32_t)ticks);
    return i;
}

static void tie(abc_t *p)
{
    voice_t *v = voice_cur(p);
    if (!v->last_valid) return;
    for (uint32_t k = 0; k < v->n_grp && v->n_ties < MAX_CHORD; k++) v->ties[v->n_ties++] = v->grp[k];
}

// '>' lengthens the previous group and shortens the next one, '<' the opposite
static size_t broken(abc_t *p, size_t i, size_t e)
{
    const char *s = p->s;
    char c = s[i];
    uint32_t k = 0;
    while (i < e && s[i] == c) { k++; i++; }
    if (k > 3) k = 3;
    uint32_t big_n = (2u << k) - 1, big_d = 1u << k, small_n = 1, small_d = 1u << k;
    uint32_t pn = c == '>' ? big_n : small_n, pd = c == '>' ? big_d : small_d;
    voice_t *v = voice_cur(p);
    if (v->last_valid) {
        uint64_t nd = (uint64_t)v->last_dur * pn / pd;
        int64_t delta = (int64_t)nd - (int64_t)v->last_dur;
        if (v->cursor + delta > MAX_TICKS) {
            fail(p, SONG_ERR_TOO_BIG, "song too long");
            return e;
        }
        v->cursor = (uint32_t)(v->cursor + delta);
        for (uint32_t g = 0; g < v->n_grp; g++) {
            raw_note_t *r = &v->notes[v->grp[g]];
            int64_t d = (int64_t)r->dur + delta;
            r->dur = d < 1 ? 1 : (uint32_t)d;
        }
        v->last_valid = false;         // "C> >D" must not stretch C twice
    }
    v->brk_num = c == '>' ? small_n : big_n;
    v->brk_den = c == '>' ? small_d : big_d;
    return i;
}

// "(p:q:r", i at the first digit
static size_t tuplet(abc_t *p, size_t i, size_t e)
{
    const char *s = p->s;
    uint32_t tp = read_num(s, &i, e), tq = 0, tr = 0;
    if (i < e && s[i] == ':') {
        i++;
        if (i < e && is_digit(s[i])) tq = read_num(s, &i, e);
        if (i < e && s[i] == ':') {
            i++;
            if (i < e && is_digit(s[i])) tr = read_num(s, &i, e);
        }
    }
    if (tp < 2 || tp > 64) return i;   // not a playable tuplet: ignore it
    if (tq == 0 || tq > 64) tq = tuplet_default_q(p, tp);
    if (tr == 0) tr = tp;
    if (tr > 64) tr = 64;
    voice_t *v = voice_cur(p);
    v->tup_p = tp;
    v->tup_q = tq;
    v->tup_left = tr;
    return i;
}

static bool mark(abc_t *p, voice_t *v, uint8_t kind, uint16_t mask)
{
    if (p->total_marks >= MAX_MARKERS) return fail(p, SONG_ERR_TOO_BIG, "too many repeats");
    if (!grow((void **)&v->marks, &v->cap_marks, v->n_marks + 1, sizeof(marker_t)))
        return fail(p, SONG_ERR_NOMEM, "out of memory");
    v->marks[v->n_marks++] = (marker_t){.t = v->cursor, .kind = kind, .mask = mask};
    p->total_marks++;
    return true;
}

// Ending numbers "1", "2", "1,3", "1-2"; i at the first digit
static size_t ending(abc_t *p, size_t i, size_t e)
{
    const char *s = p->s;
    uint16_t mask = 0;
    for (;;) {
        uint32_t a = read_num(s, &i, e), b = a;
        if (i + 1 < e && s[i] == '-' && is_digit(s[i + 1])) {
            i++;
            b = read_num(s, &i, e);
        }
        for (uint32_t k = a < 1 ? 1 : a; k <= b && k <= 8; k++) mask |= (uint16_t)(1u << k);
        if (i + 1 < e && s[i] == ',' && is_digit(s[i + 1])) {
            i++;
            continue;
        }
        break;
    }
    mark(p, voice_cur(p), MK_ENDING, mask);
    return i;
}

static size_t bar(abc_t *p, size_t i, size_t e)
{
    const char *s = p->s;
    size_t a = i;
    while (i < e) {
        char c = s[i];
        if (c == '|' || c == ':') i++;
        else if (c == ']' && i > a && s[i - 1] == '|') i++;
        else if (c == '[' && i + 1 < e && s[i + 1] == '|') i++;
        else break;
    }
    bool has_bar = memchr(s + a, '|', i - a) != NULL;
    size_t lead = 0, trail = 0;
    while (a + lead < i && s[a + lead] == ':') lead++;
    while (trail < i - a && s[i - 1 - trail] == ':') trail++;
    if (!has_bar && i - a < 2) return i;   // a lone ':' is not a bar line
    bool rep_end = !has_bar || lead > 0, rep_start = !has_bar || trail > 0;

    voice_t *v = voice_cur(p);
    if (v->overlay_end > v->cursor) v->cursor = v->overlay_end;
    v->overlay_end = 0;
    // The first bar line: if the music before it is shorter than a bar, that was a
    // pickup, and bars count from here
    if (!p->bar_offset_set && v->cursor > 0) {
        p->bar_offset_set = true;
        uint32_t bl = song_ticks_per_bar(p->song);
        if (bl && v->cursor < bl) p->song->bar_offset = v->cursor;
    }
    v->bar_start = v->cursor;
    v->last_valid = false;
    memset(v->bar_acc, ACC_UNSET, sizeof(v->bar_acc));
    if (rep_end && !mark(p, v, MK_END, 0)) return e;
    if (rep_start && !mark(p, v, MK_START, 0)) return e;
    if (i < e && is_digit(s[i])) i = ending(p, i, e);
    return i;
}

// Voice overlay '&': the following notes restart at the beginning of the bar
static void overlay(abc_t *p)
{
    voice_t *v = voice_cur(p);
    if (v->cursor > v->overlay_end) v->overlay_end = v->cursor;
    v->cursor = v->bar_start;
    v->last_valid = false;
    v->n_ties = 0;
}

static void music(abc_t *p, size_t i, size_t e)
{
    const char *s = p->s;
    while (i < e && p->err == SONG_OK) {
        char c = s[i];
        size_t j;
        switch (c) {
        case '"':                      // chord symbol or annotation
            j = find(s, i + 1, e, '"');
            i = j < e ? j + 1 : e;
            break;
        case '!':
        case '+':                      // decoration; an unpaired '!' is an old line break
            j = find(s, i + 1, e, c);
            i = j < e ? j + 1 : i + 1;
            break;
        case '{':                      // grace notes
            j = find(s, i + 1, e, '}');
            i = j < e ? j + 1 : e;
            break;
        case '(':                      // tuplet, otherwise a slur
            if (i + 1 < e && is_digit(s[i + 1])) i = tuplet(p, i + 1, e);
            else i++;
            break;
        case '|':
        case ':':
            i = bar(p, i, e);
            break;
        case '[':
            if (i + 1 < e && is_digit(s[i + 1])) {
                i = ending(p, i + 1, e);
            } else if (i + 1 < e && s[i + 1] == '|') {
                i = bar(p, i, e);
            } else if (i + 2 < e && is_alpha(s[i + 1]) && s[i + 2] == ':') {
                j = find(s, i + 3, e, ']');
                p->field_inline = true;
                field(p, s[i + 1], i + 3, j);
                p->field_inline = false;
                i = j < e ? j + 1 : e;
            } else {
                i = chord(p, i + 1, e);
            }
            break;
        case '-':
            tie(p);
            i++;
            break;
        case '>':
        case '<':
            i = broken(p, i, e);
            break;
        case '&':
            overlay(p);
            i++;
            break;
        case 'z':
        case 'x':
            i = rest(p, i + 1, e);
            break;
        case 'Z':
        case 'X':
            i = multirest(p, i + 1, e);
            break;
        default:
            if (c == '^' || c == '_' || c == '=' || letter_index(c) >= 0) i = note(p, i, e);
            else i++;                  // spaces, decorations like . ~ T, slur ends, etc.
            break;
        }
    }
}

// ---------------------------------------------------------------- lines

static bool is_field_line(const abc_t *p, size_t a, size_t e)
{
    const char *s = p->s;
    if (e - a < 2 || s[a + 1] != ':') return false;
    char c = s[a];
    if (c == '+') return true;         // field continuation
    if (c >= 'A' && c <= 'Z') {
        // "A:|" in the music is a note before a repeat, not the A: field
        if (p->in_body && c <= 'G' && a + 2 < e && (s[a + 2] == '|' || s[a + 2] == ':')) return false;
        return true;
    }
    return c == 'w' || c == 'm' || c == 'r' || c == 's';
}

static void line(abc_t *p, size_t a, size_t e)
{
    e = comment_start(p->s, a, e);     // comments and %% directives
    if (is_field_line(p, a, e)) {
        char f = p->s[a];
        if (f == 'X') {                // only the first tune is read
            if (p->seen_x || p->in_body) p->done = true;
            p->seen_x = true;
            return;
        }
        field(p, f, a + 2, e);
        if (f == 'K' && !p->in_body) begin_body(p);
        return;
    }
    if (p->in_body) music(p, a, e);    // free text in the header is ignored
}

// After blank lines in the body, the tune goes on only if the next line looks like more
// of it (a voice, a body field, a comment or a bar line); prose ends it.
static bool continues_tune(const abc_t *p, size_t a, size_t e)
{
    const char *s = p->s;
    a = skip_space(s, a, e);
    if (a < e && s[a] == '%') return true;
    if (e - a >= 3 && s[a] == '[' && s[a + 1] == 'V' && s[a + 2] == ':') return true;
    if (e - a >= 2 && s[a + 1] == ':' && s[a] != '\0' && strchr("VwWKLMQ", s[a]) != NULL) return true;
    return memchr(s + a, '|', e - a) != NULL;
}

static void run(abc_t *p)
{
    const char *s = p->s;
    size_t i = 0;
    p->line = 1;
    // Start at the first X: line if there is one
    int ln = 1;
    for (size_t k = 0; k < p->len; ln++) {
        if (p->len - k >= 2 && s[k] == 'X' && s[k + 1] == ':') {
            i = k;
            p->line = ln;
            break;
        }
        const char *nl = memchr(s + k, '\n', p->len - k);
        if (nl == NULL) break;
        k = (size_t)(nl - s) + 1;
    }
    while (i < p->len && !p->done && p->err == SONG_OK) {
        const char *nl = memchr(s + i, '\n', p->len - i);
        size_t le = nl ? (size_t)(nl - s) : p->len;
        size_t e = le;
        if (e > i && s[e - 1] == '\r') e--;
        if (p->in_body && skip_space(s, i, e) == e) {
            p->blank = true;
        } else {
            if (p->blank && !continues_tune(p, i, e)) break;
            p->blank = false;
            line(p, i, e);
        }
        if (p->err) break;
        p->line++;
        i = nl ? le + 1 : p->len;
    }
}

// ---------------------------------------------------------------- repeat expansion

static int raw_cmp(const void *a, const void *b)
{
    const raw_note_t *x = a, *y = b;
    if (x->start != y->start) return x->start < y->start ? -1 : 1;
    return (int)x->pitch - (int)y->pitch;
}

// Copies the raw notes starting in [a, b) (or from a on, if `last`) to the song at *off
static bool emit(abc_t *p, const voice_t *v, uint32_t a, uint32_t b, bool last, uint64_t *off)
{
    if (b < a) b = a;
    uint32_t lo = 0, hi = v->n_notes;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        if (v->notes[mid].start < a) lo = mid + 1;
        else hi = mid;
    }
    for (uint32_t k = lo; k < v->n_notes && (last || v->notes[k].start < b); k++) {
        const raw_note_t *r = &v->notes[k];
        uint64_t start = *off + (r->start - a);
        if (start + r->dur > MAX_OUT) return fail(p, SONG_ERR_TOO_BIG, "song too long");
        song_note_t n = {
            .start = (uint32_t)start, .dur = r->dur, .pitch = r->pitch, .vel = 80,
            .staff = v->staff, .accidental = r->acc,
        };
        if (!song_add_note(p->song, &n)) {
            bool full = p->song->n_notes >= SONG_MAX_NOTES;
            return fail(p, full ? SONG_ERR_TOO_BIG : SONG_ERR_NOMEM, full ? "too many notes" : "out of memory");
        }
    }
    *off += b - a;
    if (*off > MAX_OUT) return fail(p, SONG_ERR_TOO_BIG, "song too long");
    return true;
}

static bool ending_follows(const voice_t *v, uint32_t i)
{
    return i + 1 < v->n_marks && v->marks[i + 1].kind == MK_ENDING;
}

// True when an ending of the section starting at marker `sec` plays on pass `pass`
static bool section_has_pass(const voice_t *v, uint32_t sec, uint32_t pass)
{
    for (uint32_t k = sec; k < v->n_marks; k++) {
        const marker_t *m = &v->marks[k];
        if (m->kind == MK_START) break;
        if (m->kind == MK_ENDING && ((m->mask >> pass) & 1)) return true;
        if (m->kind == MK_END && !ending_follows(v, k)) break;     // end of the section
    }
    return false;
}

// Plays the voice's timeline with repeats. A section starts at "|:" (or after a
// finished repeat, or at the start); its ":|" jumps back once, and again for as long
// as some ending of the section is numbered for the next pass. Endings play on the
// passes in their number list.
static bool expand(abc_t *p, voice_t *v, uint64_t *end)
{
    if (v->overlay_end > v->cursor) v->cursor = v->overlay_end;
    if (v->n_notes > 1) qsort(v->notes, v->n_notes, sizeof(raw_note_t), raw_cmp);
    uint64_t off = 0;
    uint32_t from = 0, sec = 0, sec_t = 0, pass = 1;
    bool skip = false;
    uint32_t i = 0;
    while (i < v->n_marks) {
        const marker_t *m = &v->marks[i];
        switch (m->kind) {
        case MK_START:
            if (!skip && !emit(p, v, from, m->t, false, &off)) return false;
            from = sec_t = m->t;
            sec = i + 1;
            skip = false;
            pass = 1;
            break;
        case MK_ENDING: {
            bool play = (m->mask >> pass) & 1;
            if (play && skip) {
                from = m->t;
                skip = false;
            } else if (!play && !skip) {
                if (!emit(p, v, from, m->t, false, &off)) return false;
                skip = true;
            }
            break;
        }
        case MK_END:
            if (skip) {
                // End of an ending that this pass skips: the next ending may be ours
                skip = false;
                from = m->t;
                if (ending_follows(v, i)) break;
            } else {
                if (!emit(p, v, from, m->t, false, &off)) return false;
                if (pass < 8 && (pass == 1 || section_has_pass(v, sec, pass + 1))) {
                    pass++;
                    from = sec_t;
                    i = sec;
                    continue;
                }
            }
            // Section finished: an unmatched ":|" later repeats from here
            sec = i + 1;
            from = sec_t = m->t;
            pass = 1;
            break;
        }
        i++;
    }
    if (!skip && !emit(p, v, from, v->cursor, true, &off)) return false;
    *end = off;
    return true;
}

// ---------------------------------------------------------------- entry point

song_err_t song_parse_abc(const char *text, size_t len, song_t *out, song_status_t *st)
{
    song_init(out);
    out->tempo_us = DEFAULT_TEMPO_US;
    if (st) memset(st, 0, sizeof(*st));
    abc_t *p = music_calloc(1, sizeof(*p));
    if (p == NULL) {
        if (st) {
            st->code = SONG_ERR_NOMEM;
            strcpy(st->msg, "out of memory");
        }
        return SONG_ERR_NOMEM;
    }
    p->s = text;
    p->len = text ? len : 0;
    p->song = out;
    p->cur = -1;
    memset(p->key_mods, ACC_UNSET, sizeof(p->key_mods));   // no explicit key accidentals yet
    p->l_num = 1;
    p->l_den = 8;
    p->m_num = 4;
    p->m_den = 4;

    run(p);
    if (p->err == SONG_OK && !p->in_body) {
        p->line = 0;
        fail(p, SONG_ERR_FORMAT, "no K: line");
    }
    p->line = 0;                       // expansion errors have no source line
    uint64_t length = 0;
    for (int k = 0; k < p->nv && p->err == SONG_OK; k++) {
        uint64_t end = 0;
        if (expand(p, &p->v[k], &end) && end > length) length = end;
    }
    if (p->err == SONG_OK) {
        out->length = (uint32_t)length;
        song_finish(out);
        if (out->n_notes == 0) fail(p, SONG_ERR_EMPTY, "no notes");
    }

    song_err_t err = p->err;
    if (st) {
        st->code = err;
        st->line = err ? p->err_line : 0;
        memcpy(st->msg, p->msg, sizeof(st->msg));
    }
    for (int k = 0; k < p->nv; k++) {
        free(p->v[k].notes);
        free(p->v[k].marks);
    }
    free(p);
    if (err != SONG_OK) song_free(out);
    return err;
}
