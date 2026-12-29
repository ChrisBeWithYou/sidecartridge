/* FM engine: a 4-operator phase modulation voice in the manner of the OPN2 family.
 *
 *  - Four sine operators, 32-bit integer phases, one 2048-step sine table without
 *    interpolation. Operator 1 can modulate itself.
 *  - The eight algorithms of the chip (fm_alg). A patch per seat role picks one; see k_patch.
 *  - Per operator: linear attack, a fast decay to a sustain level, a slow decay on top of
 *    both, exponential release. Decays get shorter up the keyboard (key_rate).
 *  - Velocity scales the level like the chip engine and, per operator, the modulation depth.
 *  - Envelopes, vibrato and pitch sweep move on a tick of FM_TICK samples counted from note
 *    on; levels ramp linearly in between. Nothing depends on the block size.
 *  - Every note starts from the same state and does not read what the voice played before,
 *    except to fade it out (declick). So a loop repeats exactly even with stolen voices.
 *  - On a drums seat the pitch is a drum voice id; see "Drum kit" below.
 *  - Instruments and extra kits (sc_voices.h) are more patches of the same kind: sc_fm_bank.h.
 *  - The signature sounds, what this chip is known for, are bank patches with a line in k_more:
 *    their envelopes and feedback behave as on the chip. See "Signature sounds" below.
 *  - Effect sounds (sc_fx.h) are patches too, tuned or in Hz as in the kit: sc_fx_fm.h.
 *  - A chord on one voice (sc_arp.h): each step moves the pitch of the whole algorithm. The operators keep
 *    their phases and their envelopes run on, so nothing is struck again; what the key decides (depth, how
 *    fast it decays, the fade near the top of the band) follows, levels within one tick.
 *
 * Macros, each neutral at the seat's default patch value:
 *   Tone    modulation depth and feedback: mellow to bright
 *   Shape   decay times, on the time scale of the chip engine's Shape: higher is shorter
 *   Motion  vibrato after a short delay; tremolo on the chords patch
 *   Space   operators drift apart in pitch and the release gets longer; 0 is dry
 *
 * No libm: pitch and scaling use fm_exp2, decays use x / (x + 1). All arithmetic is plain
 * IEEE single and double, so every build gives the same samples.
 */
#include "sc_internal.h"
#include "sc_chip.h"       /* SC__CHAR_FM */
#include "sc_fm.h"
#include "sc_fm_sine.h"
#include "sc_fx.h"
#include "sc_glide.h"
#include "sc_pcm.h"
#include "sc_perc.h"
#include "band_tables.h"   /* sc_band_drum_voice: the ids a drums seat receives */

#include <string.h>

#define FM_OPS        4
#define FM_TICK       16        /* samples per envelope tick */
#define FM_SILENT     0.0007f   /* a carrier below this (-63 dB) ends */
#define FM_INDEX_MAX  4.0f      /* modulation depth limit, in cycles */
#define FM_REL_MAX_S  0.25f     /* longest release time constant */
#define LFO_HZ        5.5f
#define LFO_DELAY_S   0.22f
#define LFO_FADE_S    0.30f
#define DECLICK_S     0.002f    /* fade of what a voice was playing when it is taken over */
#define SEMI_TO_LIN   0.057762265f  /* ln 2 / 12 */
#define CENT_TO_LIN   0.00057762265f

/* Operators are numbered 0..3 and computed in that order. */
typedef enum {
    ALG_STACK = 0,  /* 0 > 1 > 2 > 3 */
    ALG_JOIN,       /* 0 and (1 > 2) both into 3 */
    ALG_PAIRS,      /* (0 > 1) + (2 > 3) */
    ALG_FAN,        /* 0 into each of 1 + 2 + 3 */
    ALG_MERGE,      /* 0 and 1 both into 2 > 3 */
    ALG_SIDE,       /* (0 > 1) and 2 both into 3 */
    ALG_SOLO,       /* (0 > 1) + 2 + 3 */
    ALG_ALL,        /* 0 + 1 + 2 + 3 */
    ALG_COUNT
} fm_alg;

static const uint8_t k_carriers[ALG_COUNT] = { /* bit per operator */
    0x8, 0x8, 0xA, 0xE, 0x8, 0x8, 0xE, 0xF
};

typedef struct fm_op_def {
    float ratio;     /* times the note's pitch; Hz on the drum kit */
    float cents;     /* fixed detune */
    float wide;      /* extra cents at Space 1 */
    float level;     /* carrier: amplitude; modulator: depth in cycles of phase */
    float vel;       /* modulator: how much of the depth follows velocity, 0..1 */
    float attack_ms;
    float decay_ms;  /* time constant of the fall from 1 to sustain */
    float sustain;   /* 0..1 */
    float fade;      /* slow decay relative to the Shape time, 0 = none */
    float release_ms;
} fm_op_def;

typedef struct fm_patch {
    uint8_t   alg;
    uint8_t   sweep_ops;   /* operators the pitch sweep moves, bit per operator */
    uint8_t   ref;         /* pitch where key scaling is neutral */
    float     feedback;    /* cycles of phase at full operator level */
    float     tone_mid;    /* Tone value with the depths as written */
    float     tone_level;  /* carrier level at Tone 1: deep modulation takes some away */
    float     key_rate;    /* decay times halve every 1 / key_rate octaves above ref */
    float     key_depth;   /* the same for modulation depth */
    float     vib;         /* semitones at Motion 0 */
    float     vib_motion;  /* semitones added at Motion 1 */
    float     trem;        /* level dip at Motion 1, 0..1 */
    float     sweep;       /* pitch starts at (1 + sweep) times the note */
    float     sweep_ms;
    fm_op_def op[FM_OPS];
} fm_patch;

enum { HIT_FM = 1, HIT_SAMPLED };

/* ---- Signature sounds ------------------------------------------------------------
 *
 * A patch with one of these plays closer to the chip:
 *  - A decay is a straight line in decibels down to the sustain level, a corner, and only then the
 *    slow decay: the knee of a plucked bass. decay_ms is the time of 8.7 dB. An attack is slow
 *    to be heard and then quick.
 *  - Feedback follows the level of operator 0, so Tone and velocity open both together. It stops at
 *    fb_max: up to about 0.4 cycles it growls on the pitch, from about 0.45 it breaks up into hiss.
 *    Running that loop at the chip's own sample rate was tried and moved this border by nothing
 *    worth its cost. */
