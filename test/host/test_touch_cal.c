// Touch calibration: mapping, and working the mapping out from four taps
#include <stdlib.h>
#include "unity.h"
#include "touch_cal.h"
#include "tests.h"

#define W 320
#define H 240

static const int SX[4] = {20, 300, 300, 20}, SY[4] = {20, 20, 220, 220};

// A panel: the raw reading it gives at a screen point (the inverse of the mapping)
static void panel(const touch_cal_t *p, int x, int y, uint16_t *rx, uint16_t *ry)
{
    int fx = p->invert_x ? W - 1 - x : x, fy = p->invert_y ? H - 1 - y : y;
    int a = p->x_min + (p->x_max - p->x_min) * fx / (W - 1);
    int b = p->y_min + (p->y_max - p->y_min) * fy / (H - 1);
    a = a < 0 ? 0 : a > 4095 ? 4095 : a;   // a real controller reads within 0..4095
    b = b < 0 ? 0 : b > 4095 ? 4095 : b;
    *rx = (uint16_t)(p->swap_xy ? b : a);
    *ry = (uint16_t)(p->swap_xy ? a : b);
}

static void taps(const touch_cal_t *p, uint16_t rx[4], uint16_t ry[4], int noise)
{
    for (int i = 0; i < 4; i++) {
        panel(p, SX[i], SY[i], &rx[i], &ry[i]);
        rx[i] = (uint16_t)(rx[i] + (i % 2 ? noise : -noise));
        ry[i] = (uint16_t)(ry[i] + (i / 2 ? -noise : noise));
    }
}

// Every point of a grid maps back to itself within tol pixels
static void assert_round_trip(const touch_cal_t *panel_cal, const touch_cal_t *got, int tol)
{
    for (int y = 0; y < H; y += 17) {
        for (int x = 0; x < W; x += 23) {
            uint16_t rx, ry;
            panel(panel_cal, x, y, &rx, &ry);
            int mx, my;
            touch_cal_map(got, rx, ry, W, H, &mx, &my);
            TEST_ASSERT_INT_WITHIN(tol, x, mx);
            TEST_ASSERT_INT_WITHIN(tol, y, my);
        }
    }
}

static void check_panel(touch_cal_t p, int noise, int tol)
{
    uint16_t rx[4], ry[4];
    taps(&p, rx, ry, noise);
    touch_cal_t got;
    TEST_ASSERT_TRUE(touch_cal_compute(SX, SY, rx, ry, W, H, &got));
    TEST_ASSERT_EQUAL(p.swap_xy, got.swap_xy);
    TEST_ASSERT_EQUAL(p.invert_x, got.invert_x);
    TEST_ASSERT_EQUAL(p.invert_y, got.invert_y);
    assert_round_trip(&p, &got, tol);
}

static void test_swapped_inverted_y(void)
{
    check_panel((touch_cal_t){.x_min = 250, .x_max = 3850, .y_min = 350, .y_max = 3700, .swap_xy = true,
                              .invert_y = true}, 0, 2);
}

static void test_inverted_x_not_swapped(void)
{
    // The case on the main board: taps on the right landed on the left
    check_panel((touch_cal_t){.x_min = 300, .x_max = 3800, .y_min = 300, .y_max = 3800, .swap_xy = true,
                              .invert_x = true, .invert_y = true}, 0, 2);
    check_panel((touch_cal_t){.x_min = 180, .x_max = 3950, .y_min = 220, .y_max = 3900, .invert_x = true}, 0, 2);
}

static void test_noisy_taps(void)
{
    check_panel((touch_cal_t){.x_min = 300, .x_max = 3800, .y_min = 300, .y_max = 3800, .swap_xy = true}, 30, 4);
}

static void test_edges_beyond_raw_range(void)
{
    // A panel whose screen edges extrapolate to below 0 and above 4095: the edges are
    // kept as they are, so the tapped points still map back exactly
    touch_cal_t p = {.x_min = -300, .x_max = 4400, .y_min = -150, .y_max = 4300, .invert_y = true};
    uint16_t rx[4], ry[4];
    taps(&p, rx, ry, 0);
    touch_cal_t got;
    TEST_ASSERT_TRUE(touch_cal_compute(SX, SY, rx, ry, W, H, &got));
    TEST_ASSERT_TRUE(got.x_min < 0 && got.x_max > 4095);
    for (int i = 0; i < 4; i++) {
        int x, y;
        touch_cal_map(&got, rx[i], ry[i], W, H, &x, &y);
        TEST_ASSERT_INT_WITHIN(1, SX[i], x);
        TEST_ASSERT_INT_WITHIN(1, SY[i], y);
    }
    // Readings past the edges still land on the screen
    int x, y;
    touch_cal_map(&got, 0, 4095, W, H, &x, &y);
    TEST_ASSERT_TRUE(x >= 0 && x < W && y >= 0 && y < H);
}

static void test_rejects_bad_taps(void)
{
    touch_cal_t p = {.x_min = 300, .x_max = 3800, .y_min = 300, .y_max = 3800, .swap_xy = true};
    uint16_t rx[4], ry[4];
    touch_cal_t got = {0};
    // All four taps in the same place (a stuck reading)
    for (int i = 0; i < 4; i++) rx[i] = 2000, ry[i] = 2000;
    TEST_ASSERT_FALSE(touch_cal_compute(SX, SY, rx, ry, W, H, &got));
    // One tap far off its target: the axes no longer line up
    taps(&p, rx, ry, 0);
    panel(&p, 160, 120, &rx[1], &ry[1]);
    TEST_ASSERT_FALSE(touch_cal_compute(SX, SY, rx, ry, W, H, &got));
    // The bottom row tapped on the top row: no span along y
    taps(&p, rx, ry, 0);
    rx[2] = rx[1], ry[2] = ry[1];
    rx[3] = rx[0], ry[3] = ry[0];
    TEST_ASSERT_FALSE(touch_cal_compute(SX, SY, rx, ry, W, H, &got));
    TEST_ASSERT_EQUAL_INT(0, got.x_max);   // untouched on failure
}

static void test_map_degenerate(void)
{
    touch_cal_t c = {.x_min = 100, .x_max = 100, .y_min = 100, .y_max = 100};
    int x = -1, y = -1;
    touch_cal_map(&c, 500, 500, W, H, &x, &y);
    TEST_ASSERT_EQUAL_INT(0, x);
    TEST_ASSERT_EQUAL_INT(0, y);
}

void run_touch_cal_tests(void)
{
    RUN_TEST(test_swapped_inverted_y);
    RUN_TEST(test_inverted_x_not_swapped);
    RUN_TEST(test_noisy_taps);
    RUN_TEST(test_edges_beyond_raw_range);
    RUN_TEST(test_rejects_bad_taps);
    RUN_TEST(test_map_degenerate);
}
