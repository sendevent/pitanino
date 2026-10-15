// UI languages: English, Russian, Montenegrin (Latin script). Texts live in
// i18n_strings.h. Pure C (host-tested); not thread-safe: the GUI task only.
#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { LANG_EN = 0, LANG_RU, LANG_ME, LANG_COUNT } i18n_lang_t;

typedef enum {
#define X(id, en, ru, me) id,
#include "i18n_strings.h"
#undef X
    S_COUNT
} i18n_str_t;

void i18n_set_lang(i18n_lang_t lang);
i18n_lang_t i18n_lang(void);
// The language's own name ("English", "Русский", "Crnogorski") and a short tag
const char *i18n_lang_name(i18n_lang_t lang);
const char *i18n_lang_tag(i18n_lang_t lang);

// The text in the current language. For texts with '|' parts (plurals, lists)
// use trn / tr_part. The pointer stays valid (static table).
const char *tr(i18n_str_t id);
// The plural form for n, e.g. trn(S_N_SONGS, 5) = "%ld песен"; or part i of a list
// (S_WEEKDAYS). Copied into a small ring of buffers: valid for the next 7 calls.
const char *trn(i18n_str_t id, long n);
const char *tr_part(i18n_str_t id, int i);
// Index of the plural form: English 0 one / 1 other; Russian and Montenegrin
// 0 one / 1 few / 2 many
int i18n_plural(i18n_lang_t lang, long n);

// The same text in a given language (tests, the web page)
const char *tr_lang(i18n_lang_t lang, i18n_str_t id);

// Note names. Letters: C D E F G A B. Solfège: Do Re Mi Fa Sol La Si, in Cyrillic
// for Russian. pc = pitch class 0..11 (sharps), short_form: two letters at most
// for the solfège names (So instead of Sol, for the key strip).
const char *i18n_pc_name(int pc, bool solfege, bool short_form);
// Turns a spelled name from notation_name ("F#4", "Bb3", "C5") into the solfège
// one ("Fa#4", "Sib3") when solfege is set; with_octave false drops the number,
// short_form uses the two-letter solfège names (narrow places)
void i18n_note_name(const char *spelled, bool solfege, bool with_octave, bool short_form, char *out, size_t len);

#ifdef __cplusplus
}
#endif
