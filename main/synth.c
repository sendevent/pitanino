// Polyphonic synth engine.
//
// Each voice is a recorded grand piano sample played from flash (piano.c), a
// 2-operator FM pair (electric piano, bells) or a small additive oscillator (organ,
// flute, chip, strings) shaped by an ADSR envelope.
// Everything here runs in the audio task; only g_state is shared with the UI.

#include <math.h>
#include <stdint.h>
#include <string.h>
#include "config.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "synth.h"
#include "app_state.h"
#include "piano.h"

#define SINE_BITS     11
#define SINE_SIZE     (1 << SINE_BITS)
#define PHASE_SHIFT   (32 - SINE_BITS)
#define PHASE_PER_RAD 683565275.6f      // 2^32 / (2*pi)
#define MAX_HARM      8
#define ENV_FLOOR     0.0001f
#define VOICE_GAIN    0.22f             // headroom for several voices before the limiter
#define LIMIT_LEVEL   0.85f             // limiter keeps the mix peak below this
#define OUTPUT_DRIVE  5.25f             // makeup gain at full volume; the limiter catches chords
                                        // (was 3.5 with a clipper that also gave 1.5x)
#define LIMIT_RELEASE 0.25f             // s
#define SAMPLE_GAIN   2.2f              // sampled piano level relative to the synth patches: a single
                                        // note at full volume peaks near the FM patches (~-3 dBFS)
#define CLIP_KNEE     0.6f              // the output stays linear up to here
#define DAMPER_TAU    0.12f             // s, piano key release with dampers
#define NO_DAMPER_NOTE 89               // F6 and up: real pianos have no dampers there
#define NO_DAMPER_TAU 1.2f

typedef enum { PATCH_SAMPLE, PATCH_FM, PATCH_ADDITIVE } patch_type_t;

typedef struct {
    const char *name;
    patch_type_t type;
    float harm[MAX_HARM];   // additive: amplitude of harmonic k+1
    float mod_ratio;        // FM: modulator frequency / carrier frequency
    float idx_start;        // FM: modulation index at note-on (scaled by velocity)
    float idx_end;          // FM: index it decays towards
    float idx_tau;          // FM: index decay time constant, s
    float attack;           // s, linear
    float decay_tau;        // s, exponential towards sustain
    float sustain;          // 0..1
    float release_tau;      // s, exponential
    float vibrato;          // built-in vibrato depth, semitones
    float gain;
} patch_t;

static const patch_t s_patches[] = {
    { .name = "Grand Piano", .type = PATCH_SAMPLE, .gain = 1.0f },
    { .name = "FM Piano", .type = PATCH_FM, .mod_ratio = 1.0f, .idx_start = 2.2f, .idx_end = 0.25f, .idx_tau = 0.35f,
      .attack = 0.002f, .decay_tau = 1.4f, .sustain = 0.0f, .release_tau = 0.12f, .gain = 1.0f },
    { .name = "Organ",   .type = PATCH_ADDITIVE, .harm = {1.0f, 0.6f, 0.0f, 0.45f, 0.0f, 0.25f, 0.0f, 0.15f},
      .attack = 0.008f, .decay_tau = 0.1f, .sustain = 1.0f, .release_tau = 0.04f, .gain = 0.55f },
    { .name = "Bells",   .type = PATCH_FM, .mod_ratio = 3.5f, .idx_start = 3.0f, .idx_end = 0.4f, .idx_tau = 0.8f,
      .attack = 0.001f, .decay_tau = 2.2f, .sustain = 0.0f, .release_tau = 0.6f, .gain = 0.9f },
    { .name = "Flute",   .type = PATCH_ADDITIVE, .harm = {1.0f, 0.12f, 0.05f},
      .attack = 0.06f, .decay_tau = 0.3f, .sustain = 0.85f, .release_tau = 0.12f, .vibrato = 0.08f, .gain = 1.0f },
    { .name = "Chip",    .type = PATCH_ADDITIVE, .harm = {1.0f, 0.0f, 0.33f, 0.0f, 0.2f, 0.0f, 0.14f, 0.0f},
      .attack = 0.002f, .decay_tau = 0.4f, .sustain = 0.6f, .release_tau = 0.05f, .gain = 0.7f },
    { .name = "Strings", .type = PATCH_ADDITIVE, .harm = {1.0f, 0.5f, 0.33f, 0.25f, 0.2f, 0.16f, 0.12f, 0.1f},
      .attack = 0.25f, .decay_tau = 0.5f, .sustain = 0.8f, .release_tau = 0.35f, .vibrato = 0.06f, .gain = 0.5f },
};
#define NUM_PATCHES (int)(sizeof(s_patches) / sizeof(s_patches[0]))

