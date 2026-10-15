// The three play views: score (Follow), roll (Train) and game. Each is a plain LVGL
// object drawn by hand from the song and the practice engine's state; call
// view_update every frame (it only invalidates).
#pragma once

#include <stddef.h>
#include "lvgl.h"
#include "song.h"
#include "practice.h"

// First member of every view's context
typedef struct {
    const song_t *song;
    const practice_t *run;
    const char *legend;          // e.g. "left hand: auto" (static string), NULL none
    bool no_hints;               // key hints off: the next notes are not singled out
    int px_per_beat;             // scroll speed; 0 = redraw every frame (animated view)
    bool held_varies;            // a held note's look changes with time (redraw while held)
    uint32_t sig[8];             // what was drawn last (view_update skips unchanged frames)
} view_common_t;

lv_obj_t *staff_view_create(lv_obj_t *parent, int x, int y, int w, int h, const song_t *song, const practice_t *run);
lv_obj_t *roll_view_create(lv_obj_t *parent, int x, int y, int w, int h, const song_t *song, const practice_t *run);
lv_obj_t *game_view_create(lv_obj_t *parent, int x, int y, int w, int h, const song_t *song, const practice_t *run);

// view may be NULL (out of memory): then nothing is drawn. Redraws only when the
// picture would change: a pixel of scrolling, a note played or released, the hints
void view_update(lv_obj_t *view);
void view_set_legend(lv_obj_t *view, const char *legend);
void view_set_hints(lv_obj_t *view, bool on);

// Game feedback: called by the play screen when a key matched (pitch = the note
// caught) or a note was missed (pitch -1)
void game_view_feedback(lv_obj_t *view, bool hit, int timing_ms, int pitch);

// Whole pixels of a tick at px_per_beat (floor, also for negative ticks; integer: this
// chip has no double-precision FPU). Views place notes and their redraw check with it.
int64_t view_px(int64_t tick, int px_per_beat);
// Index of the first note starting at or after tick (binary search: notes are sorted)
uint32_t view_first_note(const song_t *s, int64_t tick);
// The longest note of a song (how far a note reaches right of its start)
uint32_t view_longest_note(const song_t *s);

// Indices of the notes the player should press next (for hints); returns count
int view_next_notes(const practice_t *run, uint32_t *idx, int max);
// The notes after those (the next start after theirs), for a "then" preview
int view_after_notes(const practice_t *run, uint32_t *idx, int max);
// "play E" / "play C E G" for the next notes; "" when none
void view_next_names(const practice_t *run, char *out, size_t len);

// Drawing helpers shared by the views (screen coordinates, inclusive corners)
void view_fill(lv_layer_t *layer, int x1, int y1, int x2, int y2, lv_color_t c, int radius);
void view_frame(lv_layer_t *layer, int x1, int y1, int x2, int y2, lv_color_t c, int width, int radius);
void view_text(lv_layer_t *layer, const char *t, int x, int y, int w, const lv_font_t *font, lv_color_t c,
               lv_text_align_t align);
int view_text_width(const char *t, const lv_font_t *font);
void view_chip(lv_layer_t *layer, const char *t, int cx, int y, int h, const lv_font_t *font, lv_color_t bg,
               lv_color_t fg);
void view_legend(lv_layer_t *layer, const char *t, int right, int y, lv_color_t text_color);
