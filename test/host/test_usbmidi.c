// USB-MIDI parsing: packets, configuration descriptors, product names
#include <string.h>
#include "unity.h"
#include "usbmidi.h"
#include "tests.h"

static void test_packets(void)
{
    um_msg_t m;
    const uint8_t on[4] = {0x09, 0x90, 60, 100};
    TEST_ASSERT_TRUE(um_packet(on, &m));
    TEST_ASSERT_EQUAL_UINT8(0, m.cable);
    TEST_ASSERT_EQUAL_UINT8(0x90, m.status);
    TEST_ASSERT_EQUAL_UINT8(60, m.d1);
    TEST_ASSERT_EQUAL_UINT8(100, m.d2);
    const uint8_t btn[4] = {0x19, 0x90, 100, 127};     // cable 1: a Keystation button
    TEST_ASSERT_TRUE(um_packet(btn, &m));
    TEST_ASSERT_EQUAL_UINT8(1, m.cable);
    const uint8_t loud[4] = {0x09, 0x90, 0xBC, 0xFF};  // data bytes over 127: masked
    TEST_ASSERT_TRUE(um_packet(loud, &m));
    TEST_ASSERT_EQUAL_UINT8(0x3C, m.d1);
    TEST_ASSERT_EQUAL_UINT8(0x7F, m.d2);
    const uint8_t pc[4] = {0x0C, 0xC0, 5, 99};         // program change: one data byte
    TEST_ASSERT_TRUE(um_packet(pc, &m));
    TEST_ASSERT_EQUAL_UINT8(0, m.d2);
    static const uint8_t bad[][4] = {
        {0x04, 0xF0, 1, 2},     // sysex
        {0x0F, 0xF8, 0, 0},     // realtime
        {0x09, 0x80, 60, 0},    // code says note-on, status note-off
        {0x09, 0x10, 60, 0},    // no status bit
        {0x00, 0x90, 60, 1},
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) TEST_ASSERT_FALSE(um_packet(bad[i], &m));
}

// config (9) + audio control interface (9) + MIDI streaming interface (9) + bulk OUT + bulk IN endpoints
static const uint8_t s_cfg[] = {
    9, 2, 52, 0, 2, 1, 0, 0x80, 50,
    9, 4, 0, 0, 0, 1, 1, 0, 0,
    9, 4, 1, 0, 2, 1, 3, 0, 0,
    9, 5, 0x02, 2, 64, 0, 0, 0, 0,
    7, 5, 0x81, 2, 64, 0, 0,
};

static void test_descriptor(void)
{
    uint8_t intf = 0xFF, alt = 0xFF, ep = 0;
    uint16_t mps = 0;
    TEST_ASSERT_TRUE(um_find_midi_in(s_cfg, sizeof(s_cfg), &intf, &alt, &ep, &mps));
    TEST_ASSERT_EQUAL_UINT8(1, intf);
    TEST_ASSERT_EQUAL_UINT8(0, alt);
    TEST_ASSERT_EQUAL_UINT8(0x81, ep);
    TEST_ASSERT_EQUAL_UINT16(64, mps);
    // Truncated before the IN endpoint ends: not found, and nothing read past the end
    TEST_ASSERT_FALSE(um_find_midi_in(s_cfg, sizeof(s_cfg) - 3, &intf, &alt, &ep, &mps));
    // A zero-length descriptor stops the walk (no endless loop)
    uint8_t loop[sizeof(s_cfg)];
    memcpy(loop, s_cfg, sizeof(s_cfg));
    loop[27] = 0;
    TEST_ASSERT_FALSE(um_find_midi_in(loop, sizeof(loop), &intf, &alt, &ep, &mps));
    // An endpoint of size 0 is no use
    memcpy(loop, s_cfg, sizeof(s_cfg));
    loop[sizeof(s_cfg) - 3] = 0;
    TEST_ASSERT_FALSE(um_find_midi_in(loop, sizeof(loop), &intf, &alt, &ep, &mps));
    // A short "interface" descriptor is skipped, not read past
    const uint8_t shortif[] = {9, 2, 13, 0, 1, 1, 0, 0x80, 50, 4, 4, 1, 0};
    TEST_ASSERT_FALSE(um_find_midi_in(shortif, sizeof(shortif), &intf, &alt, &ep, &mps));
}

static void test_product_name(void)
{
    char out[40];
    const uint8_t name[] = {12, 3, 'K', 0, 'e', 0, 'y', 0, 0x16, 0x04, 'S', 0};
    um_product_name(name, sizeof(name), out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Key?S", out);
    const uint8_t empty[] = {0, 3};
    um_product_name(empty, sizeof(empty), out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("", out);
    const uint8_t lying[] = {200, 3, 'A', 0};          // claims more than there is
    um_product_name(lying, sizeof(lying), out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("A", out);
    char small[3];
    um_product_name(name, sizeof(name), small, sizeof(small));
    TEST_ASSERT_EQUAL_STRING("Ke", small);
}

// The keyboard's octave shift undone; a key held across an offset change still ends
static void test_shift(void)
{
    int8_t on[128] = {0};
    um_msg_t m = {0, 0x98, 24, 100};                    // C1 from a keyboard shifted down
    TEST_ASSERT_TRUE(um_shift(&m, 12, on));
    TEST_ASSERT_EQUAL_UINT8(36, m.d1);
    um_msg_t off = {0, 0x88, 24, 0};
    TEST_ASSERT_TRUE(um_shift(&off, 0, on));            // offset changed meanwhile: still +12
    TEST_ASSERT_EQUAL_UINT8(36, off.d1);
    um_msg_t on0 = {0, 0x98, 24, 0};                    // note-on with velocity 0 = off
    TEST_ASSERT_TRUE(um_shift(&on0, -12, on));
    TEST_ASSERT_EQUAL_UINT8(36, on0.d1);
    um_msg_t hi = {0, 0x98, 120, 90};
    TEST_ASSERT_FALSE(um_shift(&hi, 12, on));           // beyond MIDI: dropped
    um_msg_t cc = {0, 0xB8, 7, 64};                     // not a key: as it is
    TEST_ASSERT_TRUE(um_shift(&cc, 12, on));
    TEST_ASSERT_EQUAL_UINT8(7, cc.d1);
    um_msg_t btn = {1, 0x90, 94, 127};                  // a button on cable 1: as it is
    TEST_ASSERT_TRUE(um_shift(&btn, 12, on));
    TEST_ASSERT_EQUAL_UINT8(94, btn.d1);
}

void run_usbmidi_tests(void)
{
    RUN_TEST(test_packets);
    RUN_TEST(test_descriptor);
    RUN_TEST(test_product_name);
    RUN_TEST(test_shift);
}