// Per-patch per-sample coefficients, derived once from the time constants above
typedef struct {
    float attack_inc, decay_coef, release_coef, idx_coef;
} patch_coefs_t;
static patch_coefs_t s_coefs[NUM_PATCHES];

// Patches that can actually play (the grand piano needs a flashed sample bank);
// instrument numbers in the UI and Program Change index this list
static int s_avail[NUM_PATCHES];
static int s_num_avail;

typedef enum { ENV_OFF, ENV_ATTACK, ENV_DECAY, ENV_RELEASE } env_stage_t;

typedef struct {
    env_stage_t stage;
    uint8_t note;
    bool key_down;
    bool sustained;          // key released while the pedal was down
    uint32_t age;            // note-on order, for voice stealing
    const patch_t *patch;
    const patch_coefs_t *coefs;
    float level;             // envelope
    float idx;               // FM index envelope (decays from 1 to 0)
    float amp;               // velocity * patch gain
    float idx_scale;         // velocity-dependent brightness
    float pan_l, pan_r;
    // sampled piano
    const piano_zone_t *zone;
    uint32_t spos, sfrac;    // read position in the bank, fraction in Q16
    float sstep;             // source samples per output sample, without pitch bend
    float decay_coef;        // per output sample, once the loop is reached
    float rel_coef;          // per output sample, after key release
    // synth patches
    uint32_t phase, mod_phase;
    uint32_t base_inc;       // phase increment without bend/vibrato
    int nharm;               // additive harmonics below Nyquist
} voice_t;

static float s_sine[SINE_SIZE];
static voice_t s_voices[MAX_VOICES];
static uint32_t s_age_counter;
static int s_patch;
static bool s_sustain;
static float s_bend_semis;       // pitch wheel, +/-2 semitones
static float s_mod_wheel;        // 0..1
static float s_channel_volume = 1.0f;   // CC7 from the keyboard's volume slider
static float s_lfo_phase;
static float s_mix_l[AUDIO_BLOCK], s_mix_r[AUDIO_BLOCK];

// ---------------------------------------------------------------------------
// Game sound effects: one sine with a pitch glide and a fade, a few hundred ms

typedef struct {
    float phase, freq, glide, amp, decay;   // glide: frequency factor per sample
    float level;                            // amp smoothed: a new sound never jumps (no click)
    int left, len;                          // samples to go, of
    int kind;
} sfx_voice_t;

static volatile int s_sfx_req;
static sfx_voice_t s_sfx;

// The metronome: its beats (set by the GUI, read here under a lock) and its click, a
// voice of its own (a game sound must not cut it off)
static portMUX_TYPE s_metro_lock = portMUX_INITIALIZER_UNLOCKED;
static struct {
    int64_t anchor_us;
    uint32_t period_us;
    int32_t anchor_beat;
    uint8_t per_bar, level;
} s_metro;
static int64_t s_metro_last_us = INT64_MIN;    // the last beat clicked
static sfx_voice_t s_click;

