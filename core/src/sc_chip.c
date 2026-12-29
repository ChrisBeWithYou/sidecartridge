/* Chip engine: a 2A03-style tone generator.
 *
 *  - Band-limited pulse (polyBLEP) at 12.5, 25, 50 and 75 percent duty.
 *  - 16-level stepped triangle for the bass role, each step band-limited.
 *  - 15-bit LFSR noise, selected through the Tone macro.
 *  - 4-bit volume envelope: start level from velocity, decay steps from Shape.
 *  - How hard a pulse note is struck is heard in its duty too, where the chip has its brightness: a soft
 *    one is a step rounder, a hard one starts a step thinner for two frames. Notes in between, and
 *    triangles and noise, only differ in level.
 *  - Vibrato from Motion with a delayed onset. Space is reserved.
 *  - Level changes glide over a short linear ramp so note on, note off, stealing
 *    and envelope steps never jump.
 *  - On a drums seat the pitch is a drum voice id and the same wave sources play a
 *    kit of one-shots; see "Drum kit" below.
 *  - Instruments (sc_voices.h) are small programs on a 60 Hz tick; see "Programs" below and
 *    sc_chip_bank.h. Ids 104 to 111 are the ones only this chip could play.
 *  - A chord on one voice (sc_arp.h): the period is written anew at every step and nothing else
 *    happens. The wave goes on from where it is and the envelope never hears of it, as on the chip.
 *    The note begins at phase 0, also on a voice taken from another. In a program the chord takes the
 *    place of a pitch list that loops; a list that is over after the attack stays.
 *  - Effect sounds (sc_fx.h) are drum layers tuned to the note, or programs; see "Effect sounds".
 *
 * Its native character is a gentle DC blocker with optional level quantisation.
 */
#include "sc_internal.h"
#include "sc_chip.h"
#include "sc_fx.h"
#include "sc_glide.h"
#include "sc_pcm.h"
#include "sc_perc.h"
#include "band_tables.h" /* sc_band_drum_voice: the ids a drums seat receives */

#include <string.h>

enum { WAVE_PULSE = 0, WAVE_TRIANGLE, WAVE_NOISE, WAVE_METAL /* bank patches only */ };

#define CHIP_STEPS 8 /* longest duty or pitch list of a program */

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
#define DECLICK_S      0.002f  /* fade of what a voice was playing when a drum takes it over */

/* One layer of a drum hit: a wave source with its own envelope and downward sweep. */
typedef struct drum_layer {
    float    gain;
    float    phase;        /* 0..1: wave cycle, or position inside one noise clock */
    float    dt_end;       /* cycles (or noise clocks) per sample once the sweep is over */
    float    dt_span;      /* extra at the start of the hit; decays by sweep */
    float    sweep;        /* 1 falling toward 0 */
    float    sweep_mul;    /* per sample (tones) or per envelope tick (noise) */
    float    duty;
    float    hp, hp_x1;    /* noise: one-zero high-pass, y = x - hp * previous x */
    float    amp;
    float    amp_target;
    float    step_up;
    float    step_down;
    float    last;         /* last sample this layer produced */
    int32_t  tick_frames;  /* frames per envelope tick */
    int32_t  tick_count;
    uint16_t tick;         /* envelope ticks since the hit started */
    uint16_t hold_ticks;
    uint16_t len_ticks;    /* the level target is 0 from here on */
    uint16_t lfsr;
    uint8_t  kind;         /* DRUM_* source */
    uint8_t  curve;        /* decay is (1 - t) to this power */
    uint8_t  onset;        /* sc_onset the level starts with */
    float    per_hz;       /* DRUM_STEPPED: 1 / sample rate */
} drum_layer;

#define DRUM_LAYERS 2

