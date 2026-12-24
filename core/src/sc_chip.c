/* Chip engine: a 2A03-style tone generator.
 *
 *  - Band-limited pulse (polyBLEP) at 12.5, 25, 50 and 75 percent duty.
 *  - 16-level stepped triangle for the bass role, each step band-limited.
 *  - 15-bit LFSR noise, selected through the Tone macro.
 *  - 4-bit volume envelope: start level from velocity, decay steps from Shape.
 *  - Vibrato from Motion with a delayed onset. Space is reserved.
 *  - Level changes glide over a short linear ramp so note on, note off, stealing
 *    and envelope steps never jump.
 *
 * Its native character is a gentle DC blocker with optional level quantisation.
 */
#include "sc_internal.h"
#include "sc_chip.h"

#include <string.h>

enum { WAVE_PULSE = 0, WAVE_TRIANGLE, WAVE_NOISE };

#define ATTACK_S       0.002f  /* full-scale ramp time on note on */
#define RELEASE_S      0.012f  /* full-scale ramp time on note off */
#define VIB_RATE_HZ    5.5f
#define VIB_DELAY_S    0.25f
#define VIB_FADE_S     0.30f
#define VIB_MAX_SEMI   0.5f
#define PULSE_GAIN     0.5f
#define TRI_GAIN       0.7f
#define NOISE_GAIN     0.4f
#define NOISE_CLOCK_MUL 8.0f

typedef struct chip_voice {
    float    sr;
    float    phase;        /* 0..1 */
    float    dt_base;      /* cycles per sample at the nominal pitch */
    float    duty;
    float    amp;          /* current level, glides toward amp_target */
    float    amp_target;
    float    attack_step;
    float    release_step;
    float    vib_depth;    /* semitones */
    float    lfo_phase;
    float    lfo_inc;
    float    noise_phase;
    float    noise_dt;
    float    noise_val;
    float    macros[SC_MACROS];
    int32_t  decay_period; /* frames per envelope step, 0 = hold */
    int32_t  decay_count;
    uint32_t age;          /* frames since note on */
    uint32_t vib_delay;
    uint32_t vib_fade;
    uint16_t lfsr;
    uint8_t  wave;
    uint8_t  vol4;         /* 0..15 */
    uint8_t  released;
    uint8_t  role;          /* sc_seat_role from note_on */
    uint8_t  pitch;
} chip_voice;

_Static_assert(sizeof(chip_voice) <= SC_VOICE_STATE_MAX, "chip voice state too large");

/* Equal-tempered ratios for one octave, so pitch needs no libm call. */
static const double k_semitone[12] = {
    1.0, 1.0594630943592953, 1.122462048309373, 1.189207115002721,
    1.2599210498948732, 1.3348398541700344, 1.4142135623730951, 1.4983070768766815,
    1.5874010519681994, 1.681792830507429, 1.7817974362806785, 1.8877486253633868
};

static float pitch_hz(uint8_t pitch)
{
    double f = 8.175798915643707 * k_semitone[pitch % 12]; /* MIDI 0 */
    for (int o = 0; o < pitch / 12; ++o)
        f *= 2.0;
    return (float)f;
}

static float clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

static void apply_tone(chip_voice *v)
{
    static const float duties[4] = { 0.125f, 0.25f, 0.5f, 0.75f };
    float tone = clamp01(v->macros[SC_MACRO_TONE]);
    if (tone >= 0.8f) {
        v->wave = WAVE_NOISE;
    } else if (v->role == SC_SEAT_BASS) {
        v->wave = WAVE_TRIANGLE;
    } else {
        int zone = (int)(tone * 5.0f);
        if (zone > 3) zone = 3;
        v->wave = WAVE_PULSE;
        v->duty = duties[zone];
    }
}

static void apply_shape(chip_voice *v)
{
    float shape = clamp01(v->macros[SC_MACRO_SHAPE]);
    if (shape <= 0.0f) {
        v->decay_period = 0;
        return;
    }
    float inv = 1.0f - shape;
    float step_s = 0.25f * inv * inv + 0.004f;
    int32_t period = (int32_t)(step_s * v->sr);
    v->decay_period = period < 1 ? 1 : period;
    if (v->decay_count > v->decay_period || v->decay_count <= 0)
        v->decay_count = v->decay_period;
}

static void apply_motion(chip_voice *v)
{
    v->vib_depth = clamp01(v->macros[SC_MACRO_MOTION]) * VIB_MAX_SEMI;
}

