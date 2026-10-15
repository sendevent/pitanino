// XPT2046 touch controller (shares SPI2 with the display; call lcd_init first).
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#define TOUCH_W 320
#define TOUCH_H 240

typedef struct {
    uint16_t x_min, x_max, y_min, y_max;   // raw readings at the screen edges (after swap)
    bool swap_xy, invert_x, invert_y;
} touch_cal_t;

esp_err_t touch_init(void);
void touch_set_calibration(const touch_cal_t *cal);
// Screen coordinates of the current touch; false when not touched or reading is bad
bool touch_read(int *x, int *y);
// Raw 12-bit readings, for calibration
bool touch_read_raw(uint16_t *x, uint16_t *y);
