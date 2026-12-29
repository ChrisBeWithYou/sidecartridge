/* Wavetable engine: a modern voice with stacked oscillators, a filter and movement.
 *
 *   A (1 to 5 detuned copies) + B (1 or 2 copies) + noise > low-pass > level --+--> out
 *                                                      sine sub > level -------+
 *
 *  - A and B read built-in single-cycle waves (sc_wave_tables.h, band-limited per octave) and
 *    glide along a short row of them: the table position. The copies are summed in integers.
 *  - The filter is a two-pole state-variable one solved per sample without a delay in its loop
 *    (trapezoidal integrators), stable at any setting. Pitched voices use its low-pass, the
 *    drum kit also its band-pass and high-pass. The sub goes around it and stays clean.
 *  - Long tables (rows of 6 to 16 waves, k_wl) are for sounds that are the journey: such a patch
 *    has a travel of its own on top of the position, once, back and forth or in steps, timed
 *    from note on. Short rows and the older patches know nothing of it.
 *  - Level envelope as in the FM engine: linear attack, a fast fall to a sustain level, a slow
 *    decay, exponential release. A second envelope opens the filter and can push the table.
 *  - Envelopes, LFO, filter and table position move on a tick of WAVE_TICK samples counted from
 *    note on and ramp linearly in between. Nothing depends on the block size.
 *  - Every note starts from the same state, phases included. A note that takes over a held one
 *    fades it out (declick) and, on bass and lead, glides from its pitch. Only that pitch is
 *    read, so a loop repeats exactly.
 *  - A chord on one voice (sc_arp.h) is not this engine's own trick, but it can: the copies and the sub
 *    step together, their phases and envelopes go on, and the tables are the ones for the step's pitch. The
 *    filter stays where the lowest note puts it. There is no instrument for it here.
 *  - Mono, like every seat: the stack is wide in pitch, not in space.
 *  - Instruments and extra kits (sc_voices.h) are more patches of the same kind: sc_wave_bank.h.
 *
 * Macros, each neutral at the seat's default patch value:
 *   Tone    filter cutoff
 *   Shape   table position
 *   Motion  spread of the copies and depth of the LFO; on a long table also how far the sound
 *           travels (below its neutral 0.3) and how fast (above it)
 *   Space   longer release, and a tail that stays open instead of closing
 * The drum kit reads them as the other kits do; see "Drum kit".
 *
 * No libm: pitch and cutoff use wave_exp2, the filter's tangent is a ratio of polynomials.
 */
#include "sc_internal.h"
#include "sc_wave.h"
#include "sc_wave_tables.h"
#include "sc_fx.h"
#include "sc_glide.h"
#include "sc_pcm.h"
#include "sc_perc.h"
#include "band_tables.h"   /* sc_band_drum_voice: the ids a drums seat receives */

#include <string.h>

#define WAVE_TICK     16        /* samples per envelope tick */
#define WAVE_SILENT   0.0007f   /* a level below this (-63 dB) ends */
#define WAVE_REL_MAX  0.30f     /* longest release time constant, seconds */
#define COPIES_A      5
#define COPIES_B      2
#define COPIES        (COPIES_A + COPIES_B)
#define ROW_MAX       5         /* waves in one short table */
#define FRAC_BITS     12        /* of the interpolation between two entries */
#define DECLICK_S     0.002f
#define PHASE_FIRST   0x01000000u    /* 1/256 of a cycle */
#define SEMI_TO_LIN   0.057762265f   /* ln 2 / 12 */
#define CENT_TO_LIN   0.00057762265f
#define PI_F          3.14159265f
#define SINE_PEAK     (1.41421356f * WT_RMS)

/* ---- Tables: rows of waves the position moves along ------------------------------ */

typedef enum { ROW_CLASSIC = 0, ROW_GLASS, ROW_GROWL,
               ROW_SWEEP, ROW_SYNC, ROW_MOUTH, ROW_CHIME, ROW_PRISM, ROW_BLOOM, ROW_COUNT } wave_row_id;
#define ROW_LONG ROW_SWEEP      /* the long tables from here on */

/* A short row names its waves in k_wt; a long one is `count` waves of k_wl from wave[0] on. */
typedef struct wave_row { uint8_t count; uint8_t wave[ROW_MAX]; } wave_row;

static const wave_row k_row[ROW_COUNT] = {
    [ROW_CLASSIC] = { 5, { WT_TRIANGLE, WT_SAW, WT_SQUARE, WT_PULSE_25, WT_PULSE_12 } },
    [ROW_GLASS]   = { 4, { WT_SINE, WT_HOLLOW, WT_GLASS, WT_BELL } },
    [ROW_GROWL]   = { 5, { WT_SINE, WT_GROWL, WT_VOWEL_O, WT_VOWEL_A, WT_VOWEL_E } },
    [ROW_SWEEP]   = { WL_SWEEP_COUNT, { WL_SWEEP } },
    [ROW_SYNC]    = { WL_SYNC_COUNT,  { WL_SYNC } },
    [ROW_MOUTH]   = { WL_MOUTH_COUNT, { WL_MOUTH } },
    [ROW_CHIME]   = { WL_CHIME_COUNT, { WL_CHIME } },   /* play it CHIME_SEMI down */
    [ROW_PRISM]   = { WL_PRISM_COUNT, { WL_PRISM } },
    [ROW_BLOOM]   = { WL_BLOOM_COUNT, { WL_BLOOM } }
};
#define CHIME_SEMI (-39.863137f) /* ten times lower: the bell's pitch is its tenth harmonic */

/* ---- Patches ----------------------------------------------------------------------- */

typedef enum { FILT_LOW = 0, FILT_BAND, FILT_HIGH } wave_filt;

/* How a long table is travelled: from an offset home, fast first; out and back, over and over; or
 * from one wave to another in steps. */
typedef enum { SCAN_ONCE = 0, SCAN_SWING, SCAN_STEPS } wave_scan;

typedef struct wave_osc_def {
    uint8_t row;                    /* wave_row_id */
    uint8_t copies;                 /* 0 = off */
    float   level;                  /* of the whole stack, whatever its size */
    float   semi;                   /* against the note */
    float   pos_lo, pos, pos_hi;    /* table position at Shape 0, neutral and 1 */
} wave_osc_def;

