// A diagnostic: every USB-MIDI packet into /fs/midilog.txt (MIDI_LOG builds only)
#pragma once
#include <stdint.h>

#ifndef MIDI_LOG
#define MIDI_LOG 0
#endif

#if MIDI_LOG
void midi_log_start(const char *boot_note);   // after the storage is mounted (the boot's
                                             // line, e.g. the reset reason, is in flash then)
void midi_log_packet(const uint8_t *p); // a raw 4-byte USB-MIDI packet (any task)
void midi_log_note(const char *text);   // an event (connect...)
uint32_t midi_log_count(void);
void midi_log_sync(const char *text);   // a line written and in flash before it returns
#endif