void synth_metronome(int64_t anchor_us, uint32_t period_us, int32_t anchor_beat, uint8_t beats_per_bar,
                     uint8_t level)
{
    taskENTER_CRITICAL(&s_metro_lock);
    s_metro.anchor_us = anchor_us;
    s_metro.period_us = period_us;
    s_metro.anchor_beat = anchor_beat;
    s_metro.per_bar = beats_per_bar ? beats_per_bar : 4;
    s_metro.level = level;
    taskEXIT_CRITICAL(&s_metro_lock);
}

// A beat due in this block: start its click (high and louder on a bar's first)
static void metro_check(void)
{
    taskENTER_CRITICAL(&s_metro_lock);
    int64_t anchor = s_metro.anchor_us;
    uint32_t period = s_metro.period_us;
    int32_t anchor_beat = s_metro.anchor_beat;
    int per_bar = s_metro.per_bar, level = s_metro.level;
    taskEXIT_CRITICAL(&s_metro_lock);
    if (!level || period < 100000) return;            // (off, or faster than 600 a minute)
    int64_t now = esp_timer_get_time();
    // The latest beat at or before now: clicked if new and not more than a block late
    int64_t d = now - anchor;
    int64_t k = d >= 0 ? d / period : -((-d + period - 1) / period);
    int64_t t = anchor + k * (int64_t)period;
    if (now - t > 20000 || t <= s_metro_last_us + period / 2) return;
    s_metro_last_us = t;
    int64_t beat = (int64_t)anchor_beat + k;
    bool accent = ((beat % per_bar) + per_bar) % per_bar == 0;
    float amp = (level >= 2 ? 0.16f : 0.07f) * (accent ? 1.4f : 1.0f);
    float f = accent ? 2000.0f : 1400.0f;
    int n = (int)(0.030f * SAMPLE_RATE);
    if (s_click.left <= 0) {
        s_click.phase = 0.0f;
        s_click.level = 0.0f;
    }
    s_click.freq = f;
    s_click.glide = powf(0.92f, 1.0f / n);              // a slight fall: a wooden tick, not a beep
    s_click.amp = amp;
    s_click.decay = powf(0.01f, 1.0f / n);
    s_click.left = s_click.len = n;
}

static void click_render(int n)
{
    metro_check();
    for (int i = 0; i < n && s_click.left > 0; i++, s_click.left--) {
        s_click.level += (s_click.amp - s_click.level) * 0.3f;     // a sharp start
        float s = sinf(s_click.phase) * s_click.level;
        s_mix_l[i] += s;
        s_mix_r[i] += s;
        s_click.phase += 2.0f * (float)M_PI * s_click.freq / SAMPLE_RATE;
        if (s_click.phase > 2.0f * (float)M_PI) s_click.phase -= 2.0f * (float)M_PI;
        s_click.freq *= s_click.glide;
        s_click.amp *= s_click.decay;
    }
}

void synth_sfx(synth_sfx_t kind)
{
    s_sfx_req = kind;
}

static void sfx_start(int kind)
{
    // freq from -> to over the sound, level, length
    float f0, f1, amp, ms;
    switch (kind) {
    case SFX_CATCH: f0 = 1320.0f, f1 = 1980.0f, amp = 0.06f, ms = 110.0f; break;   // a bright "pling"
    case SFX_MISS: f0 = 220.0f, f1 = 120.0f, amp = 0.10f, ms = 220.0f; break;      // a soft low "bonk"
    case SFX_LAST_LIFE: f0 = 660.0f, f1 = 440.0f, amp = 0.08f, ms = 380.0f; break; // a falling warning
    case SFX_TICK: f0 = 1800.0f, f1 = 1700.0f, amp = 0.05f, ms = 30.0f; break;     // a metronome tick
    default: return;
    }
    int n = (int)(ms * SAMPLE_RATE / 1000.0f);
    // A chord is several catches within a few ms: one sound is enough
    if (kind == SFX_CATCH && s_sfx.kind == SFX_CATCH && s_sfx.left > 0 && s_sfx.len - s_sfx.left < SAMPLE_RATE / 33) {
        return;
    }
    // A new sound over a running one keeps the phase (no jump in the wave: no click)
    if (s_sfx.left <= 0) {
        s_sfx.phase = 0.0f;
        s_sfx.level = 0.0f;
    }
    s_sfx.freq = f0;
    s_sfx.glide = powf(f1 / f0, 1.0f / n);
    s_sfx.amp = amp;
    s_sfx.decay = powf(0.01f, 1.0f / n);    // -40 dB by the end
    s_sfx.left = n;
    s_sfx.len = n;
    s_sfx.kind = kind;
}