typedef struct fm_more {
    float tone_top; /* depth and feedback at Tone 1, times what is written; 0 = no line here */
    float tone_low; /* carrier level at Tone 0, as tone_level is at 1 */
    float fb_max;   /* cycles */
} fm_more;

typedef struct fm_voice {
    const fm_patch *p;
    const fm_more *more;      /* NULL: the plain envelopes and feedback */
    float    sr;
    float    last_out;        /* last sample this voice added to the mix */
    float    declick;         /* remainder of a taken-over sound, fading to 0 */
    float    declick_step;
    union {
        struct {
            uint32_t phase[FM_OPS];
            uint32_t inc[FM_OPS]; /* phase step at the nominal pitch */
            float    out[FM_OPS]; /* operator level now, ramping by step */
            float    step[FM_OPS];
        };
        sc_pcm_voice pcm;         /* a sampled drum: is_drum is HIT_SAMPLED */
    };
    float    attack[FM_OPS];  /* 0..1 */
    float    fall[FM_OPS];    /* 1 falling toward 0: the part above sustain */
    float    slow[FM_OPS];    /* slow decay, then release */
    float    gain[FM_OPS];
    float    fall_mul[FM_OPS];
    float    slow_mul[FM_OPS];
    float    fb;              /* feedback per unit of operator 0 output */
    float    y1, y2;          /* last two outputs of operator 0 */
    float    lfo_phase;
    float    sweep;
    union {
        float    sweep_mul;
        uint32_t span;        /* a timed effect, which has no sweep: frames in all */
    };
    float    bend;            /* pitch factor for this tick */
    uint32_t age;             /* ticks since note on */
    uint16_t macros[SC_MACROS];
    uint16_t velocity;
    uint8_t  pitch;
    uint8_t  is_drum;         /* 0, or a HIT_ */
    uint8_t  left;            /* samples left in this tick */
    uint8_t  released;
    uint8_t  dead;            /* carriers that have landed on silence, bit per operator */
    uint8_t  ended;
    uint8_t  hardware;   /* this note goes through the channel's converter */
    uint8_t  fx;              /* the id of an effect sound, else 0 */
    uint8_t  onset;           /* a drum hit: sc_onset it starts with */
    int8_t   arp;             /* semitones above pitch: the step of a chord on one voice */
} fm_voice;

_Static_assert(sizeof(fm_voice) <= SC_VOICE_STATE_MAX, "FM voice state too large");

/* ---- Patches ----------------------------------------------------------------- */

static const fm_patch k_patch[SC_SEAT_ROLE_COUNT] = {
    /* Electric piano: a warm body, and a tine two octaves and more above it that rings
     * off quickly and speaks up when played hard. */
    [SC_SEAT_CHORDS] = {
        ALG_PAIRS, 0, 60, 0.04f, 0.3f, 1.22f, 0.2f, 0.5f, 0.0f, 0.10f, 0.45f, 0.0f, 1.0f, {
        { 1.0f,  0.0f,  0.0f, 0.170f, 0.7f, 1.0f,  450.0f, 0.45f, 0.6f, 60.0f },
        { 1.0f,  0.0f, -5.0f, 0.405f, 0.0f, 1.5f,  400.0f, 0.88f, 1.4f, 28.0f },
        { 14.0f, 0.0f,  0.0f, 0.130f, 0.8f, 1.0f,  130.0f, 0.12f, 0.5f, 60.0f },
        { 1.0f,  1.5f,  6.0f, 0.245f, 0.0f, 1.5f,  400.0f, 0.83f, 1.4f, 28.0f } } },
    /* Round bass: a stack that opens with a knock and settles on a nearly pure tone. */
    [SC_SEAT_BASS] = {
        ALG_STACK, 0xF, 36, 0.06f, 0.3f, 1.10f, 0.2f, 0.4f, 0.0f, 0.25f, 0.0f, 0.35f, 7.0f, {
        { 2.0f,  0.0f,  0.0f, 0.080f, 0.5f, 0.5f,   50.0f, 0.15f, 0.5f, 30.0f },
        { 1.0f,  0.0f,  6.0f, 0.110f, 0.4f, 0.5f,  120.0f, 0.40f, 0.6f, 30.0f },
        { 1.0f,  0.0f, -4.0f, 0.230f, 0.4f, 0.5f,  160.0f, 0.50f, 0.6f, 30.0f },
        { 1.0f,  0.0f,  0.0f, 0.765f, 0.0f, 1.5f,  140.0f, 0.75f, 1.2f, 18.0f } } },
    /* Pluck: glassy attack over a soft body. */
    [SC_SEAT_ARP] = {
        ALG_PAIRS, 0, 60, 0.05f, 0.1f, 1.00f, 0.2f, 0.5f, 0.0f, 0.20f, 0.0f, 0.0f, 1.0f, {
        { 3.0f,  0.0f,  0.0f, 0.230f, 0.6f, 0.5f,   60.0f, 0.10f, 0.6f, 60.0f },
        { 1.0f, -1.5f, -6.0f, 0.560f, 0.0f, 1.0f,  120.0f, 0.65f, 1.0f, 60.0f },
        { 7.0f,  0.0f,  0.0f, 0.100f, 0.7f, 0.5f,   35.0f, 0.05f, 0.6f, 60.0f },
        { 2.0f,  1.5f,  6.0f, 0.270f, 0.0f, 1.0f,   90.0f, 0.50f, 0.8f, 60.0f } } },
    /* Bright lead: self-modulated operator plus a nasal pair; vibrato without asking. */
    [SC_SEAT_LEAD] = {
        ALG_JOIN, 0, 67, 0.15f, 0.3f, 1.00f, 0.0f, 0.4f, 0.13f, 0.55f, 0.0f, 0.0f, 1.0f, {
        { 1.0f,  0.0f,  0.0f, 0.230f, 0.3f, 4.0f,  400.0f, 0.75f, 0.0f, 40.0f },
        { 3.0f,  0.0f,  5.0f, 0.080f, 0.4f, 2.0f,  120.0f, 0.40f, 0.0f, 40.0f },
        { 2.0f,  0.0f, -5.0f, 0.120f, 0.4f, 3.0f,  250.0f, 0.60f, 0.0f, 40.0f },
        { 1.0f,  0.0f,  0.0f, 0.650f, 0.0f, 4.0f,  300.0f, 0.85f, 1.5f, 35.0f } } },
    /* Soft strings: one self-modulated operator opens slowly behind three carriers that
     * beat against each other. */
    [SC_SEAT_SECTION] = {
        ALG_FAN, 0, 60, 0.10f, 0.3f, 1.40f, 0.0f, 0.6f, 0.0f, 0.25f, 0.0f, 0.0f, 1.0f, {
        { 1.0f,  0.0f,  0.0f, 0.170f, 0.3f, 180.0f, 900.0f, 0.75f, 0.0f, 150.0f },
        { 1.0f, -4.5f, -7.0f, 0.282f, 0.0f,  45.0f, 900.0f, 0.90f, 2.3f, 100.0f },
        { 1.0f,  4.5f,  7.0f, 0.282f, 0.0f,  55.0f, 900.0f, 0.90f, 2.3f, 100.0f },
        { 2.0f,  1.0f,  3.0f, 0.117f, 0.0f,  80.0f, 900.0f, 0.90f, 2.3f, 100.0f } } }
    /* SC_SEAT_DRUMS: k_kit */
};