typedef struct wave_patch {
    wave_osc_def osc[2];
    float detune, detune_motion;    /* cents of the outermost copies; added at Motion 1 */
    float hz, sub_hz;               /* drum kit only: fixed pitches */
    float level;                    /* of the voice; the kit sets its parts instead */
    float sub, noise;               /* against the oscillators */
    float attack_ms, decay_ms, sustain;
    float fade_s;                   /* slow decay on top, 0 = none */
    float release_ms;
    float sub_ms;                   /* drum kit only: the sub decays on its own */
    float cut, cut_key, cut_vel;    /* octaves above 1 kHz at pitch 60; per octave; soft to hard */
    float damp;                     /* 2 = no resonance, lower rings */
    float env_oct, env_attack_ms, env_ms, env_pos; /* second envelope: octaves, table steps */
    float lfo_hz, lfo_delay_s;
    float lfo_cut, lfo_pos;         /* octaves and table steps at Motion 1 */
    float vib, vib_motion;          /* semitones at Motion 0; added at 1 */
    float slide_semi, slide_ms;     /* pitch at the start, falling to the note */
    float glide_ms;                 /* bass and lead: time constant from a held note */
    float tone_mid, shape_mid;      /* the macros' neutral values */
    float scan, scan_ms;            /* long tables: how far in table steps, and the time of the way
                                     * home, of there and back, or of one step */
    uint8_t scan_way;               /* wave_scan */
    uint8_t filt;                   /* wave_filt */
    uint8_t scatter;                /* 1: the copies start at different phases */
} wave_patch;

typedef struct wave_voice {
    const wave_patch *p;
    float    sr;
    float    last_out;          /* last sample this voice added to the mix */
    float    declick, declick_step;
    uint32_t phase[COPIES], inc[COPIES]; /* A, then B; inc at the nominal pitch */
    uint32_t sub_phase, sub_inc;
    uint32_t noise;
    float    gain[2];           /* oscillators, integer sums to amplitude */
    float    level, sub_level;  /* full levels, velocity included */
    float    out, out_step;     /* level now, ramping */
    float    sub_out, sub_step;
    float    attack, fall, slow, fall_mul, slow_mul;
    union {                     /* the state is full: a drum hit and a note share one place */
        float sub_fall;         /* drum kit: the sub's own decay */
        float scan;             /* notes: where the travel is, in ways or steps */
    };
    union {
        float  sub_fall_mul;    /* drum kit */
        int8_t arp;             /* notes: semitones above pitch, the step of a chord on one voice */
    };
    float    env_attack, env_fall, env_mul;
    float    cut;               /* octaves above 1 kHz before anything that moves */
    float    s1, s2;            /* filter integrators */
    float    c[3], c_step[3];   /* filter coefficients, ramping */
    float    mix[2], mix_step[2];  /* table position past the left-hand wave, base[] */
    float    lfo_phase;
    float    slide;             /* semitones away from the note */
    union {
        float    slide_mul;
        uint32_t span;          /* a timed effect, which has no slide: frames in all */
    };
    float    bend;              /* pitch factor for this tick */
    uint32_t age;               /* ticks since note on */
    uint16_t macros[SC_MACROS];
    uint16_t velocity;
    uint8_t  pitch, role;
    uint8_t  table_level[2], base[2]; /* octave level and left-hand wave of each oscillator */
    uint8_t  left;              /* samples left in this tick */
    uint8_t  released, landing, ended;
} wave_voice;

_Static_assert(sizeof(wave_voice) <= SC_VOICE_STATE_MAX, "wavetable voice state too large");