static void sfx_render(int n)
{
    int req = s_sfx_req;
    if (req) {
        s_sfx_req = SFX_NONE;
        sfx_start(req);
    }
    for (int i = 0; i < n && s_sfx.left > 0; i++, s_sfx.left--) {
        s_sfx.level += (s_sfx.amp - s_sfx.level) * 0.02f;     // ~1 ms to follow
        float s = sinf(s_sfx.phase) * s_sfx.level;
        s_mix_l[i] += s;
        s_mix_r[i] += s;
        s_sfx.phase += 2.0f * (float)M_PI * s_sfx.freq / SAMPLE_RATE;
        if (s_sfx.phase > 2.0f * (float)M_PI) s_sfx.phase -= 2.0f * (float)M_PI;
        s_sfx.freq *= s_sfx.glide;
        s_sfx.amp *= s_sfx.decay;
    }
}

static inline float sine_lookup(uint32_t phase)
{
    return s_sine[phase >> PHASE_SHIFT];
}

static float tau_to_coef(float tau)
{
    return tau > 0.0f ? expf(-1.0f / (tau * SAMPLE_RATE)) : 0.0f;
}

// A MIDI controller only sends its slider position when the slider moves, so after
// (re)connecting the real position is unknown: play at full level, show "--" (with
// nothing better known: synth_guess_slider)
void synth_reset_slider(void)
{
    s_channel_volume = 1.0f;
    g_state.slider_pct = -1;
}

void synth_guess_slider(int pct)
{
    if (pct < 0 || pct > 100) {
        synth_reset_slider();
        return;
    }
    s_channel_volume = pct / 100.0f;
    g_state.slider_pct = pct;
}

void synth_init(void)
{
    for (int i = 0; i < SINE_SIZE; i++) {
        s_sine[i] = sinf(2.0f * (float)M_PI * i / SINE_SIZE);
    }
    for (int p = 0; p < NUM_PATCHES; p++) {
        const patch_t *pt = &s_patches[p];
        s_coefs[p].attack_inc = pt->attack > 0.0f ? 1.0f / (pt->attack * SAMPLE_RATE) : 1.0f;
        s_coefs[p].decay_coef = tau_to_coef(pt->decay_tau);
        s_coefs[p].release_coef = tau_to_coef(pt->release_tau);
        s_coefs[p].idx_coef = tau_to_coef(pt->idx_tau);
    }
    memset(s_voices, 0, sizeof(s_voices));
    bool have_piano = piano_init();
    s_num_avail = 0;
    for (int p = 0; p < NUM_PATCHES; p++) {
        if (s_patches[p].type != PATCH_SAMPLE || have_piano) s_avail[s_num_avail++] = p;
    }
    synth_reset_slider();
    g_state.instrument = s_patch;
}

int synth_patch_count(void) { return s_num_avail; }

int synth_patch_id(int idx)
{
    return (idx >= 0 && idx < s_num_avail) ? s_avail[idx] : -1;
}

const char *synth_patch_name(int idx)
{
    return (idx >= 0 && idx < s_num_avail) ? s_patches[s_avail[idx]].name : "?";
}

// ---------------------------------------------------------------------------
// Key / voice management

static void set_key_bit(uint8_t note, bool down)
{
    uint32_t mask = 1u << (note & 31);
    if (down) g_state.notes_down[note >> 5] |= mask;
    else      g_state.notes_down[note >> 5] &= ~mask;
}

