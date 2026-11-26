// Polyphonic synthesizer: MIDI in, stereo int16 out.
#pragma once

#include <stdint.h>
#include "midi.h"

void synth_init(void);
void synth_reset_slider(void);   // keyboard slider position unknown (new keyboard)
// A keyboard plugged in: its slider as last seen (0..100), or -1 unknown (full level)
void synth_guess_slider(int pct);

// Apply one MIDI message (called from the audio task only)
void synth_handle_midi(const midi_msg_t *m);

// Render n stereo frames (interleaved L/R) at SAMPLE_RATE.
// gain: master volume 0..1, already perceptually shaped by the caller.
void synth_render(int16_t *out, int n, float gain);

// Game sound effects, mixed in like a voice but outside MIDI (the practice engine
// never sees them). Any task may call it; the audio task picks it up.
typedef enum { SFX_NONE = 0, SFX_CATCH, SFX_MISS, SFX_LAST_LIFE, SFX_TICK } synth_sfx_t;
void synth_sfx(synth_sfx_t kind);

// The metronome: the same click on every beat. The beats are anchor_us + k * period_us
// (esp_timer time) for any k. The audio task places the clicks (within one audio block,
// ~3 ms), so the caller may set the same beats again every frame: a beat is never
// clicked twice. level 0 (or period 0): silent.
void synth_metronome(int64_t anchor_us, uint32_t period_us, uint8_t level);

int synth_patch_count(void);
const char *synth_patch_name(int idx);
// Which sound of the full list (s_patches order, also the UI name table) idx is; -1 none
int synth_patch_id(int idx);
