// The three play views: score (Follow), roll (Train) and game. Each is a plain LVGL
// object drawn by hand from the song and the practice engine's state; call the
// update function every frame (it only invalidates).
#pragma once

#include "lvgl.h"
#include "song.h"
#include "practice.h"

lv_obj_t *staff_view_create(lv_obj_t *parent, int x, int y, int w, int h, const song_t *song, const practice_t *run);
lv_obj_t *roll_view_create(lv_obj_t *parent, int x, int y, int w, int h, const song_t *song, const practice_t *run);
lv_obj_t *game_view_create(lv_obj_t *parent, int x, int y, int w, int h, const song_t *song, const practice_t *run);

// view may be NULL (out of memory): then nothing is drawn
void view_update(lv_obj_t *view);

// Game feedback: called by the play screen when a key matched or missed
void game_view_feedback(lv_obj_t *view, bool hit, int timing_ms);

// Indices of the notes the player should press next (for hints); returns count
int view_next_notes(const practice_t *run, uint32_t *idx, int max);