static void release_voice(voice_t *v);

static voice_t *pick_voice(uint8_t note)
{
    voice_t *best = NULL;

    // Same note still sounding (e.g. held by the pedal): retrigger it
    for (int i = 0; i < MAX_VOICES; i++) {
        if (s_voices[i].stage != ENV_OFF && s_voices[i].note == note) return &s_voices[i];
    }
    for (int i = 0; i < MAX_VOICES; i++) {
        if (s_voices[i].stage == ENV_OFF) return &s_voices[i];
    }
    // Steal the quietest releasing voice, otherwise the oldest one
    for (int i = 0; i < MAX_VOICES; i++) {
        voice_t *v = &s_voices[i];
        if (v->stage == ENV_RELEASE && (!best || v->level < best->level)) best = v;
    }
    if (best) return best;
    for (int i = 0; i < MAX_VOICES; i++) {
        if (!best || s_voices[i].age < best->age) best = &s_voices[i];
    }
    return best;
}

static void note_on(uint8_t note, uint8_t vel)
{
    set_key_bit(note, true);           // the key is down even if no sample covers it
    const patch_t *p = &s_patches[s_avail[s_patch]];
    const piano_zone_t *zone = NULL;
    if (p->type == PATCH_SAMPLE) {
        zone = piano_find_zone(note, vel);
        if (zone == NULL) return;
        // A struck piano string is a new sound: the previous one on this key fades
        // through its damper instead of being cut off; with the pedal down the
        // dampers are lifted, so it rings on until the pedal comes up
        for (int i = 0; i < MAX_VOICES; i++) {
            voice_t *o = &s_voices[i];
            if (o->stage != ENV_OFF && o->note == note && o->patch == p) {
                o->key_down = false;
                if (s_sustain) o->sustained = true;
                else release_voice(o);
                o->note = 0xFF;
            }
        }
    }
    voice_t *v = pick_voice(note);
    float freq = 440.0f * powf(2.0f, (note - 69) / 12.0f);
    float vn = vel / 127.0f;

    // Keep the running phase and envelope level when reusing a voice: avoids clicks
    if (v->stage == ENV_OFF) {
        v->level = 0.0f;
        v->phase = 0;
        v->mod_phase = 0;
    }
    v->stage = ENV_ATTACK;
    v->note = note;
    v->key_down = true;
    v->sustained = false;
    v->age = ++s_age_counter;
    v->patch = p;
    v->coefs = &s_coefs[s_avail[s_patch]];
    v->idx = 1.0f;
    v->amp = (0.15f + 0.85f * powf(vn, 1.6f)) * p->gain;
    v->idx_scale = 0.5f + 0.5f * vn;
    v->base_inc = (uint32_t)(freq * 4294967296.0f / SAMPLE_RATE);

    if (p->type == PATCH_SAMPLE) {
        const piano_zone_t *z = zone;
        int rate = piano_sample_rate();
        v->zone = z;
        v->spos = z->start + 1;
        v->sfrac = 0;
        v->sstep = powf(2.0f, (note - z->root) / 12.0f) * rate / SAMPLE_RATE;
        v->decay_coef = expf(-v->sstep / (z->decay_tau * rate));
        v->rel_coef = tau_to_coef(note >= NO_DAMPER_NOTE ? NO_DAMPER_TAU : DAMPER_TAU);
        // The recorded layer sets the timbre; scale a little within its velocity range
        float span = z->hi_vel > z->lo_vel ? (float)(z->hi_vel - z->lo_vel) : 1.0f;
        v->amp = (0.6f + 0.4f * (vel - z->lo_vel) / span) * z->gain * SAMPLE_GAIN;
        v->level = 1.0f;
        v->stage = ENV_DECAY;   // the attack is in the recording
    }

    v->nharm = 0;
    if (p->type == PATCH_ADDITIVE) {
        for (int k = 0; k < MAX_HARM; k++) {
            if (p->harm[k] != 0.0f && freq * (k + 1) < 0.45f * SAMPLE_RATE) v->nharm = k + 1;
        }
    }

    // Gentle stereo spread: low notes lean left, high notes lean right
    float pan = (note - 60) / 48.0f * 0.35f;
    if (pan < -0.35f) pan = -0.35f;
    if (pan > 0.35f) pan = 0.35f;
    float ang = (pan + 1.0f) * (float)M_PI / 4.0f;
    v->pan_l = cosf(ang) * 1.414f;
    v->pan_r = sinf(ang) * 1.414f;
}

