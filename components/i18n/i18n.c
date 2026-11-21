// See i18n.h.

#include <stdio.h>
#include <string.h>

#include "i18n.h"
#ifdef ESP_PLATFORM
#include "esp_attr.h"                 // EXT_RAM_BSS_ATTR: in PSRAM on the board
#else
#define EXT_RAM_BSS_ATTR              // (the host tests)
#endif

static const char *const s_text[S_COUNT][LANG_COUNT] = {
#define X(id, en, ru, me) [id] = {en, ru, me},
#include "i18n_strings.h"
#undef X
};

static i18n_lang_t s_lang = LANG_EN;

void i18n_set_lang(i18n_lang_t lang)
{
    s_lang = (unsigned)lang < LANG_COUNT ? lang : LANG_EN;
}

i18n_lang_t i18n_lang(void)
{
    return s_lang;
}

const char *i18n_lang_name(i18n_lang_t lang)
{
    static const char *const names[LANG_COUNT] = {"English", "Русский", "Crnogorski"};
    return (unsigned)lang < LANG_COUNT ? names[lang] : names[0];
}

const char *i18n_lang_tag(i18n_lang_t lang)
{
    static const char *const tags[LANG_COUNT] = {"EN", "RU", "ME"};
    return (unsigned)lang < LANG_COUNT ? tags[lang] : tags[0];
}

const char *tr_lang(i18n_lang_t lang, i18n_str_t id)
{
    if ((unsigned)id >= S_COUNT) return "";
    if ((unsigned)lang >= LANG_COUNT) lang = LANG_EN;
    return s_text[id][lang];
}

const char *tr(i18n_str_t id)
{
    return tr_lang(s_lang, id);
}

int i18n_plural(i18n_lang_t lang, long n)
{
    if (n < 0) n = -n;
    if (lang == LANG_RU || lang == LANG_ME) {
        long d = n % 10, h = n % 100;
        if (d == 1 && h != 11) return 0;
        if (d >= 2 && d <= 4 && (h < 12 || h > 14)) return 1;
        return 2;
    }
    return n == 1 ? 0 : 1;
}

// Part i of a '|'-separated text (the last part if there are fewer), copied
#define RING 8
#define PART_MAX 160

static const char *part(const char *t, int i)
{
    static EXT_RAM_BSS_ATTR char ring[RING][PART_MAX];
    static int next;
    const char *a = t;
    for (int k = 0; k < i; k++) {
        const char *bar = strchr(a, '|');
        if (!bar) break;
        a = bar + 1;
    }
    const char *e = strchr(a, '|');
    size_t n = e ? (size_t)(e - a) : strlen(a);
    if (n >= PART_MAX) n = PART_MAX - 1;
    char *out = ring[next];
    next = (next + 1) % RING;
    memcpy(out, a, n);
    out[n] = '\0';
    return out;
}

const char *trn(i18n_str_t id, long n)
{
    return part(tr(id), i18n_plural(s_lang, n));
}

const char *tr_part(i18n_str_t id, int i)
{
    return part(tr(id), i);
}

// ---------------------------------------------------------------- note names

// Shown with the real signs (the UI fonts have them); ABC, file names and logs keep # and b
#define SHARP "\xE2\x99\xAF"     // U+266F
#define FLAT  "\xE2\x99\xAD"     // U+266D

static const char *const s_solfege[2][7] = {
    {"Do", "Re", "Mi", "Fa", "Sol", "La", "Si"},
    {"До", "Ре", "Ми", "Фа", "Соль", "Ля", "Си"},
};
static const char *const s_solfege_short[2][7] = {
    {"Do", "Re", "Mi", "Fa", "So", "La", "Si"},
    {"До", "Ре", "Ми", "Фа", "Со", "Ля", "Си"},
};

static int letter_index(char c)
{
    static const char order[] = "CDEFGAB";
    const char *p = strchr(order, c);
    return c && p ? (int)(p - order) : -1;
}

const char *i18n_pc_name(int pc, bool solfege, bool short_form)
{
    static const char *const letters[12] = {"C", "C" SHARP, "D", "D" SHARP, "E", "F", "F" SHARP, "G", "G" SHARP,
                                            "A", "A" SHARP, "B"};
    // Natural of each pitch class (sharps) and whether it is raised
    static const int nat[12] = {0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6};
    static char names[2][2][12][16];
    static bool built;
    pc = ((pc % 12) + 12) % 12;
    if (!solfege) return letters[pc];
    if (!built) {
        for (int script = 0; script < 2; script++) {
            for (int sf = 0; sf < 2; sf++) {
                for (int p = 0; p < 12; p++) {
                    const char *base = (sf ? s_solfege_short : s_solfege)[script][nat[p]];
                    snprintf(names[script][sf][p], sizeof(names[0][0][0]), "%s%s", base, letters[p][1] ? SHARP : "");
                }
            }
        }
        built = true;
    }
    return names[s_lang == LANG_RU][short_form][pc];
}

void i18n_note_name(const char *spelled, bool solfege, bool with_octave, bool short_form, char *out, size_t len)
{
    if (!out || len == 0) return;
    out[0] = '\0';
    if (!spelled || !spelled[0]) return;
    // Letter, then accidental characters (#, x, b), then the octave (may be negative)
    const char *p = spelled + 1;
    while (*p == '#' || *p == 'x' || *p == 'b') p++;
    int acc_len = (int)(p - spelled - 1);
    const char *octave = with_octave ? p : "";
    // The signs as printed: sharp, flat ("x", the double sharp, looks like one)
    char acc[16] = "";
    for (int i = 0; i < acc_len && i < 4; i++) {
        char c = spelled[1 + i];
        strlcat(acc, c == '#' ? SHARP : c == 'b' ? FLAT : "x", sizeof(acc));
    }
    int li = letter_index(spelled[0]);
    if (!solfege || li < 0) {
        snprintf(out, len, "%c%s%s", spelled[0], acc, octave);
        return;
    }
    const char *base = (short_form ? s_solfege_short : s_solfege)[s_lang == LANG_RU][li];
    snprintf(out, len, "%s%s%s", base, acc, octave);
}
