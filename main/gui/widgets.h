// Widgets shared by several screens: top status bar, key strip, stat tiles.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "lvgl.h"

// ---- top status bar: mode/title on the left, live indicators on the right
typedef struct {
    lv_obj_t *bar;
    lv_obj_t *left;           // mode name (accent colour)
    lv_obj_t *title;          // song title / screen name
    lv_obj_t *info;           // right side: bar x/y, tempo, ...
    lv_obj_t *wifi;           // Wi-Fi indicator (tap: settings)
    lv_obj_t *vol;            // volume knob %
} status_bar_t;

void status_bar_create(status_bar_t *sb, lv_obj_t *parent, const char *left, lv_color_t left_color, const char *title);
void status_bar_set_info(status_bar_t *sb, const char *text);
// Refresh the live parts (volume, Wi-Fi, keyboard). Cheap; call every frame.
void status_bar_update(status_bar_t *sb);

// ---- key strip: a row of piano keys showing pressed keys and hints
#define KEYSTRIP_MAX_WHITE 36

typedef struct {
    lv_obj_t *box;
    lv_obj_t *white[KEYSTRIP_MAX_WHITE];
    lv_obj_t *black[KEYSTRIP_MAX_WHITE];
    uint8_t white_note[KEYSTRIP_MAX_WHITE];
    uint8_t black_note[KEYSTRIP_MAX_WHITE];
    int n_white;
    uint8_t low_note;          // first white key (a C)
    uint32_t shown_state[8];   // last drawn state per note: bit pairs, avoids restyling every frame
} keystrip_t;

// Keys from `low_note` (rounded down to a C) for `n_white` white keys
void keystrip_create(keystrip_t *ks, lv_obj_t *parent, int x, int y, int w, int h, uint8_t low_note, int n_white);
// pressed: bitmap of sounding keys (g_state.notes_down); hints: bitmap of expected keys
void keystrip_update(keystrip_t *ks, const uint32_t pressed[4], const uint32_t hints[4]);

// ---- stat tile: big value + small caption
lv_obj_t *stat_tile(lv_obj_t *parent, const char *value, const char *caption, lv_obj_t **value_label);