/* ---- Drum kit ------------------------------------------------------------------
 *
 * Every hit is two operator pairs with fixed frequencies. Strong feedback turns an operator
 * into a noise source; as a modulator it spreads its carrier into a noise band. The other
 * pair is the drum's body, or a second, metallic band at an inharmonic ratio.
 *
 * Macros are read once per hit:
 *   Tone    noise and metal frequency and depth x0.6 at 0, x1 at 0.3, x1.5 at 1
 *   Shape   length x1.5 at 0, x1 at 0.25, x0.4 at 1
 *   Motion  sweep depth and time: as written at 0, much deeper at 1
 *   Space   length up to x1.8, for a roomier hit
 *
 * Drums are one-shots and ignore note off, except the open hat, which note off chokes.
 *
 * Clap and hand percussion are in sc_fm_perc.h. Claps, shakers and tambourines begin with the strokes of
 * sc_perc.c: the noise waits at full level under them and decays after the last.
 *
 * The sampled kits have no table here: kick, snare and toms come from sc_pcm.c, 8 bits and held, as
 * the chip played them on the channel it gave up for it; the rest is one of the kits below.
 */
#define N_OP(hz, level, ms) { hz, 0.0f, 0.0f, level, 0.0f, 0.0f, ms, 0.0f, 0.0f, 2.0f }
#define KIT(mask, fb, sweep, sweep_ms) \
    ALG_PAIRS, mask, 60, fb, 0.3f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, sweep, sweep_ms

enum { KIT_UNKNOWN = SC_BAND_DV_COUNT, KIT_COUNT };

static const fm_patch k_kit[KIT_COUNT] = {
    [SC_BAND_DV_KICK] = { KIT(0xC, 0.9f, 3.6f, 19.0f), {   /* beater click, sweeping thump */
        N_OP( 2300.0f, 0.60f,   5.0f),  N_OP( 1700.0f, 0.14f,   4.0f),
        N_OP(   50.0f, 0.16f,  25.0f), N_OP(   50.0f, 1.16f,  76.0f) } },
    [SC_BAND_DV_SNARE] = { KIT(0xC, 1.4f, 0.8f, 12.0f), {  /* noise crack, falling body */
        N_OP( 3700.0f, 1.20f,  90.0f), N_OP( 3100.0f, 0.58f,  42.0f),
        N_OP(  331.0f, 0.18f,  20.0f), N_OP(  185.0f, 0.70f,  32.0f) } },
    [SC_BAND_DV_XSTICK] = { KIT(0xC, 1.2f, 0.4f, 4.0f), {  /* dry woody click */
        N_OP( 5200.0f, 0.60f,   4.0f),  N_OP( 4300.0f, 0.12f,   3.0f),
        N_OP( 2417.0f, 0.22f,   7.0f),  N_OP(  860.0f, 0.42f,   9.0f) } },
    [SC_BAND_DV_HH_CLOSED] = { KIT(0x0, 1.5f, 0.0f, 1.0f), { /* tight tick */
        N_OP( 7300.0f, 0.70f,  40.0f), N_OP(11300.0f, 0.37f,  14.0f),
        N_OP( 5347.0f, 0.60f,  40.0f), N_OP( 8713.0f, 0.19f,   9.0f) } },
    [SC_BAND_DV_HH_OPEN] = { KIT(0x0, 1.5f, 0.0f, 1.0f), { /* washy, slow to close */
        N_OP( 7300.0f, 0.70f, 500.0f), N_OP(11300.0f, 0.41f,  85.0f),
        N_OP( 5347.0f, 0.60f, 300.0f), N_OP( 8713.0f, 0.21f,  65.0f) } },
    [SC_BAND_DV_HH_PEDAL] = { KIT(0x0, 1.5f, 0.0f, 1.0f), { /* darker, softer */
        N_OP( 5100.0f, 0.60f,  40.0f), N_OP( 7600.0f, 0.27f,  10.0f),
        N_OP( 3923.0f, 0.50f,  30.0f), N_OP( 6100.0f, 0.11f,   7.0f) } },
    [SC_BAND_DV_RIDE] = { KIT(0x0, 1.4f, 0.0f, 1.0f), {    /* stick tick, then a bell ring */
        N_OP( 6900.0f, 0.60f,  60.0f), N_OP(10900.0f, 0.27f,  45.0f),
        N_OP( 3571.0f, 0.45f, 200.0f), N_OP( 7919.0f, 0.19f,  95.0f) } },
    [SC_BAND_DV_CRASH] = { KIT(0x0, 1.5f, 0.0f, 1.0f), {   /* wide burst, long tail */
        N_OP( 5900.0f, 1.10f, 900.0f), N_OP( 7100.0f, 0.56f, 190.0f),
        N_OP( 4211.0f, 0.70f, 500.0f), N_OP( 9239.0f, 0.22f, 150.0f) } },
    [SC_BAND_DV_TOM_LOW] = { KIT(0xC, 0.9f, 0.9f, 38.0f), {
        N_OP( 1500.0f, 0.60f,   8.0f),  N_OP( 1100.0f, 0.11f,   7.0f),
        N_OP(  123.0f, 0.13f,  45.0f), N_OP(   82.0f, 0.98f,  87.4f) } },
    [SC_BAND_DV_TOM_MID] = { KIT(0xC, 0.9f, 0.9f, 34.0f), {
        N_OP( 1700.0f, 0.60f,   8.0f),  N_OP( 1300.0f, 0.11f,   7.0f),
        N_OP(  174.0f, 0.13f,  40.0f), N_OP(  116.0f, 0.98f,  77.3f) } },
    [SC_BAND_DV_TOM_HI] = { KIT(0xC, 0.9f, 0.9f, 30.0f), {
        N_OP( 1900.0f, 0.60f,   8.0f),  N_OP( 1500.0f, 0.11f,   7.0f),
        N_OP(  246.0f, 0.13f,  35.0f), N_OP(  164.0f, 0.98f,  68.1f) } },
    [SC_BAND_DV_TOM_FLOOR] = { KIT(0xC, 0.9f, 0.9f, 42.0f), {
        N_OP( 1300.0f, 0.60f,   8.0f),  N_OP(  950.0f, 0.11f,   7.0f),
        N_OP(   93.0f, 0.13f,  50.0f), N_OP(   62.0f, 1.01f, 101.2f) } },
    [KIT_UNKNOWN] = { KIT(0x0, 1.5f, 0.0f, 1.0f), { /* a quiet closed hat */
        N_OP( 7300.0f, 0.70f,  40.0f), N_OP(11300.0f, 0.18f,  14.0f),
        N_OP( 5347.0f, 0.60f,  40.0f), N_OP( 8713.0f, 0.09f,   9.0f) } }
};

