// A diagnostic: every USB-MIDI packet into /fs/midilog.txt (MIDI_LOG builds only)
#pragma once
#include <stdint.h>

#ifndef MIDI_LOG
#define MIDI_LOG 0
#endif

#if MIDI_LOG
void midi_log_start(void);              // after the storage is mounted
void midi_log_packet(const uint8_t *p); // a raw 4-byte USB-MIDI packet (any task)
void midi_log_note(const char *text);   // an event (connect...)
uint32_t midi_log_count(void);
#endif
