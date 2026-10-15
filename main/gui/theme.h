// Colours, fonts and shared styles (from the design canvas "Pytanyano screens").
#pragma once

#include "lvgl.h"

#define COL_BG        lv_color_hex(0x10142B)   // screen ground
#define COL_BAR       lv_color_hex(0x0B0E20)   // status bars
#define COL_CARD      lv_color_hex(0x1B2145)   // tiles, list rows
#define COL_CARD_HI   lv_color_hex(0x26306A)   // focused row
#define COL_TRACK     lv_color_hex(0x262C55)   // empty bar / ring track
#define COL_LINE      lv_color_hex(0x1F2550)
#define COL_TEXT      lv_color_hex(0xECEEF8)
#define COL_DIM       lv_color_hex(0x9AA0C3)
#define COL_FAINT     lv_color_hex(0x6B729A)
#define COL_PAPER     lv_color_hex(0xF6F3EA)   // score background
#define COL_INK       lv_color_hex(0x1A1C2B)
#define COL_TEAL      lv_color_hex(0x2EC4B6)   // good / free play
#define COL_BLUE      lv_color_hex(0x7FA7FF)   // follow / hints
#define COL_BLUE_INK  lv_color_hex(0x3D6BFF)   // playhead on paper
#define COL_AMBER     lv_color_hex(0xFFB547)   // pressed keys / train
#define COL_PINK      lv_color_hex(0xFF7AA8)   // game
#define COL_ORANGE    lv_color_hex(0xFF8A4C)   // too long
#define COL_RED       lv_color_hex(0xE5484D)   // missed
#define COL_DONE_INK  lv_color_hex(0x1F9E8F)   // played notes on paper
#define COL_KEY_WHITE lv_color_hex(0xE8EAF4)
#define COL_KEY_BLACK lv_color_hex(0x23263A)

#define FONT_S   (&lv_font_montserrat_10)
#define FONT_M   (&lv_font_montserrat_12)
#define FONT_L   (&lv_font_montserrat_14)
#define FONT_XL  (&lv_font_montserrat_16)
#define FONT_H2  (&lv_font_montserrat_20)
#define FONT_H1  (&lv_font_montserrat_24)
#define FONT_BIG (&lv_font_montserrat_28)

// Accent colour of each practice mode (free, follow, train, game)
lv_color_t theme_mode_color(int mode);

// A plain container: no padding, border, scrolling or background
lv_obj_t *theme_box(lv_obj_t *parent);
// Text label with font and colour
lv_obj_t *theme_label(lv_obj_t *parent, const lv_font_t *font, lv_color_t color, const char *text);
// Card-style button that takes keypad focus (adds a ring when focused)
lv_obj_t *theme_button(lv_obj_t *parent, lv_color_t bg);
