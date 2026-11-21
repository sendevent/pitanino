// Controls shared by the screens that play: a song (scr_play), a Beetles round
// (scr_beetles) and a course lesson (scr_course). One place for how they start, restart,
// change the sound, react to the keyboard going away and pause.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"
#include "i18n.h"
#include "widgets.h"

// --- The start gate: held until the keyboard's leftmost white key, which tells its
// OCTAVE shift (g_state.key_offset)
typedef struct {
    bool waiting;
    lv_obj_t *chip;                     // "press the leftmost key" above the key strip, or NULL
} run_gate_t;

typedef enum {
    RUN_GATE_NOT_WAITING,               // the gate is open: the note is the screen's
    RUN_GATE_OPENED,                    // that was the key: the shift is set, the gate open
    RUN_GATE_WRONG,                     // another key (the chip turns coral)
} run_gate_note_t;

// Waiting; with parent, its chip there (the course says it in its own text instead)
void run_gate_begin(run_gate_t *g, lv_obj_t *parent);
// A note-on (as received, the current shift undone)
run_gate_note_t run_gate_note(run_gate_t *g, uint8_t note);
// Open without a key (Enter / Play: the shift stays as it was)
void run_gate_open(run_gate_t *g);
// The screen's objects are gone (its leave()): nothing to hide any more
void run_gate_forget(run_gate_t *g);
// While waiting: the key strip shows only the key that starts it (true: st is set)
bool run_gate_keys(const run_gate_t *g, uint8_t st[128]);

// --- Play pressed twice quickly: restart. last_ms is the screen's own memory of the
// last press (0: none)
#define RUN_DOUBLE_PLAY_MS 400
bool run_play_twice(uint32_t *last_ms);

// The on-screen restart: a ↻ chip at the bottom bar's right end (the same place on every
// screen that plays, in the focus order); the bar's right text moves left of it
lv_obj_t *run_restart_chip(bottom_bar_t *bb, lv_event_cb_t cb, void *arg);

// --- The sound: the next (d = 1) or previous (-1) one; returns its index
int run_sound_step(int d);

// --- The keyboard taken away or plugged in again since the last call (was_on: the
// screen's memory, set from g_state at its start). Only the change counts: playing
// without a keyboard (the web page's test keys) must still work.
typedef enum { RUN_KBD_SAME, RUN_KBD_TAKEN, RUN_KBD_BACK } run_kbd_t;
run_kbd_t run_kbd_change(bool *was_on);

// --- The pause panel over the play area: "Paused", a line under it (why it paused, in
// coral; or a hint, dim), the main button (wide, focused, in the accent colour), then the
// others two by two (an odd last one wide). It takes the keys (gui_modal_begin); the
// caller deletes it and calls gui_modal_end.
typedef struct {
    const char *icon;                   // LV_SYMBOL_..., or ""
    i18n_str_t text;
    lv_event_cb_t cb;
    void *arg;                          // the callback's user data
} run_button_t;

lv_obj_t *run_pause_panel(lv_obj_t *parent, lv_color_t accent, const char *why, const char *hint,
                          const run_button_t *main_button, const run_button_t *more, int n_more,
                          lv_obj_t **line_out);