static void release_voice(voice_t *v)
{
    v->stage = ENV_RELEASE;
    v->sustained = false;
}

static void note_off(uint8_t note)
{
    set_key_bit(note, false);
    for (int i = 0; i < MAX_VOICES; i++) {
        voice_t *v = &s_voices[i];
        if (v->stage == ENV_OFF || v->note != note || !v->key_down) continue;
        v->key_down = false;
        if (s_sustain) v->sustained = true;
        else release_voice(v);
    }
}

static void all_notes_off(void)
{
    for (int i = 0; i < MAX_VOICES; i++) {
        s_voices[i].key_down = false;
        if (s_voices[i].stage != ENV_OFF) release_voice(&s_voices[i]);
    }
    memset((void *)g_state.notes_down, 0, sizeof(g_state.notes_down));
}

static void set_sustain(bool on)
{
    s_sustain = on;
    g_state.sustain = on;
    if (on) return;
    for (int i = 0; i < MAX_VOICES; i++) {
        if (s_voices[i].sustained) release_voice(&s_voices[i]);
    }
}

void synth_handle_midi(const midi_msg_t *m)
{
    uint8_t type = m->status & 0xF0;
    switch (type) {
    case 0x90:
        if (m->data2 > 0) note_on(m->data1 & 0x7F, m->data2);
        else note_off(m->data1 & 0x7F);
        break;
    case 0x80:
        note_off(m->data1 & 0x7F);
        break;
    case 0xB0:
        switch (m->data1) {
        case 1:   s_mod_wheel = m->data2 / 127.0f; break;
        case 7:
            s_channel_volume = m->data2 / 127.0f;
            g_state.slider_pct = (m->data2 * 100 + 63) / 127;
            break;
        case 64:  set_sustain(m->data2 >= 64); break;
        case 120: // all sound off
        case 123: all_notes_off(); break;
        case 121: // reset all controllers (the Keystation's Advanced -> RESET)
            s_mod_wheel = 0.0f;
            s_bend_semis = 0.0f;
            set_sustain(false);
            break;
        default: break;
        }
        break;
    case 0xC0:
        s_patch = m->data1 % s_num_avail;
        g_state.instrument = s_patch;
        break;
    case 0xE0: {
        int bend = ((m->data2 << 7) | m->data1) - 8192;
        s_bend_semis = bend / 8192.0f * 2.0f;
        break;
    }
    default:
        break;
    }
}

// ---------------------------------------------------------------------------
// Rendering

static inline float env_step(voice_t *v)
{
    const patch_coefs_t *c = v->coefs;
    switch (v->stage) {
    case ENV_ATTACK:
        v->level += c->attack_inc;
        if (v->level >= 1.0f) { v->level = 1.0f; v->stage = ENV_DECAY; }
        break;
    case ENV_DECAY: {
        float sus = v->patch->sustain;
        v->level = sus + (v->level - sus) * c->decay_coef;
        if (sus == 0.0f && v->level < ENV_FLOOR) v->stage = ENV_OFF;
        break;
    }
    case ENV_RELEASE:
        v->level *= c->release_coef;
        if (v->level < ENV_FLOOR) v->stage = ENV_OFF;
        break;
    default:
        break;
    }
    return v->level;
}

