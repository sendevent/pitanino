// Sampled grand piano: zones from a bank built by tools/piano/convert.py and flashed
// to the "piano" partition. The bank is memory-mapped and played straight from flash.
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct __attribute__((packed)) {
    uint8_t root, lo_note, hi_note, lo_vel, hi_vel, layer;
    uint16_t pad;
    uint32_t start, loop_start, loop_end, end;   // sample indices into the bank data
    float decay_tau;                             // s, applied from loop_start on
    float gain;
    uint32_t pad2;
} piano_zone_t;

bool piano_init(void);                           // false if no valid bank is flashed
bool piano_available(void);
int piano_sample_rate(void);
const int16_t *piano_data(void);
const piano_zone_t *piano_find_zone(uint8_t note, uint8_t vel);