static const wave_patch k_patch[SC_SEAT_ROLE_COUNT] = {
    /* Supersaw: five saws, two more an octave up, and a sine that keeps the body steady while
     * the stack beats. */
    [SC_SEAT_CHORDS] = {
        .osc = { { ROW_CLASSIC, 5, 1.00f,  0.0f, 0.35f, 1.0f, 3.0f },
                 { ROW_CLASSIC, 2, 0.32f, 12.0f, 0.35f, 1.0f, 3.0f } },
        .detune = 8.0f, .detune_motion = 16.0f, .level = 1.25f, .sub = 0.25f,
        .attack_ms = 3.0f, .decay_ms = 350.0f, .sustain = 0.72f, .fade_s = 6.0f,
        .release_ms = 55.0f,
        .cut = 2.1f, .cut_key = 0.4f, .cut_vel = 0.8f, .damp = 1.25f,
        .env_oct = 1.3f, .env_ms = 220.0f,
        .lfo_hz = 0.6f, .lfo_cut = 0.5f,
        .tone_mid = 0.3f, .shape_mid = 0.25f, .scatter = 1 },
    /* Growl bass: a vowel-like wave that opens and closes with each note over a clean sine.
     * Shape 0 leaves the sine; Motion makes it wobble. */
    [SC_SEAT_BASS] = {
        .osc = { { ROW_GROWL,   1, 1.00f, 0.0f, 0.0f, 1.6f, 4.0f },
                 { ROW_CLASSIC, 1, 0.25f, 0.0f, 0.0f, 1.0f, 2.0f } },
        .detune = 7.0f, .detune_motion = 6.0f, .level = 1.45f, .sub = 0.75f,
        .attack_ms = 1.5f, .decay_ms = 180.0f, .sustain = 0.75f, .fade_s = 4.0f,
        .release_ms = 18.0f,
        .cut = 0.8f, .cut_key = 0.5f, .cut_vel = 0.8f, .damp = 0.75f,
        .env_oct = 1.8f, .env_ms = 130.0f, .env_pos = 1.4f,
        .lfo_hz = 4.6f, .lfo_delay_s = 0.05f, .lfo_cut = 1.6f, .lfo_pos = 0.8f,
        .slide_semi = 5.0f, .slide_ms = 6.0f, .glide_ms = 28.0f,
        .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Pluck: the filter snaps shut over a tight stack, with a glassy edge an octave up. */
    [SC_SEAT_ARP] = {
        .osc = { { ROW_CLASSIC, 3, 1.00f,  0.0f, 0.0f, 1.3f, 4.0f },
                 { ROW_GLASS,   1, 0.40f, 12.0f, 0.5f, 2.0f, 3.0f } },
        .detune = 5.0f, .detune_motion = 14.0f, .level = 1.57f, .sub = 0.25f,
        .attack_ms = 1.0f, .decay_ms = 150.0f, .sustain = 0.25f, .fade_s = 0.90f,
        .release_ms = 70.0f,
        .cut = 0.8f, .cut_key = 0.5f, .cut_vel = 1.0f, .damp = 0.95f,
        .env_oct = 2.7f, .env_ms = 70.0f,
        .lfo_hz = 0.8f, .lfo_cut = 0.8f, .lfo_pos = 0.4f,
        .tone_mid = 0.1f, .shape_mid = 0.55f, .scatter = 1 },
    /* Solo lead: three saws and a square below them, singing after a moment. */
    [SC_SEAT_LEAD] = {
        .osc = { { ROW_CLASSIC, 3, 1.00f,   0.0f, 0.2f, 1.0f, 3.5f },
                 { ROW_CLASSIC, 1, 0.35f, -12.0f, 0.5f, 2.0f, 2.0f } },
        .detune = 7.0f, .detune_motion = 12.0f, .level = 1.47f, .sub = 0.30f,
        .attack_ms = 4.0f, .decay_ms = 300.0f, .sustain = 0.85f, .fade_s = 15.0f,
        .release_ms = 45.0f,
        .cut = 1.3f, .cut_key = 0.5f, .cut_vel = 1.0f, .damp = 1.0f,
        .env_oct = 0.9f, .env_attack_ms = 15.0f, .env_ms = 400.0f,
        .lfo_hz = 5.6f, .lfo_delay_s = 0.22f, .lfo_cut = 0.3f,
        .vib = 0.13f, .vib_motion = 0.45f, .glide_ms = 30.0f,
        .tone_mid = 0.3f, .shape_mid = 0.25f, .scatter = 1 },
    /* Glass pad: slow bells over soft saws; table and filter drift. */
    [SC_SEAT_SECTION] = {
        .osc = { { ROW_GLASS,   3, 1.00f, 0.0f, 0.0f, 1.7f, 3.0f },
                 { ROW_CLASSIC, 2, 0.45f, 0.0f, 0.0f, 1.0f, 3.0f } },
        .detune = 6.0f, .detune_motion = 14.0f, .level = 1.00f, .sub = 0.25f,
        .attack_ms = 70.0f, .decay_ms = 900.0f, .sustain = 0.90f, .fade_s = 20.0f,
        .release_ms = 110.0f,
        .cut = 0.8f, .cut_key = 0.4f, .cut_vel = 0.6f, .damp = 1.4f,
        .env_oct = 1.2f, .env_attack_ms = 350.0f, .env_ms = 1500.0f,
        .lfo_hz = 0.35f, .lfo_cut = 1.0f, .lfo_pos = 1.3f,
        .tone_mid = 0.3f, .shape_mid = 0.25f, .scatter = 1 }
    /* SC_SEAT_DRUMS: k_kit */
};

/* ---- Drum kit ------------------------------------------------------------------------
 *
 * A hit is a sine that drops in pitch (the sub, around the filter) and a filtered part: noise,
 * metal (five square waves at unrelated pitches), or both. Each has its own decay; the
 * filtered one may leave a quieter, slower remainder (sustain, fade_s).
 *
 * Macros are read once per hit:
 *   Tone    filter and metal pitch x0.6 at 0, x1 at 0.3, x1.5 at 1
 *   Shape   length x1.5 at 0, x1 at 0.25, x0.4 at 1
 *   Motion  sweep depth and time: as written at 0, much deeper at 1
 *   Space   length up to x1.8
 *
 * Drums are one-shots and ignore note off, except the open hat, which note off chokes.
 *
 * Clap and hand percussion are in sc_wave_perc.h. Claps, shakers and tambourines begin with the strokes of
 * sc_perc.c: the noise waits at full level under them and decays after the last.
 */
#define METAL(lvl)   .osc = { { ROW_CLASSIC, COPIES_A, lvl, 0.0f, 2.0f, 2.0f, 2.0f }, \
                              { 0, 0, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f } }
#define BODY(f, lvl, ms, semi, sweep_ms) \
    .sub_hz = f, .sub = lvl, .sub_ms = ms, .slide_semi = semi, .slide_ms = sweep_ms
#define HISS(lvl, ms, type, oct, q) \
    .noise = lvl, .decay_ms = ms, .filt = type, .cut = oct, .damp = q

enum { KIT_UNKNOWN = SC_BAND_DV_COUNT, KIT_COUNT };

static const wave_patch k_kit[KIT_COUNT] = {
    [SC_BAND_DV_KICK]      = { BODY(47.0f, 1.0f, 85.0f, 34.0f, 13.0f),
                               HISS(0.60f, 4.5f, FILT_LOW, 2.2f, 1.0f) },
    [SC_BAND_DV_SNARE]     = { BODY(188.0f, 0.68f, 34.0f, 14.0f, 7.0f),
                               HISS(0.60f, 30.0f, FILT_HIGH, 0.3f, 1.0f),
                               .sustain = 0.38f, .fade_s = 0.075f },
    [SC_BAND_DV_XSTICK]    = { BODY(1150.0f, 0.42f, 7.0f, 5.0f, 2.0f),
                               HISS(0.90f, 6.0f, FILT_BAND, 1.5f, 0.6f) },
    [SC_BAND_DV_HH_CLOSED] = { METAL(0.92f), .hz = 1430.0f,
                               HISS(0.49f, 13.0f, FILT_HIGH, 2.7f, 0.9f) },
    [SC_BAND_DV_HH_OPEN]   = { METAL(1.02f), .hz = 1430.0f,
                               HISS(0.55f, 80.0f, FILT_HIGH, 2.7f, 0.9f) },
    [SC_BAND_DV_HH_PEDAL]  = { METAL(0.60f), .hz = 1180.0f,
                               HISS(0.32f, 9.0f, FILT_HIGH, 2.3f, 1.1f) },
    [SC_BAND_DV_RIDE]      = { METAL(2.10f), .hz = 1720.0f,
                               HISS(0.22f, 20.0f, FILT_HIGH, 2.3f, 1.0f),
                               .sustain = 0.45f, .fade_s = 0.13f },
    [SC_BAND_DV_CRASH]     = { METAL(0.80f), .hz = 1290.0f,
                               HISS(0.95f, 60.0f, FILT_HIGH, 2.1f, 1.2f),
                               .sustain = 0.55f, .fade_s = 0.21f },
    [SC_BAND_DV_TOM_LOW]   = { BODY(82.0f, 1.0f, 90.0f, 11.0f, 26.0f),
                               HISS(0.45f, 7.0f, FILT_LOW, 1.2f, 1.2f) },
    [SC_BAND_DV_TOM_MID]   = { BODY(116.0f, 1.0f, 80.0f, 11.0f, 23.0f),
                               HISS(0.45f, 7.0f, FILT_LOW, 1.4f, 1.2f) },
    [SC_BAND_DV_TOM_HI]    = { BODY(164.0f, 1.0f, 70.0f, 11.0f, 20.0f),
                               HISS(0.45f, 7.0f, FILT_LOW, 1.6f, 1.2f) },
    [SC_BAND_DV_TOM_FLOOR] = { BODY(62.0f, 1.0f, 104.0f, 11.0f, 30.0f),
                               HISS(0.45f, 7.0f, FILT_LOW, 1.0f, 1.2f) },
    [KIT_UNKNOWN]          = { METAL(0.30f), .hz = 1430.0f, /* a quiet closed hat */
                               HISS(0.17f, 13.0f, FILT_HIGH, 3.0f, 0.9f) }
};