typedef struct chip_voice {
    float    sr;
    float    last_out;     /* last sample this voice added to the mix */
    float    declick;      /* remainder of a taken-over sound, fading to 0 */
    float    declick_step;
    uint8_t  role;         /* sc_seat_role, instrument or kit id from note_on */
    uint8_t  pitch;
    uint8_t  is_prog;      /* plays a bank patch */
    uint8_t  is_drum;      /* with is_prog: which member of the union below is in use */
    uint8_t  is_pcm;       /* a drum that is a sample */
    uint8_t  arping;       /* the note is a whole chord */
    union {
        struct {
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
            float    note_dt;      /* dt_base without the glide */
            float    slide_by;     /* the glide as a ratio, as last written */
            float    slide, slide_rate; /* semitones away from the note, see sc_glide.h */
            int32_t  slide_left;   /* frames to its next step */
            float    trim;         /* evens out what a soft strike does to the duty */
            uint8_t  strike;       /* 0..15, as struck */
            uint32_t bite;         /* frames of the thin start to come */
        };
        struct {
            drum_layer layers[DRUM_LAYERS];
            const struct chip_fx *fx;     /* an effect sound, else NULL */
            uint32_t fx_age, fx_span;     /* a timed one: frames since note on, and in all; 0 = not timed */
        };
        sc_pcm_voice pcm;
        struct {                   /* a bank patch: see "Programs" */
            const struct chip_patch *p;
            float    phase, dt;
            float    amp, target, up, down;
            float    slide, slide_mul; /* semitones away from the note */
            float    lfo_phase;
            float    tone, shape, motion;
            int32_t  tick_frames, left; /* frames per control tick; to the next one */
            uint16_t tick;         /* control ticks since note on */
            uint16_t wait;         /* control ticks to the next step down */
            uint8_t  vol, vel4;    /* 0..15 */
            uint8_t  duty, source; /* source: WAVE_* now playing */
            uint8_t  released, ended;
            /* only the signature sounds use what follows */
            int8_t   step[CHIP_STEPS]; /* pitch list of this note, semitones from it */
            uint8_t  steps;
            uint16_t after;        /* control ticks into the echo, 0 = none */
            uint16_t lfsr, hit_lfsr;
            float    space;
            float    dive;         /* semitones fallen */
            float    level;        /* evens out what Tone does to the loudness */
            float    clock, carry, x1, x2, hp; /* tuned short noise: place in its clock, filters */
            float    hit_clock, hit_dt, hit_amp, hit_target;
            float    bend;         /* what the last write added to the note, as a ratio */
            int16_t  note;         /* before the chord and the folds */
            uint8_t  fallen;       /* whole semitones the sweep unit has taken off it */
            int8_t   arp;          /* the step of the chord it stands on */
        } prog;
    };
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

/* A strike of up to SOFT_VEL4 is soft, from HARD_VEL4 on hard. What is played by hand and the
 * placeholder parts are in between. */
#define SOFT_VEL4   7
#define HARD_VEL4   14
#define BITE_S      (2.0f / 60.0f)

/* RMS of a pulse of 12.5, 25 and 50 percent, against the last. */
static const float k_duty_rms[3] = { 0.6614f, 0.8660f, 1.0f };

static void apply_tone(chip_voice *v)
{
    static const float duties[4] = { 0.125f, 0.25f, 0.5f, 0.75f };
    v->trim = 1.0f;
    float tone = clamp01(v->macros[SC_MACRO_TONE]);
    if (tone >= 0.8f) {
        v->wave = WAVE_NOISE;
    } else if (v->role == SC_SEAT_BASS) {
        v->wave = WAVE_TRIANGLE;
    } else {
        int zone = (int)(tone * 5.0f);
        if (zone > 3) zone = 3;
        const int as_set = zone == 3 ? 1 : zone; /* 75 sounds as 25 */
        const int struck = v->strike <= SOFT_VEL4 && as_set < 2 ? as_set + 1 : v->bite > 0 && as_set > 0 ? as_set - 1 : as_set;
        if (struck != as_set) {
            zone = struck;
            if (struck > as_set) /* a thin start is left as it is: evened out it would stand out of the mix */
                v->trim = k_duty_rms[as_set] / k_duty_rms[struck];
        }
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

/* Band-limited 16-level triangle, -1..1. Same arithmetic as the note path below, which
 * keeps its own inline copy so its output and speed are untouched. */
static float tri_wave(float t, float dt)
{
    float pos = t * 32.0f;
    int k = (int)pos;
    float frac = pos - (float)k;
    float out = tri_level(k);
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
    return out;
}

/* Band-limited pulse with its DC offset removed; peak is 2 * (1 - duty). */
static float pulse_wave(float t, float dt, float duty)
{
    float t2 = t - duty;
    if (t2 < 0.0f) t2 += 1.0f;
    return (t < duty ? 1.0f : -1.0f) + blep(t, dt) - blep(t2, dt) - (2.0f * duty - 1.0f);
}

/* ---- Drum kit ---------------------------------------------------------------
 *
 * A hit is two layers, each one of the generator's own sources: stepped triangle,
 * pulse, or the 15-bit shift register in its long or short (93-step, metallic) mode.
 * Each layer has a 4-bit envelope on a 240 Hz tick and an exponential downward sweep.
 * Velocity scales level (and slightly length) after the 4-bit envelope, so a ghost
 * note keeps its full shape.
 *
 * Macros are read once per hit, so moving one never disturbs a sounding drum. The
 * table is the sound at the default patch (Tone 0.3, Shape 0.25, Motion 0):
 *   Tone    noise clock x0.5 at 0, x1 at 0.3, x2 at 1, and the noise high-pass
 *   Shape   length x1.5 at 0, x1 at 0.25, x0.4 at 1 (higher is shorter, as on notes)
 *   Motion  sweep depth and time: as written at 0, much deeper at 1
 *   Space   reserved
 *
 * Drums are one-shots and ignore note off, except the open hat, which note off chokes:
 * the drummer ends its open hat notes at the next hat hit.
 *
 * Clap and hand percussion are in sc_chip_perc.h. Claps, shakers and tambourines begin with the strokes
 * of sc_perc.c, on the same 240 Hz tick, and then decay as any other drum.
 *
 * The sampled kits take kick, snare and toms from sc_pcm.c, one bit a step as on this chip's sample
 * channel, and the rest from one of the kits here.
 */
enum { DRUM_OFF = 0, DRUM_TRI, DRUM_PULSE, DRUM_NOISE, DRUM_METAL,
       DRUM_STEPPED /* noise on the sixteen clocks of the chip only; effect sounds */ };

#define DRUM_TICK_HZ    240.0f
#define DRUM_ATTACK_S   0.0005f
#define DRUM_STEP_S     0.002f   /* full-scale ramp between envelope steps */
#define DRUM_CHOKE_S    0.010f
#define DRUM_TONE_DT_MAX  0.03f  /* below one triangle step per sample */
#define FX_TONE_DT_MAX    0.2f   /* the pulse of an effect sound may go higher */
#define DRUM_NOISE_DT_MAX 8.0f   /* bounds the shift register work per sample */

typedef struct drum_layer_def {
    uint8_t kind, curve;
    float   gain;
    float   hz;        /* pitch, or noise clock */
    float   sweep;     /* start is hz * (1 + sweep) */
    float   sweep_ms;  /* time constant */
    float   len_ms, hold_ms;
    float   hp;        /* noise high-pass, 0..0.95 */
} drum_layer_def;

enum { DRUM_UNKNOWN = SC_BAND_DV_COUNT, DRUM_KIT_COUNT };

/* Noise clocks are the generator's documented rates: 1.789773 MHz / 32, 64, 96, 128. */
static const drum_layer_def k_kit[DRUM_KIT_COUNT][DRUM_LAYERS] = {
    [SC_BAND_DV_KICK] = {       /* deep thump with a soft beater tick */
        { DRUM_TRI,   2, 0.84f,    50.0f, 3.80f, 18.0f,  260.0f, 45.0f, 0.0f },
        { DRUM_NOISE, 1, 0.16f, 13983.0f, 0.00f, 10.0f,   12.0f,  0.0f, 0.3f } },
    [SC_BAND_DV_SNARE] = {      /* noise crack over a short falling body */
        { DRUM_NOISE, 2, 0.42f, 18643.0f, 0.00f, 20.0f,  200.0f, 12.0f, 0.3f },
        { DRUM_TRI,   2, 0.42f,   185.0f, 0.90f, 14.0f,  100.0f,  8.0f, 0.0f } },
    [SC_BAND_DV_XSTICK] = {     /* dry woody click */
        { DRUM_PULSE, 2, 0.38f,   880.0f, 0.50f,  4.0f,   38.0f,  4.0f, 0.0f },
        { DRUM_NOISE, 1, 0.14f, 27965.0f, 0.00f, 10.0f,   10.0f,  0.0f, 0.6f } },
    [SC_BAND_DV_HH_CLOSED] = {  /* tight tick */
        { DRUM_NOISE, 2, 0.23f, 55930.0f, 0.00f, 15.0f,   60.0f,  0.0f, 0.5f },
        { DRUM_METAL, 2, 0.06f, 55930.0f, 0.00f, 15.0f,   40.0f,  0.0f, 0.6f } },
    [SC_BAND_DV_HH_OPEN] = {    /* washy, slow to close */
        { DRUM_NOISE, 2, 0.23f, 55930.0f, 0.00f, 30.0f,  420.0f, 15.0f, 0.5f },
        { DRUM_METAL, 2, 0.06f, 55930.0f, 0.00f, 30.0f,  320.0f,  0.0f, 0.6f } },
    [SC_BAND_DV_HH_PEDAL] = {   /* darker and softer than the closed hat */
        { DRUM_NOISE, 2, 0.17f, 27965.0f, 0.00f, 15.0f,   45.0f,  0.0f, 0.45f },
        { DRUM_OFF,   1, 0.0f,      0.0f, 0.00f,  1.0f,    0.0f,  0.0f, 0.0f } },
    [SC_BAND_DV_RIDE] = {       /* stick tick, then a thin metallic ring */
        { DRUM_NOISE, 3, 0.20f, 55930.0f, 0.00f, 15.0f,  260.0f,  0.0f, 0.6f },
        { DRUM_METAL, 2, 0.11f, 27965.0f, 0.00f, 30.0f,  520.0f,  0.0f, 0.7f } },
    [SC_BAND_DV_CRASH] = {      /* wide burst, long tail */
        { DRUM_NOISE, 3, 0.34f, 27965.0f, 0.00f, 60.0f, 1400.0f, 30.0f, 0.3f },
        { DRUM_METAL, 3, 0.07f, 55930.0f, 0.00f, 60.0f,  900.0f,  0.0f, 0.7f } },
    [SC_BAND_DV_TOM_LOW] = {
        { DRUM_TRI,   2, 0.78f,    82.0f, 1.10f, 40.0f,  340.0f, 30.0f, 0.0f },
        { DRUM_NOISE, 1, 0.12f, 13983.0f, 0.00f, 10.0f,   16.0f,  0.0f, 0.3f } },
    [SC_BAND_DV_TOM_MID] = {
        { DRUM_TRI,   2, 0.78f,   116.0f, 1.10f, 36.0f,  300.0f, 25.0f, 0.0f },
        { DRUM_NOISE, 1, 0.12f, 13983.0f, 0.00f, 10.0f,   16.0f,  0.0f, 0.3f } },
    [SC_BAND_DV_TOM_HI] = {
        { DRUM_TRI,   2, 0.78f,   164.0f, 1.10f, 32.0f,  260.0f, 20.0f, 0.0f },
        { DRUM_NOISE, 1, 0.12f, 13983.0f, 0.00f, 10.0f,   16.0f,  0.0f, 0.3f } },
    [SC_BAND_DV_TOM_FLOOR] = {  /* lowest and longest tom; slower fall than the kick */
        { DRUM_TRI,   2, 0.80f,    62.0f, 1.10f, 45.0f,  400.0f, 35.0f, 0.0f },
        { DRUM_NOISE, 1, 0.12f, 13983.0f, 0.00f, 10.0f,   16.0f,  0.0f, 0.3f } },
    [DRUM_UNKNOWN] = {          /* a quiet closed hat: never silent, never loud */
        { DRUM_NOISE, 2, 0.12f, 55930.0f, 0.00f, 15.0f,   60.0f,  0.0f, 0.5f },
        { DRUM_OFF,   1, 0.0f,      0.0f, 0.00f,  1.0f,    0.0f,  0.0f, 0.0f } }
};

/* A bank patch: a small program on a 60 Hz tick, the way sound drivers for this generator
 * worked. Steps count from note on. */
typedef struct chip_patch {
    uint8_t wave;                 /* WAVE_PULSE, WAVE_TRIANGLE or WAVE_METAL */
    uint8_t duty[CHIP_STEPS], duties; /* 0: 12.5, 1: 25, 2: 50 percent, one after the other */
    uint8_t duty_ticks, duty_loop;/* ticks each; loop round, or stay on the last */
    int8_t  arp[CHIP_STEPS];      /* semitones; fixed, because a voice does not know the chord */
    uint8_t arps, arp_ticks, arp_loop;
    uint8_t climb;                /* ticks from silence to full, 0 = at once */
    uint8_t sustain;              /* 0..15: level where the first decay ends */
    float   step_ms, tail_ms;     /* one step down above and below it; tail 0 = hold */
    float   release_ms;
    float   vib, vib_motion;      /* semitones at Motion 0; added at 1 */
    float   slide_semi, slide_ms; /* pitch at the start, falling to the note */
    float   gain;                 /* 0: the engine does not have this instrument */
    /* The rest is for the signature sounds: 0 leaves a program as it always was. */
    uint8_t frames;               /* pitch and level move only on the 60 Hz tick */
    uint8_t duty_from;            /* a looping duty list goes back to this step */
    uint8_t fixed;                /* one level whatever the velocity; soft notes are short instead */
    uint8_t vib_square;           /* vibrato jumps between two pitches */
    float   vib_hz;               /* 0 = VIB_RATE_HZ */
    float   gate_ms;              /* the note is cut here even when held; 0 = never */
    uint8_t dive_wait, dive_shift;/* 60 Hz ticks until the sweep unit pulls it down, and its shift */
    uint8_t echo_gap, echo_len;   /* 60 Hz ticks of silence and of repeat after note off; twice */
    uint8_t hit, hit_rate, hit_short; /* noise under the start: 240 Hz ticks, clock, register mode */
    float   hit_gain;
} chip_patch;

/* The sixteen clocks the generator divides its noise from: 1.789773 MHz over 4, 8, 16 and so on. */
static const float k_noise_hz[16] = {
    447443.25f, 223721.63f, 111860.81f, 55930.41f, 27965.20f, 18643.47f, 13982.60f, 11186.08f,
    8860.26f, 7046.35f, 4709.93f, 3523.18f, 2348.78f, 1761.59f, 879.93f, 439.96f
};

/* Straight line through (0, a), (mid, 1), (1, b). A NaN macro reads as 0. */
static float macro_scale(float m, float mid, float a, float b)
{
    if (!(m > 0.0f)) return a;
    if (m > 1.0f) m = 1.0f;
    return m < mid ? a + (1.0f - a) * (m / mid) : 1.0f + (b - 1.0f) * ((m - mid) / (1.0f - mid));
}

static uint16_t ms_to_ticks(float ms)
{
    return (uint16_t)(ms * (DRUM_TICK_HZ / 1000.0f) + 0.5f);
}

#include "sc_chip_bank.h"
#include "sc_chip_perc.h"

/* ---- Effect sounds ----------------------------------------------------------------
 *
 * One-shots for prints (sc_fx.h): two drum layers or a program. A layer that is tuned takes the note
 * for its pitch, `hz` being times that. The timed ones have no envelope of their own: pitch, noise clock
 * and level are worked out on the 240 Hz tick from how much of the span is over, on sixteen levels. */
typedef struct chip_fx {
    drum_layer_def layer[DRUM_LAYERS];
    uint8_t        tuned;        /* bit per layer */
    sc_fx_ride     ride;         /* a timed one: open moves the noise clock */
    chip_patch     prog;         /* gain above 0: this instead of the layers */
} chip_fx;

#include "sc_fx_chip.h"

static const chip_fx *fx_for(uint8_t voice)
{
    return SC_VOICE_IS_FX(voice) ? &k_fx[voice - SC_VOICE_FX] : NULL;
}

/* The nearest of the sixteen clocks, in clocks per sample. */
static float stepped_dt(float dt, float per_hz)
{
    float best = k_noise_hz[0] * per_hz, off = 1.0e9f;
    for (int k = 0; k < 16; ++k) {
        const float c = k_noise_hz[k] * per_hz, d = c > dt ? c / dt : dt / c;
        if (d < off) {
            off = d;
            best = c;
        }
    }
    return best < DRUM_NOISE_DT_MAX ? best : DRUM_NOISE_DT_MAX;
}

static void drum_note_on(chip_voice *v, uint8_t voice, uint8_t id, uint16_t velocity,
                         const float macros[SC_MACROS])
{
    const sc_pcm_hit *hit = sc__pcm_hit(voice, id);
    const chip_fx *fx = fx_for(voice);
    const float note_hz = fx ? pitch_hz(id) : 1.0f;
    voice = sc__pcm_base(voice);
    const bool perc = !fx && SC_IS_PERC_VOICE(id);
    if (id > DRUM_UNKNOWN && !perc)
        id = DRUM_UNKNOWN;
    const int kit = sc__perc_kit(voice);
    const drum_layer_def *def = fx ? fx->layer : perc ? k_perc[kit][id - SC_BAND_DV_COUNT] : SC_VOICE_IS_KIT(voice) && id < SC_BAND_DV_COUNT
                                    ? k_kits[voice - SC_VOICE_KIT][id] : k_kit[id];
    const float sr = v->sr;
    const float vel = (float)velocity * (1.0f / 65535.0f);
    /* Curved, so accent, normal and ghost are clearly apart (about +3 and -12 dB). */
    const float level = (0.25f * vel + 0.75f * vel * vel) * (perc ? k_perc_level[kit][id - SC_BAND_DV_COUNT] : 1.0f);
    const float clock_mul = macro_scale(macros[SC_MACRO_TONE], 0.3f, 0.5f, 2.0f);
    const float hp_mul = macro_scale(macros[SC_MACRO_TONE], 0.3f, 0.5f, 1.2f);
    const float len_mul = macro_scale(macros[SC_MACRO_SHAPE], 0.25f, 1.5f, 0.4f) *
                          (0.6f + 0.5f * vel);
    const float motion = macros[SC_MACRO_MOTION] > 0.0f ? clamp01(macros[SC_MACRO_MOTION]) : 0.0f;

    /* A voice taken while sounding: fade its last value out under the new hit, which
     * itself always starts from the same state. */
    v->declick = v->last_out;
    v->declick_step = (v->declick < 0.0f ? -v->declick : v->declick) / (DECLICK_S * sr);
    v->is_drum = 1;
    v->is_pcm = hit != NULL;
    if (hit) {
        sc__pcm_start(&v->pcm, hit, SC_PCM_DELTA, sr, velocity, macros);
        return;
    }
    memset(v->layers, 0, sizeof v->layers);
    v->fx = fx;
    v->fx_age = 0;
    v->fx_span = fx && SC_FX_TIMED(voice) ? 2u * (uint32_t)sr : 0u;

    for (int i = 0; i < DRUM_LAYERS; ++i) {
        const drum_layer_def *d = &def[i];
        drum_layer *l = &v->layers[i];
        if (d->kind == DRUM_OFF)
            continue;
        const bool noise = d->kind >= DRUM_NOISE;
        const float dt_max = noise ? DRUM_NOISE_DT_MAX
                             : (fx || perc) && d->kind == DRUM_PULSE ? FX_TONE_DT_MAX : DRUM_TONE_DT_MAX;
        const float hz = fx && ((fx->tuned >> i) & 1u) ? d->hz * note_hz : d->hz;
        float sweep = noise ? d->sweep + 0.8f * motion : d->sweep * (1.0f + 1.5f * motion);
        float tau_s = d->sweep_ms * 0.001f * (1.0f + 0.5f * motion);

        l->kind = d->kind;
        l->curve = d->curve;
        l->gain = d->gain * level;
        l->dt_end = hz * (noise ? clock_mul : 1.0f) / sr;
        l->per_hz = 1.0f / sr;
        if (l->dt_end > dt_max) l->dt_end = dt_max;
        l->dt_span = l->dt_end * sweep;
        if (l->dt_end + l->dt_span > dt_max) l->dt_span = dt_max - l->dt_end;
        l->sweep = 1.0f;
        l->sweep_mul = 1.0f - 1.0f / (tau_s * (noise ? DRUM_TICK_HZ : sr) + 1.0f);
        l->duty = 0.25f;
        l->hp = d->hp * hp_mul;
        if (l->hp > 0.95f) l->hp = 0.95f;
        l->phase = d->kind == DRUM_TRI ? 0.75f : 0.0f; /* the triangle's rising zero */
        /* Fixed seed per drum and layer. Seed 1 is on the short mode's 93-step cycle. */
        l->lfsr = d->kind == DRUM_METAL ? 1u : (uint16_t)(0x2A5Du ^ (id * 0x0125u));
        l->amp_target = 1.0f;
        l->step_up = 1.0f / (DRUM_ATTACK_S * sr);
        l->step_down = 1.0f / (DRUM_STEP_S * sr);
        l->tick_frames = (int32_t)(sr / DRUM_TICK_HZ);
        l->tick_count = l->tick_frames;
        l->hold_ticks = ms_to_ticks(d->hold_ms);
        l->len_ticks = (uint16_t)(l->hold_ticks + ms_to_ticks((d->len_ms - d->hold_ms) * len_mul));
        if (l->len_ticks < l->hold_ticks + 2u)
            l->len_ticks = (uint16_t)(l->hold_ticks + 2u);
        l->onset = perc && noise ? sc__onset_of(voice, id) : 0;
        const sc_onset *o = sc__onset(l->onset);
        if (o->count) {
            l->hold_ticks = (uint16_t)(l->hold_ticks + o->count);
            l->len_ticks = (uint16_t)(l->len_ticks + o->count);
            l->amp_target = (float)o->level[0] * (1.0f / 15.0f);
        }
    }
}

/* Note off on the open hat: close it. Every other drum rings out. */
static void drum_note_off(chip_voice *v)
{
    if (v->pitch != SC_BAND_DV_HH_OPEN || SC_VOICE_IS_FX(v->role))
        return;
    for (int i = 0; i < DRUM_LAYERS; ++i) {
        drum_layer *l = &v->layers[i];
        l->amp_target = 0.0f;
        l->step_down = 1.0f / (DRUM_CHOKE_S * v->sr);
        l->tick = l->len_ticks; /* no further envelope steps */
    }
}

/* One envelope tick: 4-bit level from the decay curve. */
static void drum_tick(drum_layer *l)
{
    if (l->tick >= l->len_ticks)
        return;
    l->tick++;
    const sc_onset *o = sc__onset(l->onset);
    if (o->count && l->tick <= o->count) {
        l->amp_target = l->tick < o->count ? (float)o->level[l->tick] * (1.0f / 15.0f) : 1.0f;
    } else if (l->tick >= l->len_ticks) {
        l->amp_target = 0.0f;
    } else if (l->tick > l->hold_ticks) {
        float y = 1.0f - (float)(l->tick - l->hold_ticks) / (float)(l->len_ticks - l->hold_ticks);
        float e = y;
        for (int c = 1; c < l->curve; ++c)
            e *= y;
        l->amp_target = (float)(int32_t)(e * 15.0f + 0.5f) * (1.0f / 15.0f);
    }
    if (l->kind >= DRUM_NOISE)
        l->sweep *= l->sweep_mul;
}

/* Renders the layer up to the next envelope tick with its state in locals (see
 * chip_render). */
static void drum_layer_run(drum_layer *l, float *buf, uint32_t frames)
{
    const float target = l->amp_target, up = l->step_up, down = l->step_down;
    const float gain = l->gain;
    float amp = l->amp, phase = l->phase, last = l->last;

#define DRUM_GLIDE()                                                             \
    do {                                                                         \
        if (amp < target)      { amp += up;   if (amp > target) amp = target; }  \
        else if (amp > target) { amp -= down; if (amp < target) amp = target; }  \
    } while (0)

    if (l->kind >= DRUM_NOISE) {
        const int tap = l->kind == DRUM_METAL ? 6 : 1;
        const float free_dt = l->dt_end + l->dt_span * l->sweep;
        const float dt = l->kind == DRUM_STEPPED ? stepped_dt(free_dt, l->per_hz) : free_dt, inv = 1.0f / dt;
        const float hp = l->hp;
        float x1 = l->hp_x1;
        uint32_t lfsr = l->lfsr;
        float bit = (lfsr & 1u) ? 1.0f : -1.0f;
        for (uint32_t i = 0; i < frames; ++i) {
            DRUM_GLIDE();
            /* Average of the register output over this sample: clocks may be faster
             * than the sample rate, and slower ones get exact edge timing. */
            float acc = 0.0f, need = dt;
            while (phase + need >= 1.0f) {
                float part = 1.0f - phase;
                acc += bit * part;
                need -= part;
                phase = 0.0f;
                lfsr = (lfsr >> 1) | (((lfsr ^ (lfsr >> tap)) & 1u) << 14);
                bit = (lfsr & 1u) ? 1.0f : -1.0f;
            }
            acc += bit * need;
            phase += need;
            float x = acc * inv;
            last = (x - hp * x1) * amp * gain;
            x1 = x;
            buf[i] += last;
        }
        l->hp_x1 = x1;
        l->lfsr = (uint16_t)lfsr;
    } else {
        const float dt_end = l->dt_end, dt_span = l->dt_span, mul = l->sweep_mul;
        const float duty = l->duty;
        const bool tri = l->kind == DRUM_TRI;
        float sweep = l->sweep;
        for (uint32_t i = 0; i < frames; ++i) {
            DRUM_GLIDE();
            float dt = dt_end + dt_span * sweep;
            sweep *= mul;
            float out = tri ? tri_wave(phase, dt)
                            : 0.5f * pulse_wave(phase, dt, duty);
            last = out * amp * gain;
            buf[i] += last;
            phase += dt;
            if (phase >= 1.0f) phase -= 1.0f;
        }
        l->sweep = sweep;
    }
#undef DRUM_GLIDE

    l->amp = amp;
    l->phase = phase;
    l->last = last;
}

static bool drum_render(chip_voice *v, float *buf, uint32_t frames)
{
    bool sounding = false;
    float last = 0.0f;
    for (int i = 0; i < DRUM_LAYERS; ++i) {
        drum_layer *l = &v->layers[i];
        uint32_t done = 0;
        while (done < frames && l->kind != DRUM_OFF) {
            uint32_t n = frames - done;
            if (n > (uint32_t)l->tick_count)
                n = (uint32_t)l->tick_count;
            drum_layer_run(l, buf + done, n);
            done += n;
            l->tick_count -= (int32_t)n;
            if (l->tick_count <= 0) {
                l->tick_count = l->tick_frames;
                drum_tick(l);
            }
            if (l->amp <= 0.0f && l->amp_target <= 0.0f) { /* landed: exact silence */
                l->kind = DRUM_OFF;
                l->last = 0.0f;
            }
        }
        last += l->last;
        sounding = sounding || l->kind != DRUM_OFF;
    }
    v->last_out = last;
    return sounding;
}

/* A timed effect: where pitch, clock and level stand in this envelope tick. */
static void ride_tick(chip_voice *v)
{
    sc_fx_now now;
    sc__fx_at(&v->fx->ride, v->fx_age, v->fx_span, (uint32_t)v->sr, &now);
    const int vol = (int)(now.level * 15.0f + 0.5f);
    for (int i = 0; i < DRUM_LAYERS; ++i) {
        drum_layer *l = &v->layers[i];
        const bool noise = l->kind >= DRUM_NOISE, tuned = ((v->fx->tuned >> i) & 1u) != 0;
        if (l->kind == DRUM_OFF)
            continue;
        const float hz = v->fx->layer[i].hz * (tuned ? pitch_hz(v->pitch) : 1.0f);
        const float dt = hz * sc__fx_exp2(noise ? now.open : now.semi * (1.0f / 12.0f)) * l->per_hz;
        const float top = noise ? DRUM_NOISE_DT_MAX : FX_TONE_DT_MAX;
        l->dt_end = dt < top ? dt : top;
        l->amp_target = (float)(vol < 1 ? 1 : vol) * (1.0f / 15.0f);
    }
}

static bool ride_render(chip_voice *v, float *buf, uint32_t frames)
{
    const uint32_t tick = (uint32_t)v->layers[0].tick_frames, span = v->fx_span;
    const uint32_t fade = (uint32_t)v->sr * SC_FX_LAND_MS / 1000u, land = span > fade ? span - fade : 0u;
    for (uint32_t done = 0; done < frames && v->fx_age < span;) {
        const uint32_t into = v->fx_age % tick;
        if (v->fx_age < land && into == 0)
            ride_tick(v);
        if (v->fx_age == land)
            for (int i = 0; i < DRUM_LAYERS; ++i) { /* there a little early: zero for certain */
                v->layers[i].amp_target = 0.0f;
                v->layers[i].step_down = v->layers[i].amp / (float)(span - land > 2u ? span - land - 1u : 1u);
            }
        uint32_t n = v->fx_age < land ? land - v->fx_age : span - v->fx_age;
        if (n > tick - into)   n = tick - into;
        if (n > frames - done) n = frames - done;
        float last = 0.0f;
        for (int i = 0; i < DRUM_LAYERS; ++i)
            if (v->layers[i].kind != DRUM_OFF) {
                drum_layer_run(&v->layers[i], buf + done, n);
                last += v->layers[i].last;
            }
        v->last_out = last;
        v->fx_age += n;
        done += n;
    }
    if (v->fx_age < span)
        return true;
    v->last_out = 0.0f;
    return false;
}

/* Fades out what a taken-over voice was playing. True while there is more to fade. */
static bool declick_render(chip_voice *v, float *buf, uint32_t frames)
{
    float d = v->declick;
    const float step = v->declick_step;
    for (uint32_t i = 0; i < frames && d != 0.0f; ++i) {
        if (d > step)       d -= step;
        else if (d < -step) d += step;
        else                d = 0.0f;
        buf[i] += d;
    }
    v->declick = d;
    v->last_out += d;
    return d != 0.0f;
}

/* ---- Programs ------------------------------------------------------------------
 *
 * The bank patches: duty and octave steps, a two-stage 4-bit envelope, slide and vibrato, all
 * on a control tick of 240 Hz counted from note on (four to a 60 Hz program tick).
 *   Tone    one duty rounder below 0.2, thinner from 0.6 and 0.8; a triangle turns into a pulse
 *   Shape   decay times x1.5 at 0, x1 at 0.25, x0.35 at 1
 *   Motion  vibrato
 *   Space   reserved, as on the role voices
 *
 * The signature sounds (ids 104 to 111) are programs too, and use what only this chip did:
 *   frames   pitch and level are written once a 60th of a second, so the ear hears them step
 *   metal    the short register, 93 steps to a cycle, clocked at 93 times the note. The chip has
 *            only sixteen clocks and could not play it in tune; this one can. Tone below 0.2 turns
 *            it into a square after two frames, from 0.6 and 0.8 it loses its bottom
 *   fixed    the triangle has no level. Velocity goes to the noise under its start, and a ghost
 *            note is a short one. Shape moves the length counter
 *   dive     the sweep unit: the period grows by a 2^shift-th part 120 times a second. Past the
 *            longest period the channel is silent. Motion takes one or two off the shift: faster.
 *            Such a note is a one-shot and ignores note off
 *   echo     after note off the note comes back twice, quieter. Space makes the echo louder
 * The pitch list is copied into the voice at note on; a chord takes its place (chip_set_arp).
 */
static bool has_program(uint8_t voice)
{
    if (SC_VOICE_IS_FX(voice))
        return fx_for(voice)->prog.gain > 0.0f;
    return SC_VOICE_IS_INSTRUMENT(voice) && k_bank[SC_VOICE_INDEX(voice)].gain > 0.0f;
}

static uint16_t prog_wait(const chip_voice *v, float ms)
{
    const float t = ms * macro_scale(v->prog.shape, 0.25f, 1.5f, 0.35f) * (DRUM_TICK_HZ / 1000.0f);
    return (uint16_t)(t < 1.0f ? 1.0f : t + 0.5f);
}

static void prog_macro(chip_voice *v, uint8_t macro, float value)
{
    if (macro == SC_MACRO_TONE)   v->prog.tone = value;
    if (macro == SC_MACRO_SHAPE)  v->prog.shape = value;
    if (macro == SC_MACRO_MOTION) v->prog.motion = value > 0.0f ? clamp01(value) : 0.0f;
    if (macro == SC_MACRO_SPACE)  v->prog.space = value > 0.0f ? clamp01(value) : 0.0f;
}

/* What the voice runs through, one step after the other. */
static void prog_steps(chip_voice *v, const int8_t *semi, int count)
{
    v->prog.steps = (uint8_t)(count < CHIP_STEPS ? count : CHIP_STEPS);
    memcpy(v->prog.step, semi, v->prog.steps);
}

static void prog_note_on(chip_voice *v, uint8_t voice, uint8_t pitch, uint16_t velocity,
                         const float macros[SC_MACROS])
{
    const float tail = v->last_out;
    chip_voice_init(v, (uint32_t)v->sr);
    const chip_patch *p = SC_VOICE_IS_FX(voice) ? &fx_for(voice)->prog : &k_bank[SC_VOICE_INDEX(voice)];
    const uint32_t vol = ((uint32_t)velocity * 15u + 32767u) / 65535u;
    v->role = voice;
    v->pitch = pitch;
    v->is_prog = 1;
    v->declick = tail;
    v->declick_step = (tail < 0.0f ? -tail : tail) / (DECLICK_S * v->sr);
    v->last_out = tail;
    memset(&v->prog, 0, sizeof v->prog);
    v->prog.p = p;
    for (uint8_t k = 0; k < SC_MACROS; ++k)
        prog_macro(v, k, macros[k]);
    v->prog.vel4 = (uint8_t)(vol < 1u ? 1u : vol);
    v->prog.vol = p->climb ? 0 : 15;
    v->prog.wait = prog_wait(v, p->step_ms);
    v->prog.up = v->prog.down = 1.0f / (ATTACK_S * v->sr);
    v->prog.slide = p->slide_semi;
    v->prog.slide_mul = 1.0f - 1.0f / (p->slide_ms * 0.001f * DRUM_TICK_HZ + 1.0f);
    v->prog.tick_frames = (int32_t)(v->sr / DRUM_TICK_HZ);
    v->prog.phase = p->wave == WAVE_TRIANGLE ? 0.75f : 0.0f;
    prog_steps(v, p->arp, p->arps);
    v->prog.note = pitch;
    v->prog.bend = 1.0f;
    v->prog.lfsr = 1u; /* on the short register's cycle of 93 */
    v->prog.hit_lfsr = p->hit_short ? 1u : 0x2A5Du;
    v->prog.hit_dt = k_noise_hz[p->hit_rate & 15] / v->sr;
}

/* The echo after note off: silence, the note, silence, the note again. */
static void prog_echo(chip_voice *v)
{
    const chip_patch *p = v->prog.p;
    const int gap = p->echo_gap * 4, turn = gap + p->echo_len * 4, t = v->prog.after++;
    const int level = t < turn ? 6 + (int)(4.0f * v->prog.space) : 3 + (int)(4.0f * v->prog.space);
    int out = 0;
    if (t >= 2 * turn) {
        v->prog.ended = 1;
        v->prog.after--;
    } else if (t % turn >= gap) {
        out = (level * v->prog.vel4 + 7) / 15;
        if (out < 1) out = 1;
        v->prog.down = v->prog.up;
    }
    v->prog.target = (float)out * (1.0f / 15.0f);
}

#define METAL_DC    (-61.0f / 93.0f) /* mean of the short register's cycle */
#define GHOST_VEL4  7  /* half velocity and less: for a triangle, a ghost note */
#define GHOST_TICKS 14 /* 58 ms */

/* The note it plays now, inside what the generator can do. */
static int prog_note(const chip_voice *v)
{
    int note = v->prog.note + v->prog.arp;
    const int top = v->prog.p->wave == WAVE_METAL ? 96 : 115; /* bounds the register's work per sample */
    while (note > top) note -= 12;
    if (note < 0) note += 12;
    return note;
}

#define LONGEST 33 /* the lowest note a period is long enough for */

static void prog_write(chip_voice *v, int note)
{
    v->prog.dt = pitch_hz((uint8_t)note) / v->sr * v->prog.bend;
}

static void prog_tick(chip_voice *v)
{
    const chip_patch *p = v->prog.p;
    const int t = v->prog.tick >> 2; /* 60 Hz */

    int k = t / p->duty_ticks;
    if (p->duty_loop)
        k = k < p->duties ? k : p->duty_from + (k - p->duty_from) % (p->duties - p->duty_from);
    else if (k >= p->duties)
        k = p->duties - 1;
    const float tone = v->prog.tone;
    int duty = p->duty[k] + (tone < 0.2f ? 1 : tone >= 0.8f ? -2 : tone >= 0.6f ? -1 : 0);
    v->prog.source = p->wave == WAVE_TRIANGLE && tone >= 0.6f ? WAVE_PULSE : p->wave;
    if (p->wave == WAVE_TRIANGLE)
        duty = tone >= 0.8f ? 1 : 2;
    v->prog.level = !p->frames && !p->fixed ? 1.0f : tone >= 0.8f ? 1.25f : tone >= 0.6f ? 1.12f : 1.0f;
    if (p->fixed && tone >= 0.6f)
        v->prog.level = 0.75f; /* a pulse is louder than a triangle */
    if (p->wave == WAVE_METAL) {
        v->prog.level = tone >= 0.8f ? 0.92f : 1.0f;
        v->prog.hp = tone >= 0.8f ? 0.6f : tone >= 0.6f ? 0.35f : 0.0f;
        if (tone < 0.2f && t >= 2) {
            v->prog.source = WAVE_PULSE;
            v->prog.level = 0.5f;
            duty = 2;
        }
    }
    duty = duty < 0 ? 0 : duty > 2 ? 2 : duty;
    if (v->prog.source == WAVE_PULSE && p->wave == WAVE_PULSE && !SC_VOICE_IS_FX(v->role)) {
        const int struck = v->prog.vel4 <= SOFT_VEL4 && duty < 2 ? duty + 1
                         : v->prog.vel4 >= HARD_VEL4 && t < 2 && duty > 0 ? duty - 1 : duty;
        if (struck > duty)
            v->prog.level *= k_duty_rms[duty] / k_duty_rms[struck];
        duty = struck;
    }
    v->prog.duty = (uint8_t)duty;

    k = t / p->arp_ticks;
    k = p->arp_loop ? k % v->prog.steps : k < v->prog.steps ? k : v->prog.steps - 1;
    v->prog.note = (int16_t)(v->pitch + (v->arping && p->arp_loop ? 0 : v->prog.step[k]));
    int note = prog_note(v);
    float semi = v->prog.slide;
    if (p->dive_shift && t >= p->dive_wait) {
        static const float fall[8] = { 12.0f, 7.0196f, 3.8631f, 2.0391f, 1.0496f, 0.5327f, 0.2684f, 0.1347f };
        const int shift = p->dive_shift - (v->prog.motion >= 0.34f) - (v->prog.motion >= 0.67f);
        const int whole = (int)v->prog.dive;
        note -= whole;
        v->prog.fallen = (uint8_t)(whole < 127 ? whole : 127);
        semi -= v->prog.dive - (float)whole;
        if (note < LONGEST) { /* past the longest period */
            note = LONGEST;
            v->prog.vol = 0;
        }
        if (v->prog.tick & 1)
            v->prog.dive += fall[shift < 0 ? 0 : shift & 7];
    }
    const float s = v->prog.slide_mul < 0.0f ? sc__glide_next(v->prog.slide, v->prog.slide_mul)
                                            : v->prog.slide * v->prog.slide_mul;
    v->prog.slide = s > 0.01f || s < -0.01f ? s : 0.0f;
    const float depth = p->vib + p->vib_motion * v->prog.motion;
    const float into = (float)v->prog.tick * (1.0f / DRUM_TICK_HZ) - VIB_DELAY_S;
    if (depth > 0.0f && into > 0.0f) {
        const float x = 2.0f * v->prog.lfo_phase - 1.0f;
        const float fade = into < VIB_FADE_S ? into * (1.0f / VIB_FADE_S) : 1.0f;
        if (p->vib_square)
            semi += x < 0.0f ? depth : -depth;
        else
            semi += 4.0f * x * (1.0f - (x < 0.0f ? -x : x)) * depth * fade;
        v->prog.lfo_phase += (p->vib_hz > 0.0f ? p->vib_hz : VIB_RATE_HZ) / DRUM_TICK_HZ;
        if (v->prog.lfo_phase >= 1.0f) v->prog.lfo_phase -= 1.0f;
    }
    const float lin = semi * 0.057762265f;
    const bool write = !p->frames || (v->prog.tick & 3) == 0;
    if (write) {
        v->prog.bend = v->prog.slide_mul < 0.0f ? sc__fx_exp2(semi * (1.0f / 12.0f)) /* a glide may be wide */
                                                : 1.0f + lin + lin * lin * 0.5f;
        prog_write(v, note);
    }
    if (v->prog.dt > 0.45f) v->prog.dt = 0.45f;

    if (p->hit) {
        const float y = v->prog.tick < p->hit ? 1.0f - (float)v->prog.tick / (float)p->hit : 0.0f;
        v->prog.hit_target = (float)(int32_t)(y * (float)v->prog.vel4 + 0.5f) * (1.0f / 15.0f) * p->hit_gain;
    }
    if (v->prog.after) {
        prog_echo(v);
    } else if (!v->prog.released) {
        const int climb = p->climb * 4;
        if (v->prog.tick < climb) {
            v->prog.vol = (uint8_t)(15 * (v->prog.tick + 1) / climb);
        } else if (v->prog.vol > p->sustain || p->tail_ms > 0.0f) {
            if (v->prog.vol > 0 && --v->prog.wait == 0) {
                v->prog.vol--;
                v->prog.wait = prog_wait(v, v->prog.vol > p->sustain ? p->step_ms : p->tail_ms);
            }
        }
        if (p->gate_ms > 0.0f && v->prog.tick >= (p->fixed && v->prog.vel4 <= GHOST_VEL4 ? GHOST_TICKS : prog_wait(v, p->gate_ms)))
            v->prog.vol = 0;
        if (write || v->prog.vol == 0)
            v->prog.target = (float)((v->prog.vol * (p->fixed ? 15 : v->prog.vel4) + 7) / 15) * (1.0f / 15.0f);
        if (v->prog.vol == 0 && v->prog.tick >= climb)
            v->prog.ended = 1;
    }
    if (v->prog.tick < 0xFFFFu) /* a drone longer than four minutes stands still */
        v->prog.tick++;
}

/* Clocks a noise register through one sample and returns its average output, as in
 * drum_layer_run. */
static float noise_sample(uint16_t *lfsr, float *clock, float dt, int tap)
{
    float acc = 0.0f, need = dt, at = *clock;
    uint32_t reg = *lfsr;
    while (at + need >= 1.0f) {
        const float part = 1.0f - at;
        acc += (reg & 1u) ? part : -part;
        need -= part;
        at = 0.0f;
        reg = (reg >> 1) | (((reg ^ (reg >> tap)) & 1u) << 14);
    }
    acc += (reg & 1u) ? need : -need;
    *clock = at + need;
    *lfsr = (uint16_t)reg;
    return acc / dt;
}

/* The short register as a note: one cycle of the wave is one cycle of the register. High notes
 * clock it several times a sample, so each clock is spread over two samples in a triangle (a
 * single one would let false pitches through). */
static float prog_metal(chip_voice *v, float *buf, uint32_t n)
{
    const float dt = v->prog.dt * 93.0f, inv = 1.0f / dt, target = v->prog.target;
    const float gain = v->prog.p->gain * v->prog.level, hp = v->prog.hp;
    float amp = v->prog.amp, x1 = v->prog.x1, x2 = v->prog.x2, at = v->prog.clock, carry = v->prog.carry, last = 0.0f;
    uint32_t reg = v->prog.lfsr;
    for (uint32_t i = 0; i < n; ++i) {
        if (amp < target)      { amp += v->prog.up;   if (amp > target) amp = target; }
        else if (amp > target) { amp -= v->prog.down; if (amp < target) amp = target; }
        float rise = 0.0f, fall = 0.0f, from = 0.0f; /* from: 0..1 within the sample */
        for (;;) {
            const float left = (1.0f - at) * inv; /* of this clock, in samples */
            const bool next = from + left < 1.0f;
            const float to = next ? from + left : 1.0f;
            const float half = 0.5f * (to * to - from * from), whole = to - from;
            const float bit = (reg & 1u) ? 1.0f : -1.0f;
            rise += bit * half;
            fall += bit * (whole - half);
            if (!next) {
                at += whole * dt;
                break;
            }
            from = to;
            at = 0.0f;
            reg = (reg >> 1) | (((reg ^ (reg >> 6)) & 1u) << 14);
        }
        const float x = carry + fall - METAL_DC, y = 0.5f * (x + x1); /* and the top octave rolled off */
        carry = rise;
        x1 = x;
        last = (y - hp * x2) * amp * gain;
        x2 = y;
        buf[i] += last;
    }
    v->prog.amp = amp;
    v->prog.x1 = x1;
    v->prog.x2 = x2;
    v->prog.clock = at;
    v->prog.carry = carry;
    v->prog.lfsr = (uint16_t)reg;
    return last;
}

/* The noise under the start of a note. */
static float prog_hit(chip_voice *v, float *buf, uint32_t n)
{
    const float target = v->prog.hit_target;
    const int tap = v->prog.p->hit_short ? 6 : 1;
    float amp = v->prog.hit_amp, last = 0.0f;
    for (uint32_t i = 0; i < n; ++i) {
        if (amp < target)      { amp += v->prog.up; if (amp > target) amp = target; }
        else if (amp > target) { amp -= v->prog.up; if (amp < target) amp = target; }
        last = noise_sample(&v->prog.hit_lfsr, &v->prog.hit_clock, v->prog.hit_dt, tap) * amp;
        buf[i] += last;
    }
    v->prog.hit_amp = amp;
    return last;
}

static bool prog_render(chip_voice *v, float *buf, uint32_t frames)
{
    static const float duties[3] = { 0.125f, 0.25f, 0.5f };
    float last = v->last_out;
    if (v->prog.ended == 2)
        return false;
    for (uint32_t done = 0; done < frames;) {
        if (v->prog.left == 0) {
            prog_tick(v);
            v->prog.left = v->prog.tick_frames;
        }
        uint32_t n = frames - done;
        if (n > (uint32_t)v->prog.left) n = (uint32_t)v->prog.left;
        const float dt = v->prog.dt, target = v->prog.target, up = v->prog.up, down = v->prog.down;
        const float duty = duties[v->prog.duty], gain = v->prog.p->gain * v->prog.level;
        const bool tri = v->prog.source == WAVE_TRIANGLE, metal = v->prog.source == WAVE_METAL;
        if (metal)
            last = prog_metal(v, buf + done, n);
        float amp = v->prog.amp, phase = v->prog.phase;
        for (uint32_t i = 0; i < n && !metal; ++i) {
            if (amp < target)      { amp += up;   if (amp > target) amp = target; }
            else if (amp > target) { amp -= down; if (amp < target) amp = target; }
            last = (tri ? tri_wave(phase, dt) : pulse_wave(phase, dt, duty)) * amp * gain;
            buf[done + i] += last;
            phase += dt;
            if (phase >= 1.0f) phase -= 1.0f;
        }
        v->prog.amp = amp;
        v->prog.phase = phase;
        if (v->prog.p->hit && (v->prog.hit_amp > 0.0f || v->prog.hit_target > 0.0f))
            last += prog_hit(v, buf + done, n);
        v->prog.left -= (int32_t)n;
        done += n;
        if (amp <= 0.0f && target <= 0.0f && v->prog.hit_amp <= 0.0f && (v->prog.released || v->prog.ended)) {
            v->last_out = 0.0f;
            v->prog.ended = 2; /* landed */
            return false;
        }
    }
    v->last_out = last;
    return true;
}

static void chip_note_on(void *vs, uint8_t role, uint8_t pitch, uint16_t velocity,
                         const float macros[SC_MACROS])
{
    chip_voice *v = (chip_voice *)vs;
    v->role = role;
    v->pitch = pitch;
    v->arping = 0;
    if (role == SC_SEAT_DRUMS || SC_VOICE_IS_KIT(role) || (SC_VOICE_IS_FX(role) && !has_program(role))) {
        if (v->is_prog) { /* the layers start clean; what sounded fades */
            const float tail = v->last_out;
            chip_voice_init(v, (uint32_t)v->sr);
            v->last_out = tail;
            v->role = role;
            v->pitch = pitch;
        }
        drum_note_on(v, role, pitch, velocity, macros);
        return;
    }
    if (has_program(role)) {
        prog_note_on(v, role, pitch, velocity, macros);
        return;
    }
    if (v->is_drum || v->is_prog) { /* start clean and fade what was sounding out */
        float tail = v->last_out;
        chip_voice_init(v, (uint32_t)v->sr);
        v->role = role;
        v->pitch = pitch;
        v->declick = tail;
        v->declick_step = (tail < 0.0f ? -tail : tail) / (DECLICK_S * v->sr);
    }
    float hz = pitch_hz(pitch);
    v->dt_base = hz / v->sr;
    v->noise_dt = clamp01(hz * NOISE_CLOCK_MUL / v->sr);
    for (int i = 0; i < SC_MACROS; ++i)
        v->macros[i] = macros[i];

    uint32_t vol = ((uint32_t)velocity * 15u + 32767u) / 65535u;
    v->vol4 = v->strike = (uint8_t)(vol < 1u ? 1u : vol);
    v->bite = v->strike >= HARD_VEL4 ? (uint32_t)(BITE_S * v->sr) : 0u;
    v->released = 0;
    v->slide_rate = 0.0f;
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
    if (v->is_drum) {
        drum_note_off(v);
        return;
    }
    if (v->is_prog) {
        if (SC_VOICE_IS_FX(v->role)) /* a one-shot */
            return;
        if (v->prog.p->echo_len && !v->prog.ended) { /* not over yet: see prog_echo */
            if (v->prog.after == 0) {
                v->prog.after = 1;
                v->prog.target = 0.0f;
                v->prog.down = 1.0f / (v->prog.p->release_ms * 0.001f * v->sr);
            }
            return;
        }
        if (v->prog.p->dive_shift) /* a one-shot: it falls and dies away by itself */
            return;
        v->prog.released = 1;
        v->prog.target = 0.0f;
        v->prog.down = 1.0f / (v->prog.p->release_ms * 0.001f * v->sr);
        return;
    }
    v->released = 1;
    v->amp_target = 0.0f;
}

static void chip_set_macro(void *vs, uint8_t macro, float value)
{
    chip_voice *v = (chip_voice *)vs;
    if (macro >= SC_MACROS || v->is_drum) /* a drum hit keeps the macros it started with */
        return;
    if (v->is_prog) {
        prog_macro(v, macro, value);
        return;
    }
    v->macros[macro] = value;
    switch (macro) {
    case SC_MACRO_TONE:   apply_tone(v);   break;
    case SC_MACRO_SHAPE:  apply_shape(v);  break;
    case SC_MACRO_MOTION: apply_motion(v); break;
    default: break; /* Space: reserved */
    }
}

static void chip_set_span(void *vs, uint32_t frames)
{
    ((chip_voice *)vs)->fx_span = frames;
}

static void chip_set_glide(void *vs, float semis, uint32_t frames)
{
    chip_voice *v = (chip_voice *)vs;
    const float ticks = (float)frames * DRUM_TICK_HZ / v->sr;
    if (v->is_drum || SC_VOICE_IS_FX(v->role))
        return;
    if (v->is_prog) {
        v->prog.slide = semis;
        v->prog.slide_mul = sc__glide_rate(semis, ticks);
        return;
    }
    v->note_dt = v->dt_base;
    v->slide_by = 1.0f;
    v->slide = semis;
    v->slide_rate = sc__glide_rate(semis, ticks);
    v->slide_left = 0;
}

static bool role_render(chip_voice *v, float *buf, uint32_t frames);

static bool struck_render(chip_voice *v, float *buf, uint32_t frames)
{
    if (v->bite > 0) {
        const uint32_t n = frames < v->bite ? frames : v->bite;
        const bool sounding = role_render(v, buf, n);
        v->bite -= n;
        if (v->bite == 0)
            apply_tone(v);
        if (n == frames || !sounding)
            return sounding;
        buf += n;
        frames -= n;
    }
    return role_render(v, buf, frames);
}

/* The driver writes the period again on every tick while the note glides. */
static bool glide_render(chip_voice *v, float *buf, uint32_t frames)
{
    while (frames > 0 && v->slide_rate < 0.0f) {
        if (v->slide_left <= 0) {
            v->dt_base = v->note_dt;
            v->slide_by = 1.0f;
            if (v->slide == 0.0f) { /* there */
                v->slide_rate = 0.0f;
                break;
            }
            v->slide_by = sc__fx_exp2(v->slide * (1.0f / 12.0f));
            v->dt_base *= v->slide_by;
            v->slide = sc__glide_next(v->slide, v->slide_rate);
            v->slide_left = (int32_t)(v->sr * (1.0f / DRUM_TICK_HZ));
        }
        const uint32_t n = frames < (uint32_t)v->slide_left ? frames : (uint32_t)v->slide_left;
        if (!struck_render(v, buf, n))
            return false;
        v->slide_left -= (int32_t)n;
        buf += n;
        frames -= n;
    }
    return frames == 0 || struck_render(v, buf, frames);
}

static void chip_set_arp(void *vs, int8_t semi)
{
    chip_voice *v = (chip_voice *)vs;
    if (v->is_drum)
        return;
    const bool first = !v->arping;
    v->arping = 1;
    if (v->is_prog) {
        v->prog.arp = semi;
        const int note = prog_note(v) - v->prog.fallen;
        prog_write(v, note < LONGEST && v->prog.fallen ? LONGEST : note);
        if (v->prog.dt > 0.45f) v->prog.dt = 0.45f;
        return;
    }
    if (first) { /* a program begins like this anyway */
        v->declick = v->last_out;
        v->declick_step = (v->declick < 0.0f ? -v->declick : v->declick) / (DECLICK_S * v->sr);
        v->phase = v->amp = v->noise_phase = v->noise_val = 0.0f;
        v->lfsr = 1u;
    }
    const int note = v->pitch + semi;
    const float hz = pitch_hz((uint8_t)(note < 0 ? 0 : note > 127 ? 127 : note));
    v->note_dt = hz / v->sr;
    v->dt_base = v->slide_rate < 0.0f ? v->note_dt * v->slide_by : v->note_dt; /* a glide goes on over the steps */
    v->noise_dt = clamp01(hz * NOISE_CLOCK_MUL / v->sr);
}

static bool chip_render(void *vs, float *buf, uint32_t frames)
{
    chip_voice *v = (chip_voice *)vs;
    if (v->is_drum) {
        bool sounding = v->is_pcm ? sc__pcm_render(&v->pcm, buf, frames, &v->last_out)
                      : v->fx_span ? ride_render(v, buf, frames) : drum_render(v, buf, frames);
        bool fading = v->declick != 0.0f && declick_render(v, buf, frames);
        return sounding || fading;
    }
    if (v->is_prog) {
        const bool sounding = prog_render(v, buf, frames);
        const bool faded = v->declick != 0.0f && declick_render(v, buf, frames);
        return sounding || faded;
    }
    return v->slide_rate < 0.0f ? glide_render(v, buf, frames) : struck_render(v, buf, frames);
}

static bool role_render(chip_voice *v, float *buf, uint32_t frames)
{
    const float step_up = v->attack_step;
    const float step_down = v->released ? v->release_step : v->attack_step;

    /* The voice state is copied into locals for the loop and written back after it.
     * Through the pointer, every store to buf would force the compiler to reload each
     * field, because both are floats; that made this loop several times slower on the
     * small ARM cores this runs on. The arithmetic is unchanged. */
    const uint8_t  k_released = v->released, k_wave = v->wave;
    const int32_t  k_decay_period = v->decay_period;
    const float    k_dt_base = v->dt_base, k_vib_depth = v->vib_depth, k_lfo_inc = v->lfo_inc;
    const float    k_noise_dt = v->noise_dt, k_duty = v->duty, k_pulse = PULSE_GAIN * v->trim;
    const uint32_t k_vib_delay = v->vib_delay, k_vib_fade = v->vib_fade;
    uint8_t  vol4 = v->vol4;
    int32_t  decay_count = v->decay_count;
    uint32_t age = v->age;
    uint16_t lfsr = v->lfsr;
    float amp = v->amp, amp_target = v->amp_target, lfo_phase = v->lfo_phase;
    float phase = v->phase, noise_phase = v->noise_phase, noise_val = v->noise_val;
    float last = v->last_out;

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
            out = (out - (2.0f * d - 1.0f)) * k_pulse;
            break;
        }
        }

        phase += dt;
        if (phase >= 1.0f) phase -= 1.0f;

        last = out * amp;
        buf[i] += last;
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
    v->last_out = last;
    bool fading = v->declick != 0.0f && declick_render(v, buf, frames);

    /* Silent once released (or decayed to zero) and the glide has landed. */
    return fading || !(v->amp <= 0.0f && v->amp_target <= 0.0f);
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
    chip_render,
    NULL, /* set_hardware: its converters are the 15 levels and 16 steps it has anyway */
    chip_set_span,
    chip_set_glide,
    chip_set_arp
};

/* ---- Native character: gentle DC blocking, optional level quantisation ---- */

typedef struct chip_char {
    float r;       /* DC blocker pole */
    float x1, y1;
    float quant;   /* levels per unit; 0 = off */
    /* hardware mode */
    float in, z;   /* last input; low-pass */
    float r_board, lp;
    uint8_t hardware;
} chip_char;

_Static_assert(sizeof(chip_char) <= SC_CHAR_STATE_MAX, "chip character state too large");

#define DC_CUTOFF_HZ 10.0f
/* Output quantisation in levels per unit of amplitude, 0 = off.
 * 64 gives a coarse 7-bit-like output stage. */
#define CHIP_QUANT_LEVELS 0

/* Hardware mode: how the 2A03 adds its channels up, and the board behind it.
 *
 * Its mixer is not a sum. The pulses come out as 95.88 / (8128 / n + 100), n being their levels added
 * up, so the louder it already is the less another one adds: chords are pressed together, notes beat
 * against each other, and one half of a wave gets smaller than the other. Around the level it rests at
 * (n = 20) that is x / (1 + BEND x), with 1 for a full channel. A sampled drum goes the same way and
 * pushes on whatever plays beside it in the kit. Triangle and noise have a mixer that bends about half as
 * much; a seat does not say which channels it uses, so all get the one of the pulses.
 * Then a high-pass and a low-pass of one pole each. The board had a second high-pass at 440 Hz,
 * which is left out: it takes the bass out of the bass. */
#define BEND        0.148f
#define BEND_MAX    4.0f     /* the divisor stays above 0.4 */
#define BOARD_HP_HZ 90.0f
#define BOARD_LP_HZ 14000.0f
#define BOARD_GAIN  1.12f    /* back to the loudness without all this */

static float chip_mixer(float x)
{
    x = x > BEND_MAX ? BEND_MAX : x < -BEND_MAX ? -BEND_MAX : x;
    return BOARD_GAIN * x / (1.0f + BEND * x);
}

static void chip_char_board(chip_char *c, float *buf, uint32_t frames)
{
    float x1 = c->x1, y1 = c->y1, z = c->z;
    const float r = c->r_board, lp = c->lp;
    if (frames > 0)
        c->in = buf[frames - 1];
    for (uint32_t i = 0; i < frames; ++i) {
        const float x = chip_mixer(buf[i]);
        y1 = x - x1 + r * y1;
        x1 = x;
        z += lp * (y1 - z);
        buf[i] = z;
    }
    c->x1 = x1;
    c->y1 = y1;
    c->z = z;
}

/* The filters keep what they hold; the last input is put on the new scale, so nothing jumps. */
static void chip_char_set_hardware(void *cs, bool on)
{
    chip_char *c = (chip_char *)cs;
    if (on == (c->hardware != 0))
        return;
    c->hardware = on ? 1u : 0u;
    if (on) {
        c->in = c->x1;
        c->z = c->y1;
    }
    c->x1 = on ? chip_mixer(c->in) : c->in;
}

static void chip_char_init(void *cs, uint32_t sample_rate)
{
    chip_char *c = (chip_char *)cs;
    memset(c, 0, sizeof *c);
    c->r = 1.0f - (6.2831853f * DC_CUTOFF_HZ / (float)sample_rate);
    c->quant = (float)CHIP_QUANT_LEVELS;
    c->r_board = 1.0f - sc__hardware_pole(BOARD_HP_HZ, sample_rate);
    c->lp = sc__hardware_pole(BOARD_LP_HZ, sample_rate);
}

static void chip_char_process(void *cs, float *buf, uint32_t frames)
{
    chip_char *c = (chip_char *)cs;
    if (c->hardware) {
        chip_char_board(c, buf, frames);
        return;
    }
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
    chip_char_process,
    chip_char_set_hardware
};
