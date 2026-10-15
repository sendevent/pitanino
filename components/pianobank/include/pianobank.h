// Format and checks of the piano sample bank (built by tools/piano/convert.py,
// flashed to the "piano" partition, read by main/piano.c). Pure C, host-tested: a
// bank that is corrupt or odd must be refused, never played (the player reads
// samples straight from flash: a bad index there crashes the board at the boot chime).
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct __attribute__((packed)) {
    char magic[4];                               // "PNO1"
    uint32_t version, sample_rate, n_zones, zones_off, data_off, data_bytes;
    uint8_t reserved[36];
} piano_bank_header_t;

typedef struct __attribute__((packed)) {
    uint8_t root, lo_note, hi_note, lo_vel, hi_vel, layer;
    uint16_t pad;
    uint32_t start, loop_start, loop_end, end;   // sample indices into the bank data
    float decay_tau;                             // s, applied from loop_start on
    float gain;
    uint32_t pad2;
} piano_zone_t;

#define PIANO_LOOP_MIN    64      // samples: a step (up to 8x pitch) never skips a whole loop
#define PIANO_ROOT_RANGE  36      // semitones a zone may stretch its root sample

// Checks a bank of `size` bytes; on success fills the zone table and sample pointers
bool piano_bank_validate(const void *bank, size_t size, const piano_zone_t **zones, const int16_t **data,
                         uint32_t *n_zones, uint32_t *sample_rate);

#ifdef __cplusplus
}
#endif
