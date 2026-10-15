// See touch_cal.h.

#include <math.h>

#include "touch_cal.h"

#define EDGE_LIMIT  12000   // extrapolated edges beyond this mean nonsense taps
#define MIN_SPAN    400     // raw counts between the taps along one axis (about 3000 expected)

static int scale(int v, int lo, int hi, int size, bool invert)
{
    if (hi <= lo) return 0;
    int p = (v - lo) * (size - 1) / (hi - lo);
    if (p < 0) p = 0;
    if (p > size - 1) p = size - 1;
    return invert ? size - 1 - p : p;
}

void touch_cal_map(const touch_cal_t *cal, uint16_t rx, uint16_t ry, int w, int h, int *x, int *y)
{
    uint16_t a = cal->swap_xy ? ry : rx;
    uint16_t b = cal->swap_xy ? rx : ry;
    *x = scale(a, cal->x_min, cal->x_max, w, cal->invert_x);
    *y = scale(b, cal->y_min, cal->y_max, h, cal->invert_y);
}

// One axis: raw values at a low and a high screen coordinate (each the mean of two
// taps), extended linearly to the screen edges 0 and size - 1
static bool axis(double raw_lo, double raw_hi, double px_lo, double px_hi, int size, int16_t *min, int16_t *max,
                 bool *invert)
{
    if (px_hi - px_lo < 20 || fabs(raw_hi - raw_lo) < MIN_SPAN) return false;
    double k = (raw_hi - raw_lo) / (px_hi - px_lo);
    double at0 = raw_lo - k * px_lo, at_end = raw_lo + k * (size - 1 - px_lo);
    double lo = k < 0 ? at_end : at0, hi = k < 0 ? at0 : at_end;
    if (lo < -EDGE_LIMIT || hi > EDGE_LIMIT) return false;
    // Not clamped to 0..4095: that would change the slope and move every point
    *invert = k < 0;
    *min = (int16_t)lround(lo);
    *max = (int16_t)lround(hi);
    return *max > *min;
}

bool touch_cal_compute(const int sx[4], const int sy[4], const uint16_t rx[4], const uint16_t ry[4], int w, int h,
                       touch_cal_t *out)
{
    // Which raw axis follows the screen's x: the one that changes from left to right
    double rx_along_x = fabs((double)(rx[1] + rx[2]) - (rx[0] + rx[3])) / 2;
    double ry_along_x = fabs((double)(ry[1] + ry[2]) - (ry[0] + ry[3])) / 2;
    touch_cal_t c = {.swap_xy = ry_along_x > rx_along_x};
    double a[4], b[4];
    for (int i = 0; i < 4; i++) {
        a[i] = c.swap_xy ? ry[i] : rx[i];
        b[i] = c.swap_xy ? rx[i] : ry[i];
    }
    // The other raw axis must hardly move along x, and the first along y: otherwise
    // the taps were not on the targets
    double a_along_x = fabs((a[1] + a[2]) - (a[0] + a[3])) / 2, b_along_x = fabs((b[1] + b[2]) - (b[0] + b[3])) / 2;
    double b_along_y = fabs((b[2] + b[3]) - (b[0] + b[1])) / 2, a_along_y = fabs((a[2] + a[3]) - (a[0] + a[1])) / 2;
    if (b_along_x > 0.25 * a_along_x || a_along_y > 0.25 * b_along_y) return false;

    if (!axis((a[0] + a[3]) / 2, (a[1] + a[2]) / 2, (sx[0] + sx[3]) / 2.0, (sx[1] + sx[2]) / 2.0, w, &c.x_min,
              &c.x_max, &c.invert_x))
        return false;
    if (!axis((b[0] + b[1]) / 2, (b[2] + b[3]) / 2, (sy[0] + sy[1]) / 2.0, (sy[2] + sy[3]) / 2.0, h, &c.y_min,
              &c.y_max, &c.invert_y))
        return false;
    *out = c;
    return true;
}