#include "sc_wave_bank.h"
#include "sc_wave_perc.h"

/* An effect sound: a one-shot that ignores note off. In a timed one `open` moves the filter. */
typedef struct wave_fx {
    sc_fx_ride ride;
    wave_patch p;
} wave_fx;

#include "sc_fx_wave.h"

static const float k_metal[COPIES_A] = { 1.0f, 1.342f, 1.527f, 1.873f, 2.411f };

/* Where the copies sit between the outermost two. */
static const float k_spread[COPIES_A + 1][COPIES_A] = {
    { 0.0f }, { 0.0f }, { -0.6f, 0.6f }, { 0.0f, -1.0f, 0.93f },
    { -0.4f, 0.35f, -1.0f, 0.95f }, { 0.0f, -1.0f, 0.95f, -0.53f, 0.47f }
};
/* Where they start in their cycle (0, 0.15, -0.17, 0.23, -0.25; 0.05, -0.12): spread enough to
 * tell them apart, close enough that a short note has its fundamental at the usual level. */
static const uint32_t k_start[COPIES] = {
    0x00000000u, 0x26666666u, 0xD47AE148u, 0x3AE147AEu, 0xC0000000u, 0x0CCCCCCDu, 0xE147AE14u
};

/* ---- Small maths ------------------------------------------------------------------- */

/* 2^x within 0.01 %, for x in -100..100 (clamped): the series of exp on the fraction, the
 * whole part straight into the exponent bits. */
static float wave_exp2(float x)
{
    if (x < -100.0f) x = -100.0f;
    if (x > 100.0f) x = 100.0f;
    const int n = (int)(x + 128.0f) - 128; /* floor */
    const float t = (x - (float)n) * 0.69314718f;
    const float y = 1.0f + t * (1.0f + t * (0.5f + t * (1.0f / 6.0f + t * (1.0f / 24.0f +
                    t * (1.0f / 120.0f)))));
    const uint32_t bits = (uint32_t)(n + 127) << 23;
    float scale;
    memcpy(&scale, &bits, sizeof scale);
    return y * scale;
}

static double pitch_hz(uint8_t pitch)
{
    static const double semitone[12] = {
        1.0, 1.0594630943592953, 1.122462048309373, 1.189207115002721,
        1.2599210498948732, 1.3348398541700344, 1.4142135623730951, 1.4983070768766815,
        1.5874010519681994, 1.681792830507429, 1.7817974362806785, 1.8877486253633868
    };
    double f = 8.175798915643707 * semitone[pitch % 12]; /* MIDI 0 */
    for (int o = 0; o < pitch / 12; ++o)
        f *= 2.0;
    return f;
}

/* Factor per tick of an exponential fall with this time constant. */
static float fall_factor(float seconds, float sr)
{
    const float x = seconds * sr * (1.0f / (float)WAVE_TICK);
    return x / (x + 1.0f);
}

/* Macros are kept as 16-bit fractions; out of range clamps, a NaN reads as 0. */
static uint16_t macro_store(float m)
{
    return m > 0.0f ? (m < 1.0f ? (uint16_t)(m * 65535.0f + 0.5f) : 65535u) : 0u;
}

static float macro_get(const wave_voice *v, int k)
{
    return (float)v->macros[k] * (1.0f / 65535.0f);
}

/* Straight lines through (0, a), (mid, b), (1, c). */
static float macro_line(float m, float mid, float a, float b, float c)
{
    return m < mid ? a + (b - a) * (m / mid) : b + (c - b) * ((m - mid) / (1.0f - mid));
}

static uint32_t phase_inc(double hz, float sr)
{
    double r = hz / (double)sr;
    if (r > 0.48) r = 0.48;
    return (uint32_t)(r * 4294967296.0);
}

/* Fades an oscillator out as its fundamental nears the top of the band. */
static float band_edge(double hz, float sr)
{
    const float r = (float)hz / sr;
    return r <= 0.36f ? 1.0f : r >= 0.46f ? 0.0f : (0.46f - r) * 10.0f;
}

static bool is_drum(const wave_voice *v)
{
    return v->role == SC_SEAT_DRUMS || SC_VOICE_IS_KIT(v->role);
}

/* A role, or an instrument id this engine has. */
static const wave_patch *patch_for(uint8_t voice)
{
    if (voice < SC_SEAT_DRUMS)
        return &k_patch[voice];
    if (SC_VOICE_IS_FX(voice))
        return &k_fx[voice - SC_VOICE_FX].p;
    if (SC_VOICE_IS_INSTRUMENT(voice) && k_bank[SC_VOICE_INDEX(voice)].tone_mid > 0.0f)
        return &k_bank[SC_VOICE_INDEX(voice)];
    return &k_patch[SC_SEAT_CHORDS];
}

static const wave_patch *kit_for(uint8_t voice, uint8_t id)
{
    if (SC_IS_PERC_VOICE(id))
        return &k_perc[sc__perc_kit(voice)][id - SC_BAND_DV_COUNT];
    if (id >= SC_BAND_DV_COUNT)
        return &k_kit[KIT_UNKNOWN];
    voice = sc__pcm_base(voice); /* no samples here: the core asks for another kit before this */
    return SC_VOICE_IS_KIT(voice)
               ? &k_kits[voice - SC_VOICE_KIT][id] : &k_kit[id];
}

/* The richest level of a table whose top harmonic does no audible harm. At 44.1 and 48 kHz
 * a harmonic may pass half the rate as long as it folds back no lower than 19.2 kHz. */
static uint8_t table_level(uint32_t inc, float bend, float sr)
{
    const float room = (sr - 19200.0f) / sr;
    const float r = (float)inc * (1.0f / 4294967296.0f) * bend;
    const float limit = room > 0.5f ? room : 0.5f;
    int k = 0;
    while (k < WT_LEVELS - 1 && (float)(WT_TOP >> k) * r > limit)
        ++k;
    return (uint8_t)k;
}

/* ---- Note setup ---------------------------------------------------------------------- */

