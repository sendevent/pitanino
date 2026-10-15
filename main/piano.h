// Sampled grand piano: zones from a bank built by tools/piano/convert.py and flashed
// to the "piano" partition. The bank is memory-mapped and played straight from flash.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "pianobank.h"   // piano_zone_t, the bank format and its checks

bool piano_init(void);                           // false if no valid bank is flashed
bool piano_available(void);
int piano_sample_rate(void);
const int16_t *piano_data(void);
const piano_zone_t *piano_find_zone(uint8_t note, uint8_t vel);