#include "sc_fm_bank.h"
#include "sc_fm_perc.h"

/* An effect sound: a one-shot that ignores note off. In a timed one `open` moves the depth of every
 * modulator, and with the first one its feedback. */
typedef struct fm_fx {
    uint8_t    hit;    /* 1: the ratios are in Hz, as in the kit */
    sc_fx_ride ride;
    fm_more    more;
    fm_patch   p;
} fm_fx;

#include "sc_fx_fm.h"

/* A role, or an instrument id this engine has. */
static const fm_patch *patch_for(uint8_t voice)
{
    if (voice < SC_SEAT_DRUMS)
        return &k_patch[voice];
    if (SC_VOICE_IS_INSTRUMENT(voice) && k_bank[SC_VOICE_INDEX(voice)].tone_mid > 0.0f)
        return &k_bank[SC_VOICE_INDEX(voice)];
    return &k_patch[SC_SEAT_CHORDS];
}

static const fm_more *more_for(uint8_t voice)
{
    if (!SC_VOICE_IS_INSTRUMENT(voice) || k_more[SC_VOICE_INDEX(voice)].tone_top <= 0.0f)
        return NULL;
    return &k_more[SC_VOICE_INDEX(voice)];
}

static const fm_patch *kit_for(uint8_t voice, uint8_t id)
{
    if (SC_IS_PERC_VOICE(id))
        return &k_perc[sc__perc_kit(voice)][id - SC_BAND_DV_COUNT];
    if (id >= SC_BAND_DV_COUNT)
        return &k_kit[KIT_UNKNOWN];
    voice = sc__pcm_base(voice);
    return SC_VOICE_IS_KIT(voice)
               ? &k_kits[voice - SC_VOICE_KIT][id] : &k_kit[id];
}

/* ---- Small maths ---------------------------------------------------------------- */

/* 2^x within 0.02 %, by the series of exp on the fraction. x is clamped to -16..16. */
static float fm_exp2(float x)
{
    if (x < -16.0f) x = -16.0f;
    if (x > 16.0f) x = 16.0f;
    int n = (int)(x + 16.0f) - 16; /* floor */
    float t = (x - (float)n) * 0.69314718f;
    float y = 1.0f + t * (1.0f + t * (0.5f + t * (1.0f / 6.0f + t * (1.0f / 24.0f +
              t * (1.0f / 120.0f)))));
    for (; n > 0; --n) y *= 2.0f;
    for (; n < 0; ++n) y *= 0.5f;
    return y;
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
    float x = seconds * sr * (1.0f / (float)FM_TICK);
    return x / (x + 1.0f);
}

/* Macros are kept as 16-bit fractions; out of range clamps, a NaN reads as 0. */
static uint16_t macro_store(float m)
{
    return m > 0.0f ? (m < 1.0f ? (uint16_t)(m * 65535.0f + 0.5f) : 65535u) : 0u;
}

static float macro_get(const fm_voice *v, int k)
{
    return (float)v->macros[k] * (1.0f / 65535.0f);
}

/* Straight lines through (0, a), (mid, 1), (1, b). */
static float macro_scale(float m, float mid, float a, float b)
{
    return m < mid ? a + (1.0f - a) * (m / mid) : 1.0f + (b - 1.0f) * ((m - mid) / (1.0f - mid));
}

/* Fades an operator out as it nears the top of the band, where it would only alias. */
static float band_edge(float hz, float sr)
{
    float r = hz / sr;
    return r <= 0.30f ? 1.0f : r >= 0.46f ? 0.0f : (0.46f - r) * (1.0f / 0.16f);
}

static uint32_t phase_inc(double hz, float sr)
{
    double r = hz / (double)sr;
    if (r > 0.48) r = 0.48;
    return (uint32_t)(r * 4294967296.0);
}

/* ---- Note setup ------------------------------------------------------------------ */