/* Amplitude per unit of an integer sum of n copies; copies add up like noise. */
static float stack_gain(float level, int n)
{
    static const float inv_root[COPIES_A + 1] = { 0.0f, 1.0f, 0.70710678f, 0.57735027f, 0.5f,
                                                  0.44721360f };
    return level * inv_root[n] * (1.0f / (32768.0f * (float)(1 << FRAC_BITS)));
}

/* Everything that follows from pitch, velocity and macros. Pure: running it again with the
 * same values changes nothing in a sounding note. */
static void apply_note(wave_voice *v)
{
    const wave_patch *p = v->p;
    const float vel = (float)v->velocity * (1.0f / 65535.0f);
    const float cents = p->detune + p->detune_motion * macro_get(v, SC_MACRO_MOTION);
    const int key = v->pitch + v->arp;
    const double hz = pitch_hz((uint8_t)(key < 0 ? 0 : key));

    for (int o = 0; o < 2; ++o) {
        const wave_osc_def *d = &p->osc[o];
        const double osc_hz = hz * (double)wave_exp2(d->semi * (1.0f / 12.0f));
        for (int k = 0; k < d->copies; ++k) {
            /* a single B stands beside a single A, so that they beat */
            const float at = o == 1 && d->copies == 1 ? 1.0f : k_spread[d->copies][k];
            v->inc[o * COPIES_A + k] =
                phase_inc(osc_hz * (1.0 + (double)(at * cents * CENT_TO_LIN)), v->sr);
        }
        v->gain[o] = stack_gain(d->level, d->copies) * band_edge(osc_hz, v->sr);
    }
    v->sub_inc = phase_inc(hz, v->sr);
    v->level = vel * p->level;
    v->sub_level = v->level * p->sub * SINE_PEAK; /* as loud as an oscillator of that level */
    v->cut = p->cut + p->cut_key * ((float)v->pitch - 60.0f) * (1.0f / 12.0f) +
             p->cut_vel * (vel - 0.75f) +
             macro_line(macro_get(v, SC_MACRO_TONE), p->tone_mid, -2.0f, 0.0f, 2.5f);
}

static void apply_hit(wave_voice *v)
{
    const wave_patch *p = v->p;
    const float vel = (float)v->velocity * (1.0f / 65535.0f);
    const float tone = macro_line(macro_get(v, SC_MACRO_TONE), 0.3f, -0.737f, 0.0f, 0.585f);
    const float motion = macro_get(v, SC_MACRO_MOTION);
    const float length = macro_line(macro_get(v, SC_MACRO_SHAPE), 0.25f, 1.5f, 1.0f, 0.4f) *
                         (1.0f + 0.8f * macro_get(v, SC_MACRO_SPACE)) * (0.6f + 0.5f * vel);
    const double metal_hz = (double)(p->hz * wave_exp2(tone));

    for (int k = 0; k < p->osc[0].copies; ++k)
        v->inc[k] = phase_inc(metal_hz * (double)k_metal[k], v->sr);
    v->gain[0] = stack_gain(p->osc[0].level, p->osc[0].copies);
    v->sub_inc = phase_inc((double)p->sub_hz, v->sr);
    /* The velocity curve of the other kits, so accents and ghosts sit the same. */
    v->level = 0.25f * vel + 0.75f * vel * vel;
    if (SC_IS_PERC_VOICE(v->pitch))
        v->level *= k_perc_level[sc__perc_kit(v->role)][v->pitch - SC_BAND_DV_COUNT];
    v->sub_level = v->level * p->sub;
    v->cut = p->cut + tone;
    v->fall_mul = fall_factor(p->decay_ms * 0.001f * length, v->sr);
    v->slow_mul = p->fade_s > 0.0f ? fall_factor(p->fade_s * length, v->sr) : 1.0f;
    v->sub_fall_mul = fall_factor(p->sub_ms * 0.001f * length, v->sr);
    v->slide *= 1.0f + 0.6f * motion;
    v->slide_mul = fall_factor(p->slide_ms * 0.001f * (1.0f + 0.5f * motion), v->sr);
}

static void wave_voice_init(void *vs, uint32_t sample_rate)
{
    wave_voice *v = (wave_voice *)vs;
    memset(v, 0, sizeof *v);
    v->p = &k_patch[SC_SEAT_CHORDS];
    v->sr = (float)sample_rate;
    v->ended = 1;
}

static void wave_note_on(void *vs, uint8_t role, uint8_t pitch, uint16_t velocity,
                         const float macros[SC_MACROS])
{
    wave_voice *v = (wave_voice *)vs;
    const float tail = v->last_out; /* what a taken-over voice was playing */
    const bool legato = !v->ended && !v->released && v->role == role;
    const float from = (float)v->pitch - (float)pitch;
    wave_voice_init(v, (uint32_t)v->sr);
    v->declick = tail;
    v->declick_step = (tail < 0.0f ? -tail : tail) / (DECLICK_S * v->sr);
    v->last_out = tail;
    v->ended = 0;
    v->pitch = pitch;
    v->velocity = velocity;
    v->role = role; /* a role, an instrument id or a kit id */
    v->noise = 0x2545F491u;
    v->bend = 1.0f;
    v->fall = v->slow = v->sub_fall = v->env_fall = 1.0f;
    for (int i = 0; i < SC_MACROS; ++i)
        v->macros[i] = macro_store(macros[i]);

    if (is_drum(v)) {
        v->p = kit_for(v->role, pitch);
        v->attack = v->env_attack = 1.0f;
        v->slide = v->p->slide_semi;
        apply_hit(v);
    } else {
        const wave_patch *p = v->p = patch_for(v->role);
        const bool glide = legato && p->glide_ms > 0.0f;
        v->scan = 0.0f;
        v->slide = glide ? from : p->slide_semi;
        v->slide_mul = fall_factor((glide ? p->glide_ms : p->slide_ms) * 0.001f, v->sr);
        v->fall_mul = fall_factor(p->decay_ms * 0.001f, v->sr);
        v->slow_mul = p->fade_s > 0.0f ? fall_factor(p->fade_s, v->sr) : 1.0f;
        v->env_mul = fall_factor(p->env_ms * 0.001f, v->sr);
        if (SC_FX_TIMED(role))
            v->span = 2u * (uint32_t)v->sr;
        apply_note(v);
    }
    /* A cycle begins with a zero: start just after it, so the first frame already sounds. */
    v->sub_phase = PHASE_FIRST;
    for (int k = 0; k < COPIES; ++k)
        v->phase[k] = PHASE_FIRST + (v->p->scatter || is_drum(v) ? k_start[k] : 0u);
}

