// Polyphonic synthesizer: MIDI in, stereo int16 out.
#pragma once

#include <stdint.h>
#include "midi.h"

void synth_init(void);
void synth_reset_slider(void);   // keyboard slider position unknown (new keyboard)

// Apply one MIDI message (called from the audio task only)
void synth_handle_midi(const midi_msg_t *m);

// Render n stereo frames (interleaved L/R) at SAMPLE_RATE.
// gain: master volume 0..1, already perceptually shaped by the caller.
void synth_render(int16_t *out, int n, float gain);

int synth_patch_count(void);
const char *synth_patch_name(int idx);
// Which sound of the full list (s_patches order, also the UI name table) idx is; -1 none
int synth_patch_id(int idx);
