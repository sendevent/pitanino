// USB-MIDI parsing that touches data from the device (pure C, host-tested): event
// packets, the configuration descriptor, the product name. A broken or hostile
// device must not make the firmware read or write out of bounds.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t cable, status, d1, d2;
} um_msg_t;

// A 4-byte USB-MIDI event packet: channel voice messages only (code index 0x8..0xE)
// whose status byte matches the code; data bytes masked to 7 bits. False: ignore it.
bool um_packet(const uint8_t p[4], um_msg_t *out);

// The keyboard's own octave shift undone: a key (note on / off, poly aftertouch) on
// cable 0 moved by offset semitones. A note-off (and aftertouch) uses the offset its
// note-on had (on_offset: per key as sent, 0 at first), so a key held while the offset
// changes still ends. False: the moved key is outside MIDI (drop the message).
bool um_shift(um_msg_t *m, int offset, int8_t on_offset[128]);

// The first MIDIStreaming interface (class 1, subclass 3) with a bulk IN endpoint in
// a configuration descriptor of total_len bytes. Truncated or malformed descriptors
// are walked only within total_len.
bool um_find_midi_in(const uint8_t *cfg, size_t total_len, uint8_t *intf, uint8_t *alt, uint8_t *ep_addr,
                     uint16_t *mps);

// A string descriptor (bLength, then UTF-16LE characters) as ASCII ('?' for others)
void um_product_name(const uint8_t *desc, size_t desc_size, char *out, size_t len);

#ifdef __cplusplus
}
#endif