static void render_sample_voice(voice_t *v, int n, float pitch_mult)
{
    const int16_t *d = piano_data();
    const piano_zone_t *z = v->zone;
    uint32_t pos = v->spos, frac = v->sfrac;
    uint32_t step = (uint32_t)(v->sstep * pitch_mult * 65536.0f);
    uint32_t loop_start = z->loop_start, loop_end = z->loop_end, loop_len = loop_end - loop_start;
    float level = v->level;
    float coef = v->stage == ENV_RELEASE ? v->rel_coef : v->decay_coef;
    bool releasing = v->stage == ENV_RELEASE;
    float amp = v->amp * VOICE_GAIN * (1.0f / 32768.0f);

    for (int i = 0; i < n; i++) {
        // 4-point Hermite interpolation; the bank pads 4 samples past each loop end
        float xm1 = d[pos - 1], x0 = d[pos], x1 = d[pos + 1], x2 = d[pos + 2];
        float t = frac * (1.0f / 65536.0f);
        float c1 = 0.5f * (x1 - xm1);
        float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        float s = (((c3 * t + c2) * t + c1) * t + x0) * level * amp;
        s_mix_l[i] += s * v->pan_l;
        s_mix_r[i] += s * v->pan_r;

        // The recording carries the early decay; from the loop on, continue it
        if (releasing || pos >= loop_start) level *= coef;
        frac += step;
        pos += frac >> 16;
        frac &= 0xFFFF;
        while (pos >= loop_end) pos -= loop_len;   // a step may exceed a (short) loop
        if (level < ENV_FLOOR) {
            v->stage = ENV_OFF;
            break;
        }
    }
    v->spos = pos;
    v->sfrac = frac;
    v->level = level;
}

static void render_voice(voice_t *v, int n, float pitch_mult, float vib_semis)
{
    if (v->patch->type == PATCH_SAMPLE) {
        render_sample_voice(v, n, pitch_mult);
        return;
    }
    const patch_t *p = v->patch;
    float vib_mult = (p->vibrato + vib_semis) != 0.0f
                   ? powf(2.0f, (p->vibrato + vib_semis) * sinf(s_lfo_phase) / 12.0f) : 1.0f;
    // Through uint64: above ~12 kHz (high notes, bend, FM ratio 3.5) the product
    // exceeds 2^32, and a direct float->uint32 conversion would be undefined
    uint32_t inc = (uint32_t)(uint64_t)(v->base_inc * pitch_mult * vib_mult);
    float amp = v->amp * VOICE_GAIN;

    if (p->type == PATCH_FM) {
        uint32_t mod_inc = (uint32_t)(uint64_t)(inc * p->mod_ratio);
        float idx_coef = v->coefs->idx_coef;
        float idx_range = (p->idx_start - p->idx_end) * v->idx_scale;
        float idx_end = p->idx_end * v->idx_scale;
        for (int i = 0; i < n; i++) {
            float e = env_step(v);
            float index = idx_end + idx_range * v->idx;
            v->idx *= idx_coef;
            float mod = sine_lookup(v->mod_phase) * index * PHASE_PER_RAD;
            float s = sine_lookup(v->phase + (uint32_t)(int64_t)mod) * e * amp;
            v->phase += inc;
            v->mod_phase += mod_inc;
            s_mix_l[i] += s * v->pan_l;
            s_mix_r[i] += s * v->pan_r;
            if (v->stage == ENV_OFF) break;
        }
    } else {
        for (int i = 0; i < n; i++) {
            float e = env_step(v);
            float s = 0.0f;
            for (int k = 0; k < v->nharm; k++) {
                s += p->harm[k] * sine_lookup(v->phase * (uint32_t)(k + 1));
            }
            s *= e * amp;
            v->phase += inc;
            s_mix_l[i] += s * v->pan_l;
            s_mix_r[i] += s * v->pan_r;
            if (v->stage == ENV_OFF) break;
        }
    }
}

