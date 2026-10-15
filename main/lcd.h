// Minimal ILI9341 driver: landscape 320x240, filled rectangles and scaled 5x7 text.
#pragma once

#include <stdint.h>
#include "esp_err.h"

#define LCD_W 320
#define LCD_H 240

// RGB565
#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

esp_err_t lcd_init(void);
void lcd_fill_rect(int x, int y, int w, int h, uint16_t color);
// Draws text with a solid background; returns the width drawn in pixels
int lcd_text(int x, int y, const char *s, uint16_t fg, uint16_t bg, int scale);
int lcd_text_width(const char *s, int scale);