static void set_feedback(fm_voice *v, float cycles)
{
    /* out[0] already carries the depth of operator 0; divide it back out. */
    v->fb = v->gain[0] > 1.0e-4f ? 0.5f * cycles / v->gain[0] : 0.0f;
}

/* Everything that follows from pitch, velocity and macros. Pure: running it again with the
 * same values changes nothing in a sounding note. */
static void apply_note(fm_voice *v)
{
    const fm_patch *p = v->p;
    const uint8_t carriers = k_carriers[p->alg];
    const float vel = (float)v->velocity * (1.0f / 65535.0f);
    const float tone = macro_get(v, SC_MACRO_TONE), shape = macro_get(v, SC_MACRO_SHAPE);
    const float space = macro_get(v, SC_MACRO_SPACE);
    const int key = v->pitch + v->arp;
    const float octave = ((float)key - (float)p->ref) * (1.0f / 12.0f);
    const double hz = pitch_hz((uint8_t)(key < 0 ? 0 : key));

    const float tone_top = v->more ? v->more->tone_top : 2.6f;
    const float depth = macro_scale(tone, p->tone_mid, 0.35f, tone_top) *
                        fm_exp2(octave > 0.0f ? -p->key_depth * octave : 0.0f);
    const float loud = macro_scale(tone, p->tone_mid, v->more ? v->more->tone_low : 1.0f,
                                   p->tone_level);
    const float shorter = fm_exp2(-p->key_rate * octave);
    /* The chip engine falls from full level to silence in 15 envelope steps; a time
     * constant of two thirds of that carries the same energy. */
    const float inv = 1.0f - shape;
    const float slow_s = 10.0f * (0.25f * inv * inv + 0.004f) * shorter;
    const float fast = macro_scale(shape, 0.25f, 1.5f, 0.35f) * shorter;

    for (int i = 0; i < FM_OPS; ++i) {
        const fm_op_def *d = &p->op[i];
        const double op_hz = hz * (double)d->ratio *
                             (1.0 + (double)((d->cents + d->wide * space) * CENT_TO_LIN));
        v->inc[i] = phase_inc(op_hz, v->sr);
        float g = d->level * band_edge((float)op_hz, v->sr);
        if ((carriers >> i) & 1u) {
            g *= vel * loud;
        } else {
            g *= depth * (1.0f - d->vel + d->vel * vel);
            if (g > FM_INDEX_MAX) g = FM_INDEX_MAX;
        }
        v->gain[i] = g;
        v->fall_mul[i] = fall_factor(d->decay_ms * 0.001f * fast, v->sr);
        if (!v->released)
            v->slow_mul[i] = d->fade > 0.0f ? fall_factor(slow_s * d->fade, v->sr) : 1.0f;
    }
    if (!v->more) {
        set_feedback(v, p->feedback * macro_scale(tone, p->tone_mid, 0.7f, 1.5f));
        return;
    }
    /* As on the chip, where the feedback is taken behind the level of the operator. */
    float fb = p->feedback * ((carriers & 1u) ? macro_scale(tone, p->tone_mid, 0.35f, tone_top) * vel
                                              : v->gain[0] / p->op[0].level);
    set_feedback(v, fb < v->more->fb_max ? fb : v->more->fb_max);
}

static void apply_hit(fm_voice *v)
{
    const fm_patch *p = v->p;
    const float vel = (float)v->velocity * (1.0f / 65535.0f);
    /* The chip kit's velocity curve, so accents and ghosts sit the same. */
    const float level = 0.25f * vel + 0.75f * vel * vel;
    const float tone = macro_scale(macro_get(v, SC_MACRO_TONE), 0.3f, 0.6f, 1.5f);
    const float motion = macro_get(v, SC_MACRO_MOTION);
    const float length = macro_scale(macro_get(v, SC_MACRO_SHAPE), 0.25f, 1.5f, 0.4f) *
                         (1.0f + 0.8f * macro_get(v, SC_MACRO_SPACE)) * (0.6f + 0.5f * vel);

    for (int i = 0; i < FM_OPS; ++i) {
        const fm_op_def *d = &p->op[i];
        const bool body = ((p->sweep_ops >> i) & 1u) != 0;
        v->inc[i] = phase_inc((double)d->ratio * (body ? 1.0 : (double)tone), v->sr);
        v->gain[i] = d->level * ((i & 1) ? level : tone);
        v->fall_mul[i] = fall_factor(d->decay_ms * 0.001f * length, v->sr);
        v->slow_mul[i] = 1.0f;
    }
    v->sweep *= 1.0f + 1.5f * motion;
    v->sweep_mul = fall_factor(p->sweep_ms * 0.001f * (1.0f + 0.5f * motion), v->sr);
    set_feedback(v, p->feedback);
}

static void fm_voice_init(void *vs, uint32_t sample_rate)
{
    fm_voice *v = (fm_voice *)vs;
    memset(v, 0, sizeof *v);
    v->p = &k_patch[SC_SEAT_CHORDS];
    v->sr = (float)sample_rate;
    v->ended = 1;
}

