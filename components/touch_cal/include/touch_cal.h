// Touch calibration math (pure C, host-tested): maps raw XPT2046 readings to screen
// pixels, and works the mapping out from taps on known screen points.
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    int16_t x_min, x_max, y_min, y_max;    // raw readings at the screen edges (after swap); may lie
                                           // outside 0..4095 when the panel's active area is smaller
    bool swap_xy, invert_x, invert_y;
} touch_cal_t;

// Screen position (clamped to w x h) of a raw reading
void touch_cal_map(const touch_cal_t *cal, uint16_t rx, uint16_t ry, int w, int h, int *x, int *y);

// From four taps: screen points sx/sy in the order top-left, top-right,
// bottom-right, bottom-left, and the raw readings rx/ry there. False when the
// readings don't make a plausible rectangle (a tap missed, a wire is loose).
bool touch_cal_compute(const int sx[4], const int sy[4], const uint16_t rx[4], const uint16_t ry[4], int w, int h,
                       touch_cal_t *out);
