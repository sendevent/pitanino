// See pianobank.h.

#include <math.h>
#include <string.h>

#include "pianobank.h"

static bool zone_ok(const piano_zone_t *z, uint32_t n_samples)
{
    // The player reads data[pos - 1 .. pos + 2] with start + 1 <= pos < loop_end
    if ((uint64_t)z->start + 1 > z->loop_start || z->loop_start >= z->loop_end) return false;
    if ((uint64_t)z->loop_end + 3 >= n_samples) return false;
    if (z->loop_end - z->loop_start < PIANO_LOOP_MIN) return false;
    if (z->lo_note > z->hi_note || z->hi_note > 127 || z->lo_vel > z->hi_vel || z->hi_vel > 127) return false;
    // The root sample is stretched to every note of the zone: not too far
    if (z->root > 127 || (int)z->lo_note < (int)z->root - PIANO_ROOT_RANGE ||
        (int)z->hi_note > (int)z->root + PIANO_ROOT_RANGE) {
        return false;
    }
    // NaN or infinity would poison the whole mix
    if (!isfinite(z->decay_tau) || z->decay_tau <= 0.0f || z->decay_tau > 1000.0f) return false;
    if (!isfinite(z->gain) || z->gain < 0.0f || z->gain > 100.0f) return false;
    return true;
}

bool piano_bank_validate(const void *bank, size_t size, const piano_zone_t **zones, const int16_t **data,
                         uint32_t *n_zones, uint32_t *sample_rate)
{
    if (!bank || size < sizeof(piano_bank_header_t)) return false;
    piano_bank_header_t h;
    memcpy(&h, bank, sizeof(h));
    // 64-bit sums: a corrupt header must not wrap around and pass
    if (memcmp(h.magic, "PNO1", 4) != 0 || h.version != 1 || h.n_zones == 0 || h.n_zones > 4096 ||
        h.sample_rate < 8000 || h.sample_rate > 96000 ||
        (uint64_t)h.zones_off + (uint64_t)h.n_zones * sizeof(piano_zone_t) > size ||
        (uint64_t)h.data_off + h.data_bytes > size || (h.data_off & 1) || h.data_bytes < 8) {
        return false;
    }
    const piano_zone_t *z = (const piano_zone_t *)((const uint8_t *)bank + h.zones_off);
    uint32_t n_samples = h.data_bytes / 2;
    for (uint32_t i = 0; i < h.n_zones; i++) {
        piano_zone_t zone;
        memcpy(&zone, &z[i], sizeof(zone));
        if (!zone_ok(&zone, n_samples)) return false;
    }
    *zones = z;
    *data = (const int16_t *)((const uint8_t *)bank + h.data_off);
    *n_zones = h.n_zones;
    *sample_rate = h.sample_rate;
    return true;
}