static void chip_voice_init(void *vs, uint32_t sample_rate)
{
    chip_voice *v = (chip_voice *)vs;
    memset(v, 0, sizeof *v);
    v->sr = (float)sample_rate;
    v->attack_step = 1.0f / (ATTACK_S * v->sr);
    v->release_step = 1.0f / (RELEASE_S * v->sr);
    v->lfo_inc = VIB_RATE_HZ / v->sr;
    v->vib_delay = (uint32_t)(VIB_DELAY_S * v->sr);
    v->vib_fade = (uint32_t)(VIB_FADE_S * v->sr);
    v->lfsr = 1u;
    v->duty = 0.5f;
}

static void chip_note_on(void *vs, uint8_t role, uint8_t pitch, uint16_t velocity,
                         const float macros[SC_MACROS])
{
    chip_voice *v = (chip_voice *)vs;
    float hz = pitch_hz(pitch);
    v->role = role;
    v->pitch = pitch;
    v->dt_base = hz / v->sr;
    v->noise_dt = clamp01(hz * NOISE_CLOCK_MUL / v->sr);
    for (int i = 0; i < SC_MACROS; ++i)
        v->macros[i] = macros[i];

    uint32_t vol = ((uint32_t)velocity * 15u + 32767u) / 65535u;
    v->vol4 = (uint8_t)(vol < 1u ? 1u : vol);
    v->released = 0;
    v->age = 0;
    v->lfo_phase = 0.0f;
    v->decay_count = 0;
    apply_tone(v);
    apply_shape(v);
    apply_motion(v);
    v->amp_target = (float)v->vol4 * (1.0f / 15.0f);
    /* phase and amp continue: a retriggered or stolen voice glides, never jumps */
}

static void chip_note_off(void *vs)
{
    chip_voice *v = (chip_voice *)vs;
    v->released = 1;
    v->amp_target = 0.0f;
}

static void chip_set_macro(void *vs, uint8_t macro, float value)
{
    chip_voice *v = (chip_voice *)vs;
    if (macro >= SC_MACROS)
        return;
    v->macros[macro] = value;
    switch (macro) {
    case SC_MACRO_TONE:   apply_tone(v);   break;
    case SC_MACRO_SHAPE:  apply_shape(v);  break;
    case SC_MACRO_MOTION: apply_motion(v); break;
    default: break; /* Space: reserved */
    }
}

static float blep(float t, float dt)
{
    if (t < dt) {
        float x = t / dt;
        return x + x - x * x - 1.0f;
    }
    if (t > 1.0f - dt) {
        float x = (t - 1.0f) / dt;
        return x * x + x + x + 1.0f;
    }
    return 0.0f;
}

/* 32-step triangle sequence with 16 levels, mapped to -1..1. */
static float tri_level(int k)
{
    k &= 31;
    int l = k < 16 ? 15 - k : k - 16;
    return (float)l * (2.0f / 15.0f) - 1.0f;
}