static void wave_note_off(void *vs)
{
    wave_voice *v = (wave_voice *)vs;
    if (SC_VOICE_IS_FX(v->role))
        return;
    if (is_drum(v)) {
        if (v->pitch != SC_BAND_DV_HH_OPEN)
            return;
        v->released = 1;
        v->slow_mul = fall_factor(0.002f, v->sr);
        return;
    }
    v->released = 1;
    const float s = v->p->release_ms * 0.001f * (1.0f + 4.0f * macro_get(v, SC_MACRO_SPACE));
    v->slow_mul = fall_factor(s < WAVE_REL_MAX ? s : WAVE_REL_MAX, v->sr);
}

static void wave_set_span(void *vs, uint32_t frames)
{
    ((wave_voice *)vs)->span = frames;
}

static void wave_set_glide(void *vs, float semis, uint32_t frames)
{
    wave_voice *v = (wave_voice *)vs;
    if (is_drum(v) || SC_VOICE_IS_FX(v->role))
        return;
    v->slide = semis;
    v->slide_mul = sc__glide_rate(semis, (float)frames / (float)WAVE_TICK);
}

static void wave_set_macro(void *vs, uint8_t macro, float value)
{
    wave_voice *v = (wave_voice *)vs;
    if (macro >= SC_MACROS || is_drum(v)) /* a drum hit keeps the macros it started with */
        return;
    const uint16_t m = macro_store(value);
    if (m == v->macros[macro])
        return;
    v->macros[macro] = m;
    apply_note(v);
}

/* Table steps away from the position's home, and on to the next tick. */
static float scan_next(wave_voice *v, float motion, float shape)
{
    static const uint8_t order[8] = { 0, 4, 2, 6, 1, 5, 3, 7 }; /* of 7: neighbours far apart */
    const wave_patch *p = v->p;
    const float t = v->scan;
    float x;
    switch (p->scan_way) {
    case SCAN_SWING:
        x = t < 0.5f ? 2.0f * t : 2.0f - 2.0f * t;
        x = x * x * (3.0f - 2.0f * x);
        break;
    case SCAN_STEPS:
        x = (float)order[(int)t & 7] * (1.0f / 7.0f);
        break;
    case SCAN_ONCE:
    default:
        x = (1.0f - t) * (1.0f - t);
        break;
    }
    const float speed = motion > 0.3f ? 1.0f + (motion - 0.3f) * (1.0f / 0.7f) : 1.0f;
    const float end = p->scan_way == SCAN_STEPS ? 8.0f : 1.0f;
    v->scan = t + speed * (1000.0f * (float)WAVE_TICK) / (p->scan_ms * v->sr);
    if (v->scan >= end)
        v->scan = p->scan_way == SCAN_ONCE ? 1.0f : v->scan - end;
    const float far = motion < 0.3f ? 0.4f + 2.0f * motion : 1.0f;
    return p->scan * x * far * (shape < p->shape_mid ? 0.5f + 0.5f * shape / p->shape_mid : 1.0f);
}

/* ---- Rendering ----------------------------------------------------------------------- */

/* Sets the ramp of one table position. A ramp never crosses a wave: it stops there and goes
 * on with the next tick, so that two waves are enough at any time. */
static void move_position(wave_voice *v, int o, float to)
{
    const int last = (int)k_row[v->p->osc[o].row].count - 1;
    float from = (float)v->base[o] + v->mix[o];
    if (!(to > 0.0f)) to = 0.0f;
    if (to > (float)last) to = (float)last;
    if (v->age == 0)
        from = to;
    const float nearest = (float)(int)(from + 0.5f);
    if (from - nearest < 1.0e-4f && nearest - from < 1.0e-4f)
        from = nearest;
    int base = (int)from;
    if (to < from) {
        if ((float)base == from) --base; /* going down from a wave exactly */
        if (to < (float)base) to = (float)base;
    } else if (to > (float)(base + 1)) {
        to = (float)(base + 1);
    }
    if (base > last - 1) base = last - 1;
    v->base[o] = (uint8_t)base;
    v->mix[o] = from - (float)base;
    v->mix_step[o] = (to - from) * (1.0f / (float)WAVE_TICK);
}

/* Filter coefficients for a cutoff in octaves above 1 kHz. */
static void move_filter(wave_voice *v, float oct)
{
    float x = 1000.0f * PI_F * wave_exp2(oct) / v->sr;
    if (!(x < 1.32f)) x = 1.32f; /* 0.42 of the rate */
    const float x2 = x * x;
    const float g = x * (945.0f - x2 * (105.0f - x2)) / (945.0f - x2 * (420.0f - 15.0f * x2));
    float to[3];
    to[0] = 1.0f / (1.0f + g * (g + v->p->damp));
    to[1] = g * to[0];
    to[2] = g * to[1];
    for (int i = 0; i < 3; ++i) {
        if (v->age == 0)
            v->c[i] = to[i];
        v->c_step[i] = (to[i] - v->c[i]) * (1.0f / (float)WAVE_TICK);
    }
}

/* The band-limited copy of its waves each oscillator reads at its pitch, `bend` included. */
static void pick_tables(wave_voice *v, float bend)
{
    for (int o = 0; o < 2; ++o) {
        uint32_t top = 0;
        for (int k = 0; k < v->p->osc[o].copies; ++k)
            if (v->inc[o * COPIES_A + k] > top)
                top = v->inc[o * COPIES_A + k];
        v->table_level[o] = table_level(top, bend, v->sr);
    }
}

static void wave_set_arp(void *vs, int8_t semi)
{
    wave_voice *v = (wave_voice *)vs;
    if (is_drum(v))
        return;
    v->arp = semi;
    apply_note(v);
    pick_tables(v, v->bend);
}