// Linear up to the knee, then bends smoothly towards full scale (same slope at the
// knee, so no kink); only peaks the limiter let through are shaped
static inline float soft_clip(float x)
{
    float a = fabsf(x);
    if (a <= CLIP_KNEE) return x;
    // tanh(t) by a cheap rational approximation (exact enough below t = 3, then 1)
    float t = (a - CLIP_KNEE) / (1.0f - CLIP_KNEE);
    float th = t >= 3.0f ? 1.0f : t * (27.0f + t * t) / (27.0f + 9.0f * t * t);
    if (th > 1.0f) th = 1.0f;                      // the approximation overshoots a hair near 3
    float y = CLIP_KNEE + (1.0f - CLIP_KNEE) * th;
    return x < 0 ? -y : y;
}

void synth_render(int16_t *out, int n, float gain)
{
    static float s_gain_smoothed;
    static float s_limit_gain = 1.0f;
    const float limit_rel = 1.0f - expf(-(float)AUDIO_BLOCK / (LIMIT_RELEASE * SAMPLE_RATE));

    while (n > 0) {
        int chunk = n > AUDIO_BLOCK ? AUDIO_BLOCK : n;
        memset(s_mix_l, 0, sizeof(float) * chunk);
        memset(s_mix_r, 0, sizeof(float) * chunk);

        float pitch_mult = powf(2.0f, s_bend_semis / 12.0f);
        float vib_semis = s_mod_wheel * 0.5f;
        int active = 0;
        for (int i = 0; i < MAX_VOICES; i++) {
            if (s_voices[i].stage == ENV_OFF) continue;
            render_voice(&s_voices[i], chunk, pitch_mult, vib_semis);
            active++;
        }
        g_state.active_voices = active;
        sfx_render(chunk);
        click_render(chunk);

        s_lfo_phase += 2.0f * (float)M_PI * 5.5f * chunk / SAMPLE_RATE;
        if (s_lfo_phase > 2.0f * (float)M_PI) s_lfo_phase -= 2.0f * (float)M_PI;

        // Volume is applied before the limiter, so single notes can be loud while
        // mashed chords are turned down instead of distorting. Fast attack, slow
        // release; the soft clipper catches the residue.
        float target = gain * s_channel_volume * OUTPUT_DRIVE;
        float peak = 0.0f;
        for (int i = 0; i < chunk; i++) {
            float a = fabsf(s_mix_l[i]), b = fabsf(s_mix_r[i]);
            if (a > peak) peak = a;
            if (b > peak) peak = b;
        }
        // The volume ramps from the last block's value: limit for the larger of the two
        peak *= target > s_gain_smoothed ? target : s_gain_smoothed;
        float lim_target = peak > LIMIT_LEVEL ? LIMIT_LEVEL / peak : 1.0f;
        bool attack = lim_target < s_limit_gain;
        float lim_new = attack ? lim_target : s_limit_gain + (lim_target - s_limit_gain) * limit_rel;

        // Ramp the volume across the block to avoid zipper noise. The limiter ramps
        // only on release: on attack (a chord starting at the top of the block) its
        // gain applies from the first sample, so the peak never reaches the clipper.
        float g = s_gain_smoothed, g_step = (target - g) / chunk;
        float lg = attack ? lim_new : s_limit_gain, lg_step = attack ? 0.0f : (lim_new - lg) / chunk;
        for (int i = 0; i < chunk; i++) {
            g += g_step;
            lg += lg_step;
            float l = soft_clip(s_mix_l[i] * g * lg), r = soft_clip(s_mix_r[i] * g * lg);
            // NaN would be undefined in the cast (and stays in the limiter): silence instead
            out[2 * i]     = (int16_t)(isnan(l) ? 0.0f : l * 32767.0f);
            out[2 * i + 1] = (int16_t)(isnan(r) ? 0.0f : r * 32767.0f);
        }
        s_gain_smoothed = target;
        s_limit_gain = lim_new;

        out += 2 * chunk;
        n -= chunk;
    }
}
