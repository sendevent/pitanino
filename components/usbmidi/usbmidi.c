// See usbmidi.h.

#include <string.h>

#include "usbmidi.h"

bool um_packet(const uint8_t p[4], um_msg_t *out)
{
    uint8_t cin = p[0] & 0x0F;
    if (cin < 0x8 || cin > 0xE) return false;          // sysex, realtime, misc: not used
    uint8_t status = p[1];
    if (!(status & 0x80) || (status >> 4) != cin) return false;
    out->cable = p[0] >> 4;
    out->status = status;
    out->d1 = p[2] & 0x7F;
    // Program change and channel pressure have one data byte
    out->d2 = (cin == 0xC || cin == 0xD) ? 0 : (p[3] & 0x7F);
    return true;
}

bool um_find_midi_in(const uint8_t *cfg, size_t total_len, uint8_t *intf, uint8_t *alt, uint8_t *ep_addr,
                     uint16_t *mps)
{
    const uint8_t *p = cfg, *end = cfg + total_len;
    bool in_midi = false;
    while (p + 2 <= end && p[0] >= 2) {
        uint8_t len = p[0], type = p[1];
        if (p + len > end) break;                      // truncated
        if (type == 4 && len >= 9) {                   // interface
            in_midi = p[5] == 1 && p[6] == 3;
            if (in_midi) {
                *intf = p[2];
                *alt = p[3];
            }
        } else if (type == 5 && in_midi && len >= 7) { // endpoint
            uint8_t addr = p[2], attr = p[3];
            uint16_t size = (uint16_t)((p[4] | (p[5] << 8)) & 0x7FF);
            if ((addr & 0x80) && (attr & 0x03) == 2 && size > 0) {
                *ep_addr = addr;
                *mps = size;
                return true;
            }
        }
        p += len;
    }
    return false;
}

void um_product_name(const uint8_t *desc, size_t desc_size, char *out, size_t len)
{
    if (!out || len == 0) return;
    out[0] = '\0';
    if (!desc || desc_size < 2) return;
    size_t blen = desc[0] < desc_size ? desc[0] : desc_size;
    if (blen < 2) return;
    size_t n = (blen - 2) / 2;
    if (n > len - 1) n = len - 1;
    for (size_t i = 0; i < n; i++) {
        uint16_t c = (uint16_t)(desc[2 + 2 * i] | (desc[3 + 2 * i] << 8));
        out[i] = (c >= 0x20 && c < 0x7F) ? (char)c : '?';
    }
    out[n] = '\0';
}

bool um_shift(um_msg_t *m, int offset, int8_t on_offset[128])
{
    uint8_t type = m->status & 0xF0;
    if (m->cable != 0 || (type != 0x80 && type != 0x90 && type != 0xA0)) return true;
    uint8_t key = m->d1 & 0x7F;
    if (type == 0x90 && m->d2 > 0) on_offset[key] = (int8_t)offset;
    int to = key + on_offset[key];
    if (to < 0 || to > 127) return false;
    m->d1 = (uint8_t)to;
    return true;
}