/* One tick: where pitch, level, filter and table position go in the next WAVE_TICK samples. */
static void wave_tick(wave_voice *v)
{
    const wave_patch *p = v->p;
    if (v->landing) { /* the last ramp has reached zero */
        v->ended = 1;
        return;
    }

    /* Pitch: the slide, then vibrato. */
    v->bend = 1.0f;
    if (v->slide != 0.0f) {
        v->bend = wave_exp2(v->slide * (1.0f / 12.0f));
        const float s = v->slide_mul < 0.0f ? sc__glide_next(v->slide, v->slide_mul) : v->slide * v->slide_mul;
        v->slide = s > 0.01f || s < -0.01f ? s : 0.0f;
    }
    const bool timed = SC_FX_TIMED(v->role);
    sc_fx_now now = { 0.0f, 0.0f, 1.0f, 1.0f };
    if (timed) { /* on zero at the last tick that ends within the span */
        sc__fx_at(&k_fx[v->role - SC_VOICE_FX].ride, (v->age + 1u) * WAVE_TICK,
                  v->span > WAVE_TICK ? v->span - WAVE_TICK : 0u, (uint32_t)v->sr, &now);
        v->bend = wave_exp2(now.semi * (1.0f / 12.0f));
    }
    if (v->age == 0 || v->bend != 1.0f)
        pick_tables(v, is_drum(v) ? 1.0f : v->bend);
    const float motion = macro_get(v, SC_MACRO_MOTION);
    float lfo = 0.0f;
    if (p->lfo_hz > 0.0f) {
        const float into = (float)v->age * (float)WAVE_TICK / v->sr - p->lfo_delay_s;
        if (into > 0.0f) {
            const float fade = into < 0.3f ? into * (1.0f / 0.3f) : 1.0f;
            const float x = 2.0f * v->lfo_phase - 1.0f;
            lfo = 4.0f * x * (1.0f - (x < 0.0f ? -x : x)) * fade; /* parabolic sine */
            const float lin = lfo * (p->vib + p->vib_motion * motion) * SEMI_TO_LIN;
            v->bend *= 1.0f + lin + lin * lin * 0.5f;
            v->lfo_phase += p->lfo_hz * (float)WAVE_TICK / v->sr;
            if (v->lfo_phase >= 1.0f) v->lfo_phase -= 1.0f;
        }
    }

    /* Envelopes. */
    bool striking = false; /* the strokes of a clap: nothing decays under them */
    float stroke = 1.0f;
    if (is_drum(v) && SC_IS_PERC_VOICE(v->pitch)) {
        const sc_onset *o = sc__onset(sc__onset_of(v->role, v->pitch));
        striking = v->age * WAVE_TICK < sc__onset_frames(o, (uint32_t)v->sr);
        if (striking)
            stroke = sc__onset_at(o, (v->age + 1u) * WAVE_TICK, (uint32_t)v->sr);
    }
    if (striking) {
        /* stays at the top */
    } else if (v->attack >= 1.0f) {
        v->fall *= v->fall_mul;
        if (v->fall < 1.0e-6f) v->fall = 0.0f;
    } else if (!v->released) {
        const float need = p->attack_ms * 0.001f * v->sr; /* samples from 0 to 1 */
        const float a = need > (float)WAVE_TICK ? v->attack + (float)WAVE_TICK / need : 1.0f;
        v->attack = a < 1.0f ? a : 1.0f;
    }
    const bool falling = !striking && (v->released || v->attack >= 1.0f);
    if (falling) {
        v->slow *= v->slow_mul;
        if (v->slow < 1.0e-6f) v->slow = 0.0f;
    }
    if (v->env_attack >= 1.0f) {
        v->env_fall *= v->env_mul;
        if (v->env_fall < 1.0e-6f) v->env_fall = 0.0f;
    } else {
        const float need = p->env_attack_ms * 0.001f * v->sr;
        const float a = need > (float)WAVE_TICK ? v->env_attack + (float)WAVE_TICK / need : 1.0f;
        v->env_attack = a < 1.0f ? a : 1.0f;
    }
    const float env = v->env_attack < 1.0f ? v->env_attack : v->env_fall;
    const float amp = v->attack * (p->sustain + (1.0f - p->sustain) * v->fall) * v->slow;
    float to = amp * stroke * v->level, sub_to = amp * v->sub_level;
    if (is_drum(v)) {
        v->sub_fall *= v->sub_fall_mul;
        if (v->sub_fall < 1.0e-6f) v->sub_fall = 0.0f;
        sub_to = v->sub_fall * v->sub_level;
    }
    if (timed) {
        to *= now.level * now.land;
        sub_to *= now.level * now.land;
    }
    if (falling && to < WAVE_SILENT && sub_to < WAVE_SILENT) {
        to = sub_to = 0.0f;
        v->landing = 1;
    }
    v->out_step = (to - v->out) * (1.0f / (float)WAVE_TICK);
    v->sub_step = (sub_to - v->sub_out) * (1.0f / (float)WAVE_TICK);

    /* Table position and filter. */
    const float shape = macro_get(v, SC_MACRO_SHAPE);
    const float push = p->env_pos * env + p->lfo_pos * motion * lfo;
    const float travel = p->scan_ms > 0.0f ? scan_next(v, motion, shape) : 0.0f;
    for (int o = 0; o < 2; ++o)
        if (p->osc[o].copies) {
            const wave_osc_def *d = &p->osc[o];
            const float home = is_drum(v) ? d->pos
                             : macro_line(shape, p->shape_mid, d->pos_lo, d->pos, d->pos_hi);
            /* the push has its full depth at the neutral Shape and none at 0 */
            const float depth = is_drum(v) || shape >= p->shape_mid ? 1.0f : shape / p->shape_mid;
            const float to_pos = home + push * depth;
            move_position(v, o, d->row >= ROW_LONG ? to_pos + travel : to_pos);
        }
    float oct = v->cut + p->env_oct * env + p->lfo_cut * motion * lfo;
    if (v->released && !is_drum(v))
        oct += (2.2f * macro_get(v, SC_MACRO_SPACE) - 1.2f) * (1.0f - v->slow);
    move_filter(v, timed ? oct + now.open : oct);
    v->age++;
}

/* Adds one copy to the sums of the two waves on either side of the position; hi may be NULL. */
static uint32_t add_copy(int32_t *restrict lo_sum, int32_t *restrict hi_sum, const int16_t *lo,
                         const int16_t *hi, int bits, uint32_t phase, uint32_t inc, uint32_t n)
{
    const int to_index = 32 - bits, to_frac = 32 - bits - FRAC_BITS;
    const uint32_t mask = (1u << FRAC_BITS) - 1u;
    if (!hi) {
        for (uint32_t i = 0; i < n; ++i, phase += inc) {
            const uint32_t at = phase >> to_index;
            const int32_t f = (int32_t)((phase >> to_frac) & mask);
            lo_sum[i] += lo[at] * (1 << FRAC_BITS) + (lo[at + 1] - lo[at]) * f;
        }
        return phase;
    }
    for (uint32_t i = 0; i < n; ++i, phase += inc) {
        const uint32_t at = phase >> to_index;
        const int32_t f = (int32_t)((phase >> to_frac) & mask);
        lo_sum[i] += lo[at] * (1 << FRAC_BITS) + (lo[at + 1] - lo[at]) * f;
        hi_sum[i] += hi[at] * (1 << FRAC_BITS) + (hi[at + 1] - hi[at]) * f;
    }
    return phase;
}

