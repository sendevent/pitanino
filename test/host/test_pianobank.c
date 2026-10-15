// Piano sample bank checks: a good bank passes, every kind of corruption is refused
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "unity.h"
#include "pianobank.h"
#include "tests.h"

#define N_SAMPLES 4000

static uint8_t s_bank[64 + 2 * 36 + N_SAMPLES * 2];

static piano_bank_header_t *hdr(void) { return (piano_bank_header_t *)s_bank; }
static piano_zone_t *zone(int i) { return (piano_zone_t *)(s_bank + 64) + i; }

static void make_bank(void)
{
    memset(s_bank, 0, sizeof(s_bank));
    piano_bank_header_t h = {.magic = {'P', 'N', 'O', '1'}, .version = 1, .sample_rate = 32000, .n_zones = 2,
                             .zones_off = 64, .data_off = 64 + 2 * 36, .data_bytes = N_SAMPLES * 2};
    memcpy(s_bank, &h, sizeof(h));
    piano_zone_t z = {.root = 60, .lo_note = 48, .hi_note = 71, .lo_vel = 1, .hi_vel = 127, .start = 0,
                      .loop_start = 1000, .loop_end = 1900, .end = 1900, .decay_tau = 3.0f, .gain = 1.0f};
    memcpy(zone(0), &z, sizeof(z));
    z.root = 72, z.lo_note = 72, z.hi_note = 84, z.start = 2000, z.loop_start = 3000, z.loop_end = 3900;
    memcpy(zone(1), &z, sizeof(z));
}

static bool check(void)
{
    const piano_zone_t *zones;
    const int16_t *data;
    uint32_t n, rate;
    return piano_bank_validate(s_bank, sizeof(s_bank), &zones, &data, &n, &rate);
}

static void test_good_bank(void)
{
    make_bank();
    const piano_zone_t *zones;
    const int16_t *data;
    uint32_t n, rate;
    TEST_ASSERT_TRUE(piano_bank_validate(s_bank, sizeof(s_bank), &zones, &data, &n, &rate));
    TEST_ASSERT_EQUAL_UINT32(2, n);
    TEST_ASSERT_EQUAL_UINT32(32000, rate);
    TEST_ASSERT_EQUAL_PTR(s_bank + 64 + 72, data);
}

static void test_bad_headers(void)
{
    make_bank();
    hdr()->magic[0] = 'X';
    TEST_ASSERT_FALSE(check());
    make_bank();
    hdr()->version = 2;
    TEST_ASSERT_FALSE(check());
    make_bank();
    hdr()->n_zones = 0x40000000;        // zone table far past the end (and a 32-bit wrap)
    TEST_ASSERT_FALSE(check());
    make_bank();
    hdr()->data_bytes = 0xFFFFFFF0;
    TEST_ASSERT_FALSE(check());
    make_bank();
    hdr()->data_off += 1;               // odd: samples misaligned
    TEST_ASSERT_FALSE(check());
    make_bank();
    hdr()->sample_rate = 1000;
    TEST_ASSERT_FALSE(check());
    make_bank();
    TEST_ASSERT_FALSE(piano_bank_validate(s_bank, 10, NULL, NULL, NULL, NULL));   // shorter than a header
}

static void test_bad_zones(void)
{
    // Each change alone breaks the bank
    make_bank();
    zone(1)->loop_end = N_SAMPLES - 2;  // the reader looks 3 samples past the loop end
    TEST_ASSERT_FALSE(check());
    make_bank();
    zone(0)->loop_start = zone(0)->loop_end;
    TEST_ASSERT_FALSE(check());
    make_bank();
    zone(0)->loop_start = zone(0)->loop_end - 10;   // a tiny loop: a high note's step skips it
    TEST_ASSERT_FALSE(check());
    make_bank();
    zone(0)->start = zone(0)->loop_start;           // needs one sample before the loop
    TEST_ASSERT_FALSE(check());
    make_bank();
    zone(0)->root = 0;                              // stretched 71 semitones up
    TEST_ASSERT_FALSE(check());
    make_bank();
    zone(0)->hi_note = 200;
    TEST_ASSERT_FALSE(check());
    make_bank();
    zone(0)->lo_vel = 100, zone(0)->hi_vel = 50;
    TEST_ASSERT_FALSE(check());
    make_bank();
    zone(0)->decay_tau = NAN;
    TEST_ASSERT_FALSE(check());
    make_bank();
    zone(0)->decay_tau = 0.0f;
    TEST_ASSERT_FALSE(check());
    make_bank();
    zone(1)->gain = INFINITY;
    TEST_ASSERT_FALSE(check());
    make_bank();
    zone(1)->gain = -1.0f;
    TEST_ASSERT_FALSE(check());
}

void run_pianobank_tests(void)
{
    RUN_TEST(test_good_bank);
    RUN_TEST(test_bad_headers);
    RUN_TEST(test_bad_zones);
}