static void fm_note_on(void *vs, uint8_t role, uint8_t pitch, uint16_t velocity,
                       const float macros[SC_MACROS])
{
    fm_voice *v = (fm_voice *)vs;
    const float tail = v->last_out; /* what a taken-over voice was playing */
    fm_voice_init(v, (uint32_t)v->sr);
    v->declick = tail;
    v->declick_step = (tail < 0.0f ? -tail : tail) / (DECLICK_S * v->sr);
    v->last_out = tail;
    v->ended = 0;
    v->pitch = pitch;
    v->velocity = velocity;
    v->is_drum = role == SC_SEAT_DRUMS || SC_VOICE_IS_KIT(role);
    v->bend = 1.0f;
    for (int i = 0; i < SC_MACROS; ++i)
        v->macros[i] = macro_store(macros[i]);
    for (int i = 0; i < FM_OPS; ++i) {
        v->fall[i] = 1.0f;
        v->slow[i] = 1.0f;
    }
    if (SC_VOICE_IS_FX(role)) {
        const fm_fx *fx = &k_fx[role - SC_VOICE_FX];
        v->fx = role;
        v->p = &fx->p;
        v->more = fx->more.tone_top > 0.0f ? &fx->more : NULL;
        v->is_drum = fx->hit ? HIT_FM : 0;
        v->sweep = fx->p.sweep;
        if (fx->hit) {
            apply_hit(v);
            return;
        }
        v->sweep_mul = fall_factor(fx->p.sweep_ms * 0.001f, v->sr);
        apply_note(v);
        if (SC_FX_TIMED(role))
            v->span = 2u * (uint32_t)v->sr;
        return;
    }
    const sc_pcm_hit *hit = v->is_drum ? sc__pcm_hit(role, pitch) : NULL;
    if (hit) {
        v->is_drum = HIT_SAMPLED;
        sc__pcm_start(&v->pcm, hit, SC_PCM_HELD8, v->sr, velocity, macros);
    } else if (v->is_drum) {
        v->p = kit_for(role, pitch);
        v->sweep = v->p->sweep;
        apply_hit(v);
        if (SC_IS_PERC_VOICE(pitch)) {
            v->onset = sc__onset_of(role, pitch);
            const float level = k_perc_level[sc__perc_kit(role)][pitch - SC_BAND_DV_COUNT];
            v->gain[1] *= level;
            v->gain[3] *= level;
        }
    } else {
        v->p = patch_for(role);
        v->more = more_for(role);
        v->sweep = v->p->sweep;
        v->sweep_mul = fall_factor(v->p->sweep_ms * 0.001f, v->sr);
        apply_note(v);
    }
}

static void fm_note_off(void *vs)
{
    fm_voice *v = (fm_voice *)vs;
    if (v->fx || (v->is_drum && v->pitch != SC_BAND_DV_HH_OPEN))
        return;
    v->released = 1;
    const float longer = v->is_drum ? 1.0f : 1.0f + 4.0f * macro_get(v, SC_MACRO_SPACE);
    for (int i = 0; i < FM_OPS; ++i) {
        float s = v->p->op[i].release_ms * 0.001f * longer;
        v->slow_mul[i] = fall_factor(s < FM_REL_MAX_S ? s : FM_REL_MAX_S, v->sr);
    }
}

static void fm_set_span(void *vs, uint32_t frames)
{
    ((fm_voice *)vs)->span = frames;
}

static void fm_set_glide(void *vs, float semis, uint32_t frames)
{
    fm_voice *v = (fm_voice *)vs;
    if (v->is_drum || v->fx)
        return;
    v->sweep = semis;
    v->sweep_mul = sc__glide_rate(semis, (float)frames / (float)FM_TICK);
}

static void fm_set_arp(void *vs, int8_t semi)
{
    fm_voice *v = (fm_voice *)vs;
    if (v->is_drum)
        return;
    v->arp = semi;
    apply_note(v);
}

static void fm_set_macro(void *vs, uint8_t macro, float value)
{
    fm_voice *v = (fm_voice *)vs;
    if (macro >= SC_MACROS || v->is_drum) /* a drum hit keeps the macros it started with */
        return;
    uint16_t m = macro_store(value);
    if (m == v->macros[macro])
        return;
    v->macros[macro] = m;
    if (macro != SC_MACRO_MOTION) /* read every tick */
        apply_note(v);
}

/* ---- Rendering ------------------------------------------------------------------- */

/* One envelope tick: pitch factor and the level each operator ramps to. */
static void fm_tick(fm_voice *v)
{
    const fm_patch *p = v->p;
    const uint8_t carriers = k_carriers[p->alg];
    if (v->dead == carriers) { /* the last ramp has landed on zero */
        v->ended = 1;
        return;
    }

    float level = 1.0f;
    v->bend = 1.0f;
    if (v->sweep != 0.0f) { /* below 0: from under the note */
        const bool glides = v->sweep_mul < 0.0f; /* the sweep is in semitones then */
        v->bend = glides ? fm_exp2(v->sweep * (1.0f / 12.0f)) : 1.0f + v->sweep;
        v->sweep = glides ? sc__glide_next(v->sweep, v->sweep_mul) : v->sweep > 0.002f || v->sweep < -0.002f ? v->sweep * v->sweep_mul : 0.0f;
    }
    if (!v->is_drum) {
        const float motion = macro_get(v, SC_MACRO_MOTION);
        const float semi = p->vib + p->vib_motion * motion, trem = p->trem * motion;
        const float into = (float)v->age * (float)FM_TICK / v->sr - LFO_DELAY_S;
        if (into > 0.0f && (semi > 0.0f || trem > 0.0f)) {
            const float fade = into < LFO_FADE_S ? into * (1.0f / LFO_FADE_S) : 1.0f;
            const float x = 2.0f * v->lfo_phase - 1.0f;
            const float s = 4.0f * x * (1.0f - (x < 0.0f ? -x : x)); /* parabolic sine */
            const float lin = s * semi * fade * SEMI_TO_LIN;
            v->bend *= 1.0f + lin + lin * lin * 0.5f;
            level = 1.0f - trem * fade * (0.5f + 0.5f * s);
            v->lfo_phase += LFO_HZ * (float)FM_TICK / v->sr;
            if (v->lfo_phase >= 1.0f) v->lfo_phase -= 1.0f;
        }
    }
    v->age++;
    bool striking = false; /* the strokes of a clap: nothing decays under them */
    if (v->onset) {
        const sc_onset *o = sc__onset(v->onset);
        striking = (v->age - 1u) * FM_TICK < sc__onset_frames(o, (uint32_t)v->sr);
        if (striking)
            level = sc__onset_at(o, v->age * FM_TICK, (uint32_t)v->sr);
    }
    const bool timed = SC_FX_TIMED(v->fx);
    float deep = 1.0f;
    if (timed) { /* on zero at the last tick that ends within the span */
        sc_fx_now now;
        const uint32_t span = v->span > FM_TICK ? v->span - FM_TICK : 0u;
        sc__fx_at(&k_fx[v->fx - SC_VOICE_FX].ride, v->age * FM_TICK, span, (uint32_t)v->sr, &now);
        v->bend *= sc__fx_exp2(now.semi * (1.0f / 12.0f));
        deep = sc__fx_exp2(now.open);
        level = now.level * now.land;
        if (now.land <= 0.0f)
            v->dead = carriers;
    }

    for (int i = 0; i < FM_OPS; ++i) {
        const fm_op_def *d = &p->op[i];
        float a = v->attack[i];
        if (a >= 1.0f && v->more) { /* a straight line in dB, down to the corner */
            v->fall[i] *= v->fall_mul[i];
            if (v->fall[i] < d->sustain) v->fall[i] = d->sustain;
            if (v->fall[i] < 1.0e-6f) v->fall[i] = 0.0f;
        } else if (a >= 1.0f) {
            v->fall[i] *= striking ? 1.0f : v->fall_mul[i];
            if (v->fall[i] < 1.0e-6f) v->fall[i] = 0.0f;
        } else if (!v->released) {
            const float need = d->attack_ms * 0.001f * v->sr; /* samples from 0 to 1 */
            a = need > (float)FM_TICK ? a + (float)FM_TICK / need : 1.0f;
            v->attack[i] = a < 1.0f ? a : 1.0f;
        }
        if (v->released || (a >= 1.0f && (!v->more || v->fall[i] <= d->sustain))) {
            v->slow[i] *= v->slow_mul[i];
            if (v->slow[i] < 1.0e-6f) v->slow[i] = 0.0f;
        }
        float to = v->more ? v->attack[i] * v->attack[i] * v->fall[i] * v->slow[i] * v->gain[i]
                           : v->attack[i] * (d->sustain + (1.0f - d->sustain) * v->fall[i]) *
                             v->slow[i] * v->gain[i];
        if ((carriers >> i) & 1u) {
            if (to < FM_SILENT && (v->released || a >= 1.0f))
                v->dead |= (uint8_t)(1u << i);
            to = (v->dead >> i) & 1u ? 0.0f : to * level;
        } else if (timed) {
            to *= deep;
        }
        v->step[i] = (to - v->out[i]) * (1.0f / (float)FM_TICK);
    }
}