static uint32_t bent(uint32_t inc, float bend)
{
    const float f = (float)inc * bend;
    return f < 2.0e9f ? (uint32_t)f : 2000000000u;
}

/* Adds oscillator o to x. The sum of five copies stays below 2^30. */
static void run_osc(wave_voice *v, int o, float *x, uint32_t n)
{
    const wave_osc_def *d = &v->p->osc[o];
    const wave_row *row = &k_row[d->row];
    const int level = v->table_level[o], base = v->base[o];
    int bits = k_wt_bits[level];
    const int16_t *lo, *hi;
    if (d->row >= ROW_LONG) { /* these start at the second level */
        const int at = level > 0 ? level - 1 : 0;
        bits = k_wl_bits[at];
        lo = &k_wl[row->wave[0] + base][k_wl_offset[at]];
        hi = lo + WL_LENGTH;
    } else {
        lo = &k_wt[row->wave[base]][k_wt_offset[level]];
        hi = &k_wt[row->wave[base + 1]][k_wt_offset[level]];
    }
    const float gain = v->gain[o], step = v->mix_step[o];
    float w = v->mix[o];
    int32_t sum[WAVE_TICK] = { 0 }, sum_hi[WAVE_TICK] = { 0 };

    if (step == 0.0f && (w == 0.0f || w == 1.0f)) { /* resting on one wave */
        lo = w == 0.0f ? lo : hi;
        hi = NULL;
    }
    for (int k = o * COPIES_A; k < o * COPIES_A + d->copies; ++k) {
        const uint32_t inc = is_drum(v) || v->bend == 1.0f ? v->inc[k] : bent(v->inc[k], v->bend);
        v->phase[k] = add_copy(sum, sum_hi, lo, hi, bits, v->phase[k], inc, n);
    }
    if (!hi) {
        for (uint32_t i = 0; i < n; ++i)
            x[i] += (float)sum[i] * gain;
        return;
    }
    for (uint32_t i = 0; i < n; ++i) {
        const float a = (float)sum[i], b = (float)sum_hi[i];
        w += step;
        x[i] += (a + (b - a) * w) * gain;
    }
    v->mix[o] = w;
}

/* Renders inside one tick, n <= WAVE_TICK. */
static void wave_run(wave_voice *v, float *buf, uint32_t n)
{
    const wave_patch *p = v->p;
    float x[WAVE_TICK] = { 0.0f };
    for (int o = 0; o < 2; ++o)
        if (p->osc[o].copies)
            run_osc(v, o, x, n);
    if (p->noise > 0.0f) {
        const float gain = p->noise * (1.0f / 2147483648.0f);
        uint32_t r = v->noise;
        for (uint32_t i = 0; i < n; ++i) {
            r ^= r << 13;
            r ^= r >> 17;
            r ^= r << 5;
            x[i] += ((float)r - 2147483648.0f) * gain;
        }
        v->noise = r;
    }

    float s1 = v->s1, s2 = v->s2, c0 = v->c[0], c1 = v->c[1], c2 = v->c[2];
    const float d0 = v->c_step[0], d1 = v->c_step[1], d2 = v->c_step[2], damp = p->damp;
    float out = v->out;
    const float out_step = v->out_step;
#define FILTER(PICK)                                    \
    for (uint32_t i = 0; i < n; ++i) {                  \
        c0 += d0; c1 += d1; c2 += d2;                   \
        const float in = x[i], h = in - s2;             \
        const float band = c0 * s1 + c1 * h;            \
        const float low = s2 + c1 * s1 + c2 * h;        \
        s1 = 2.0f * band - s1;                          \
        s2 = 2.0f * low - s2;                           \
        out += out_step;                                \
        x[i] = (PICK) * out;                            \
    }
    switch (p->filt) {
    case FILT_BAND: FILTER(damp * band) break;
    case FILT_HIGH: FILTER(in - damp * band - low) break;
    case FILT_LOW:
    default:        FILTER(low) break;
    }
#undef FILTER
    v->s1 = s1;
    v->s2 = s2;
    v->c[0] = c0; v->c[1] = c1; v->c[2] = c2;
    v->out = out;

    if (p->sub > 0.0f) {
        const int16_t *sine = &k_wt[WT_SINE][k_wt_offset[WT_LEVELS - 1]];
        const int bits = k_wt_bits[WT_LEVELS - 1];
        const float unit = 1.0f / (SINE_PEAK * 32768.0f * (float)(1 << FRAC_BITS));
        const uint32_t inc = v->bend == 1.0f ? v->sub_inc : bent(v->sub_inc, v->bend);
        int32_t sum[WAVE_TICK] = { 0 };
        float a = v->sub_out;
        v->sub_phase = add_copy(sum, NULL, sine, NULL, bits, v->sub_phase, inc, n);
        for (uint32_t i = 0; i < n; ++i) {
            a += v->sub_step;
            x[i] += (float)sum[i] * unit * a;
        }
        v->sub_out = a;
    }
    for (uint32_t i = 0; i < n; ++i)
        buf[i] += x[i];
    v->last_out = x[n - 1];
}

static bool wave_render(void *vs, float *buf, uint32_t frames)
{
    wave_voice *v = (wave_voice *)vs;
    float *const start = buf;
    uint32_t left = frames;
    while (left > 0 && !v->ended) {
        if (v->left == 0) {
            wave_tick(v);
            if (v->ended) {
                v->last_out = 0.0f;
                break;
            }
            v->left = WAVE_TICK;
        }
        const uint32_t n = left < v->left ? left : v->left;
        wave_run(v, buf, n);
        v->left = (uint8_t)(v->left - n);
        buf += n;
        left -= n;
    }
    if (v->declick != 0.0f) { /* fade out what a taken-over voice was playing */
        float d = v->declick;
        const float step = v->declick_step;
        for (uint32_t i = 0; i < frames && d != 0.0f; ++i) {
            d = d > step ? d - step : d < -step ? d + step : 0.0f;
            start[i] += d;
        }
        v->declick = d;
        v->last_out += d;
    }
    return !v->ended || v->declick != 0.0f;
}

const sc_engine_api sc_wave_engine = {
    "wave",
    sizeof(wave_voice),
    4, /* measured 1.3 to 4 times a chip voice; the five-copy stack is the 4 */
    SC_CHAR_CLEAN,
    wave_voice_init,
    wave_note_on,
    wave_note_off,
    wave_set_macro,
    wave_render,
    NULL, /* set_hardware */
    wave_set_span,
    wave_set_glide,
    wave_set_arp
};