static bool chip_render(void *vs, float *buf, uint32_t frames)
{
    chip_voice *v = (chip_voice *)vs;
    const float step_up = v->attack_step;
    const float step_down = v->released ? v->release_step : v->attack_step;

    /* The voice state is copied into locals for the loop and written back after it.
     * Through the pointer, every store to buf would force the compiler to reload each
     * field, because both are floats; that made this loop several times slower on the
     * small ARM cores this runs on. The arithmetic is unchanged. */
    const uint8_t  k_released = v->released, k_wave = v->wave;
    const int32_t  k_decay_period = v->decay_period;
    const float    k_dt_base = v->dt_base, k_vib_depth = v->vib_depth, k_lfo_inc = v->lfo_inc;
    const float    k_noise_dt = v->noise_dt, k_duty = v->duty;
    const uint32_t k_vib_delay = v->vib_delay, k_vib_fade = v->vib_fade;
    uint8_t  vol4 = v->vol4;
    int32_t  decay_count = v->decay_count;
    uint32_t age = v->age;
    uint16_t lfsr = v->lfsr;
    float amp = v->amp, amp_target = v->amp_target, lfo_phase = v->lfo_phase;
    float phase = v->phase, noise_phase = v->noise_phase, noise_val = v->noise_val;

    for (uint32_t i = 0; i < frames; ++i) {
        /* 4-bit envelope */
        if (!k_released && k_decay_period > 0 && vol4 > 0) {
            if (--decay_count <= 0) {
                decay_count = k_decay_period;
                vol4--;
                amp_target = (float)vol4 * (1.0f / 15.0f);
            }
        }
        /* level glide */
        if (amp < amp_target) {
            amp += step_up;
            if (amp > amp_target) amp = amp_target;
        } else if (amp > amp_target) {
            amp -= step_down;
            if (amp < amp_target) amp = amp_target;
        }

        /* vibrato with delayed onset */
        float dt = k_dt_base;
        if (k_vib_depth > 0.0f && age > k_vib_delay) {
            uint32_t into = age - k_vib_delay;
            float fade = into >= k_vib_fade ? 1.0f : (float)into / (float)k_vib_fade;
            float x = 2.0f * lfo_phase - 1.0f;
            float s = 4.0f * x * (1.0f - (x < 0.0f ? -x : x)); /* parabolic sine */
            float semi = s * k_vib_depth * fade;
            float lin = semi * 0.057762265f;                      /* ln2 / 12 */
            dt *= 1.0f + lin + lin * lin * 0.5f;
            lfo_phase += k_lfo_inc;
            if (lfo_phase >= 1.0f) lfo_phase -= 1.0f;
        }
        age++;

        float out;
        float t = phase;
        switch (k_wave) {
        case WAVE_TRIANGLE: {
            float pos = t * 32.0f;
            int k = (int)pos;
            float frac = pos - (float)k;
            out = tri_level(k);
            float since = frac * (1.0f / 32.0f);
            float until = (1.0f - frac) * (1.0f / 32.0f);
            if (since < dt) {
                float x = since / dt;
                out += 0.5f * (tri_level(k) - tri_level(k - 1)) * (x + x - x * x - 1.0f);
            }
            if (until < dt) {
                float x = -until / dt;
                out += 0.5f * (tri_level(k + 1) - tri_level(k)) * (x * x + x + x + 1.0f);
            }
            out *= TRI_GAIN;
            break;
        }
        case WAVE_NOISE:
            noise_phase += k_noise_dt;
            if (noise_phase >= 1.0f) {
                noise_phase -= 1.0f;
                uint16_t fb = (uint16_t)((lfsr ^ (lfsr >> 1)) & 1u);
                lfsr = (uint16_t)((lfsr >> 1) | (fb << 14));
                noise_val = (lfsr & 1u) ? NOISE_GAIN : -NOISE_GAIN;
            }
            out = noise_val;
            break;
        case WAVE_PULSE:
        default: {
            float d = k_duty;
            float naive = t < d ? 1.0f : -1.0f;
            float t2 = t - d;
            if (t2 < 0.0f) t2 += 1.0f;
            out = naive + blep(t, dt) - blep(t2, dt);
            out = (out - (2.0f * d - 1.0f)) * PULSE_GAIN;
            break;
        }
        }

        phase += dt;
        if (phase >= 1.0f) phase -= 1.0f;

        buf[i] += out * amp;
    }

    v->vol4 = vol4;
    v->decay_count = decay_count;
    v->age = age;
    v->lfsr = lfsr;
    v->amp = amp;
    v->amp_target = amp_target;
    v->lfo_phase = lfo_phase;
    v->phase = phase;
    v->noise_phase = noise_phase;
    v->noise_val = noise_val;

    /* Silent once released (or decayed to zero) and the glide has landed. */
    return !(v->amp <= 0.0f && v->amp_target <= 0.0f);
}

const sc_engine_api sc_chip_engine = {
    "chip",
    sizeof(chip_voice),
    1,
    SC__CHAR_CHIP,
    chip_voice_init,
    chip_note_on,
    chip_note_off,
    chip_set_macro,
    chip_render
};

/* ---- Native character: gentle DC blocking, optional level quantisation ---- */

typedef struct chip_char {
    float r;       /* DC blocker pole */
    float x1, y1;
    float quant;   /* levels per unit; 0 = off */
} chip_char;

_Static_assert(sizeof(chip_char) <= SC_CHAR_STATE_MAX, "chip character state too large");

#define DC_CUTOFF_HZ 10.0f
/* Output quantisation in levels per unit of amplitude, 0 = off.
 * 64 gives a coarse 7-bit-like output stage. */
#define CHIP_QUANT_LEVELS 0

static void chip_char_init(void *cs, uint32_t sample_rate)
{
    chip_char *c = (chip_char *)cs;
    memset(c, 0, sizeof *c);
    c->r = 1.0f - (6.2831853f * DC_CUTOFF_HZ / (float)sample_rate);
    c->quant = (float)CHIP_QUANT_LEVELS;
}

static void chip_char_process(void *cs, float *buf, uint32_t frames)
{
    chip_char *c = (chip_char *)cs;
    float x1 = c->x1, y1 = c->y1, r = c->r;
    for (uint32_t i = 0; i < frames; ++i) {
        float x = buf[i];
        float y = x - x1 + r * y1;
        x1 = x;
        y1 = y;
        if (c->quant > 0.0f) {
            float q = y * c->quant;
            q = (float)(int32_t)(q >= 0.0f ? q + 0.5f : q - 0.5f);
            y = q / c->quant;
        }
        buf[i] = y;
    }
    c->x1 = x1;
    c->y1 = y1;
}

const sc_character_api sc_chip_character = {
    "chip native",
    sizeof(chip_char),
    chip_char_init,
    chip_char_process
};