/* Phase offset of a modulation of x cycles. |x| stays below 128 by the depth limits. */
static inline uint32_t pm(float x)
{
    return (uint32_t)(int32_t)(x * 16777216.0f) << 8;
}

static inline float sine(uint32_t phase)
{
    return k_fm_sine[phase >> (32 - FM_SINE_BITS)];
}

/* Renders inside one tick. State lives in locals for the loop, as in the chip engine:
 * through the pointer every store to buf would force a reload. */
static void fm_run(fm_voice *v, float *buf, uint32_t frames)
{
    uint32_t p0 = v->phase[0], p1 = v->phase[1], p2 = v->phase[2], p3 = v->phase[3];
    uint32_t inc[FM_OPS];
    float a0 = v->out[0], a1 = v->out[1], a2 = v->out[2], a3 = v->out[3];
    const float s0 = v->step[0], s1 = v->step[1], s2 = v->step[2], s3 = v->step[3];
    const float fb = v->fb;
    float y1 = v->y1, y2 = v->y2, last = v->last_out;

    for (int i = 0; i < FM_OPS; ++i) {
        inc[i] = v->inc[i];
        const bool moves = !v->is_drum || ((v->p->sweep_ops >> i) & 1u) != 0;
        if (moves && v->bend != 1.0f) {
            float f = (float)inc[i] * v->bend;
            inc[i] = f < 2.0e9f ? (uint32_t)f : 2000000000u;
        }
    }
    const uint32_t i0 = inc[0], i1 = inc[1], i2 = inc[2], i3 = inc[3];

/* x0 is operator 0; EXPR computes the rest of the algorithm. */
#define FM_LOOP(EXPR)                                                            \
    for (uint32_t i = 0; i < frames; ++i) {                                      \
        a0 += s0; a1 += s1; a2 += s2; a3 += s3;                                  \
        const float x0 = sine(p0 + pm((y1 + y2) * fb)) * a0;                     \
        y2 = y1;                                                                 \
        y1 = x0;                                                                 \
        last = (EXPR);                                                           \
        buf[i] += last;                                                          \
        p0 += i0; p1 += i1; p2 += i2; p3 += i3;                                  \
    }

    switch (v->p->alg) {
    case ALG_STACK:
        FM_LOOP(sine(p3 + pm(sine(p2 + pm(sine(p1 + pm(x0)) * a1)) * a2)) * a3)
        break;
    case ALG_JOIN:
        FM_LOOP(sine(p3 + pm(x0 + sine(p2 + pm(sine(p1) * a1)) * a2)) * a3)
        break;
    case ALG_FAN:
        FM_LOOP(sine(p1 + pm(x0)) * a1 + sine(p2 + pm(x0)) * a2 + sine(p3 + pm(x0)) * a3)
        break;
    case ALG_MERGE:
        FM_LOOP(sine(p3 + pm(sine(p2 + pm(x0 + sine(p1) * a1)) * a2)) * a3)
        break;
    case ALG_SIDE:
        FM_LOOP(sine(p3 + pm(sine(p1 + pm(x0)) * a1 + sine(p2) * a2)) * a3)
        break;
    case ALG_SOLO:
        FM_LOOP(sine(p1 + pm(x0)) * a1 + sine(p2) * a2 + sine(p3) * a3)
        break;
    case ALG_ALL:
        FM_LOOP(x0 + sine(p1) * a1 + sine(p2) * a2 + sine(p3) * a3)
        break;
    case ALG_PAIRS:
    default:
        FM_LOOP(sine(p1 + pm(x0)) * a1 + sine(p3 + pm(sine(p2) * a2)) * a3)
        break;
    }
#undef FM_LOOP

    v->phase[0] = p0; v->phase[1] = p1; v->phase[2] = p2; v->phase[3] = p3;
    v->out[0] = a0; v->out[1] = a1; v->out[2] = a2; v->out[3] = a3;
    v->y1 = y1;
    v->y2 = y2;
    v->last_out = last;
}

static bool fm_render(void *vs, float *buf, uint32_t frames)
{
    fm_voice *v = (fm_voice *)vs;
    float *const start = buf;
    uint32_t left = frames;
    if (v->is_drum == HIT_SAMPLED && !v->ended) {
        v->ended = !sc__pcm_render(&v->pcm, buf, frames, &v->last_out);
        left = 0;
    }
    while (left > 0 && !v->ended) {
        if (v->left == 0) {
            fm_tick(v);
            if (v->ended) {
                v->last_out = 0.0f;
                break;
            }
            v->left = FM_TICK;
        }
        const uint32_t n = left < v->left ? left : v->left;
        fm_run(v, buf, n);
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

/* ---- Hardware mode: the converter of a channel ---------------------------------------
 *
 * The YM2612 turns each channel into 9 bits by itself and is wrong around zero: a value above comes out
 * four steps too high, one below three too low. A loud note hides it. A tail does not fade, it ends as a
 * small buzzing square. Every voice goes through it, a drum hit too, whether it is made of operators or
 * is a sample: a sample took the place of a channel there. What a taken-over voice still played is
 * added before it, as it was. A channel that is silent is silent. */
#define DAC_STEPS 256.0f

static bool fm_out(void *vs, float *buf, uint32_t frames)
{
    if (!((fm_voice *)vs)->hardware)
        return fm_render(vs, buf, frames);
    bool more;
    do {
        float x[SC_CHUNK];
        const uint32_t n = frames < SC_CHUNK ? frames : SC_CHUNK;
        memset(x, 0, sizeof x);
        more = fm_render(vs, x, n);
        for (uint32_t i = 0; i < n; ++i) {
            if (x[i] == 0.0f)
                continue;
            const float at = x[i] * DAC_STEPS;
            const float in = at > 255.0f ? 255.0f : at < -256.0f ? -256.0f : at; /* it clips there */
            int32_t c = (int32_t)in;
            c -= (float)c > in; /* down, also below zero */
            buf[i] += (float)(c < 0 ? c - 3 : c + 4) * (1.0f / DAC_STEPS);
        }
        buf += n;
        frames -= n;
    } while (more && frames > 0);
    return more;
}

static void fm_set_hardware(void *vs, bool on)
{
    ((fm_voice *)vs)->hardware = on ? 1u : 0u;
}

const sc_engine_api sc_fm_engine = {
    "fm",
    sizeof(fm_voice),
    2, /* measured 1.2 to 1.9 times a chip voice */
    SC__CHAR_FM,
    fm_voice_init,
    fm_note_on,
    fm_note_off,
    fm_set_macro,
    fm_out,
    fm_set_hardware,
    fm_set_span,
    fm_set_glide,
    fm_set_arp
};

/* ---- Native character: the converter and the filter behind it ------------------------
 *
 * DC blocker, rounding to a coarse step, then a gentle one-pole low-pass that takes the
 * edge off both. The step is relative to one full-level voice, so chords hide it and long
 * tails show a little grain. */
#define DC_CUTOFF_HZ  10.0f
#define LP_CUTOFF_HZ  12000.0f
#define BOARD_HZ      3400.0f   /* hardware mode */
#define BOARD_GAIN    0.98f
#define OUT_STEPS     1024.0f   /* steps per unit of amplitude: 11 bits over -1..1 */

typedef struct fm_char {
    float dc_pole;
    float lp;          /* low-pass coefficient */
    float x1, y1;      /* DC blocker */
    float z;           /* low-pass */
    /* hardware mode */
    float in, lp_board;
    uint8_t hardware;
} fm_char;

_Static_assert(sizeof(fm_char) <= SC_CHAR_STATE_MAX, "FM character state too large");

static void fm_char_init(void *cs, uint32_t sample_rate)
{
    fm_char *c = (fm_char *)cs;
    const float w = 6.2831853f * LP_CUTOFF_HZ / (float)sample_rate;
    memset(c, 0, sizeof *c);
    c->dc_pole = 1.0f - 6.2831853f * DC_CUTOFF_HZ / (float)sample_rate;
    c->lp = w / (w + 1.0f);
    c->lp_board = sc__hardware_pole(BOARD_HZ, sample_rate);
}

/* Hardware mode: the voices have been through the converter, so nothing is rounded here. What is left is
 * the board behind the chip, one pole that takes the top off everything. BOARD_GAIN evens
 * out the loudness. */
static void fm_char_board(fm_char *c, float *buf, uint32_t frames)
{
    const float pole = c->dc_pole, lp = c->lp_board;
    float x1 = c->x1, y1 = c->y1, z = c->z;
    for (uint32_t i = 0; i < frames; ++i) {
        const float x = buf[i] * BOARD_GAIN;
        c->in = buf[i];
        y1 = x - x1 + pole * y1;
        x1 = x;
        z += lp * (y1 - z);
        buf[i] = z;
    }
    c->x1 = x1;
    c->y1 = y1;
    c->z = z;
}

/* The filters keep what they hold; the last input is put on the new scale, so nothing jumps. */
static void fm_char_set_hardware(void *cs, bool on)
{
    fm_char *c = (fm_char *)cs;
    if (on == (c->hardware != 0))
        return;
    c->hardware = on ? 1u : 0u;
    if (on)
        c->in = c->x1;
    c->x1 = on ? c->in * BOARD_GAIN : c->in;
}

static void fm_char_process(void *cs, float *buf, uint32_t frames)
{
    fm_char *c = (fm_char *)cs;
    if (c->hardware) {
        fm_char_board(c, buf, frames);
        return;
    }
    const float pole = c->dc_pole, lp = c->lp;
    float x1 = c->x1, y1 = c->y1, z = c->z;
    for (uint32_t i = 0; i < frames; ++i) {
        const float x = buf[i];
        y1 = x - x1 + pole * y1;
        x1 = x;
        const float q = y1 * OUT_STEPS;
        const float r = (float)(int32_t)(q >= 0.0f ? q + 0.5f : q - 0.5f) * (1.0f / OUT_STEPS);
        z += lp * (r - z);
        buf[i] = z;
    }
    c->x1 = x1;
    c->y1 = y1;
    c->z = z;
}

const sc_character_api sc_fm_character = {
    "fm native",
    sizeof(fm_char),
    fm_char_init,
    fm_char_process,
    fm_char_set_hardware
};
