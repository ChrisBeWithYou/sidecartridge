/* Two-operator FM engine: the voice of the OPL family (YM3812, YMF262).
 *
 *   operator 0 (feeds back on itself) -> bends the phase of operator 1 -> out      a pair
 *
 * Half the operators of the 16-bit FM chip and none of its polish, but its operators need not be sines:
 * there are eight waves, all cut out of one (sc_opl_waves.h). A half wave is an organ, a square a clarinet
 * and a spike a saw, before anything has been modulated. That, and a plain way of counting, is the sound:
 *
 *  - Whole numbers, and no multiplication. A wave is kept as a level in 256ths of a halving, the envelope
 *    is added to it, and a table of powers makes 13 bits of the sum. Low levels are coarse, so a tail
 *    has grain in it.
 *  - 1024 steps to a cycle, read without interpolation.
 *  - Envelopes are straight lines in decibels with corners between them. An attack is slow to be heard and
 *    then quick.
 *  - A pair is modulated (PAIR_FM) or adds its two operators up (PAIR_ADD).
 *  - One noise for the whole chip, a shift register, and three ways to play it: PAIR_SNARE, PAIR_HAT and
 *    PAIR_CYM put a phase together out of bits of the two operators' phases and the noise, as the chip's
 *    rhythm mode did. So its hats and snares have a pitch somewhere in them.
 *
 * Liberties. A note has up to two pairs, where most tunes gave it one: the later chip had channels to spare
 * and drivers laid two of them side by side. Levels and times are not held to the chip's own steps outside
 * hardware mode. Its fixed vibrato and tremolo are here as Motion, with their rates. The noise starts
 * anew with every note. Half waves lean to one side of zero, and by how much moves with what bends them: they
 * are set upright, and a low cut far under the note takes the rest, or every chord would push the speaker.
 *
 * Modulation moves on a tick of OPL_TICK frames counted from note on; levels ramp in between. Every note
 * starts from the same state; one that takes over a sounding voice fades that out.
 *
 * Macros, each neutral at the home value (Tone 0.3, Shape 0.25, Motion and Space 0):
 *   Tone    modulation depth and feedback; of a pair that adds up, how much of operator 0 there is
 *   Shape   decay times, long to short
 *   Motion  vibrato after a short delay, and tremolo where the patch has it
 *   Space   the pairs drift apart in pitch and the release gets longer
 * On drums they are those of the FM kit: brighter, shorter, deeper falls, longer.
 */
#include "sc_opl.h"
#include "sc_internal.h"
#include "sc_chip.h" /* SC__CHAR_OPL */
#include "sc_fx.h"
#include "sc_glide.h"
#include "sc_hardware.h"
#include "sc_opl_waves.h"
#include "sc_pcm.h"
#include "sc_perc.h"
#include "band_tables.h" /* sc_band_drum_voice: the ids a drums seat receives */

#include <string.h>

#define PAIRS        2
#define OPS          (2 * PAIRS)
#define OPL_TICK     16
#define OCTAVE       256.0f      /* of level: a halving */
#define NEPER        369.3298f   /* 8.7 dB, what falls in one time constant */
#define SHUT         4096.0f     /* 96 dB down: closed */
#define OVER         2944.0f     /* a carrier below this has ended */
#define POINT        12          /* bits of fraction in a running level */
#define TOP          2.0f        /* amplitude of a carrier at full level */
#define UNIT         (TOP / 4084.0f)
#define DEEPEST      4.0f        /* cycles of phase from a modulator at full level */
#define REL_MAX_S    0.25f       /* longest release time constant */
#define VIB_TENTHS   61u         /* Hz * 10: the chip's own rates */
#define TREM_TENTHS  37u
#define LFO_DELAY_S  0.22f
#define LFO_FADE_S   0.30f
#define DECLICK_S    0.002f
#define CUT_NOTE     0.2f        /* the low cut, times the note */
#define CUT_MOST_HZ  60.0f
#define CUT_DRUM_HZ  12.0f
#define CENT         (1.0f / 1200.0f)

typedef enum { W_SINE = 0, W_HALF, W_ABS, W_QUARTER, W_TWICE, W_HUMPS, W_SQUARE, W_SPIKE } opl_wave;
typedef enum { PAIR_NONE = 0, PAIR_FM, PAIR_ADD, PAIR_SNARE, PAIR_HAT, PAIR_CYM } opl_way;

typedef struct opl_op {
    uint8_t wave;
    float ratio;      /* times the note's pitch; Hz of a drum. A wave that is both halves up sounds an octave
                       * higher than it runs, so those are at 0.5 */
    float cents;
    float wide;       /* extra cents at Space 1 */
    float level;      /* what is heard: amplitude; a modulator: depth in cycles of phase */
    float vel;        /* modulator: how much of the depth follows velocity, 0..1 */
    float attack_ms;
    float decay_ms;   /* for 8.7 dB, down to sustain */
    float sustain;    /* 0..1 */
    float fade;       /* the slow decay after it, relative to the Shape time; 0 = held */
    float release_ms; /* for 8.7 dB */
} opl_op;

typedef struct opl_patch {
    uint8_t way[PAIRS];
    uint8_t sweep_ops;     /* operators the pitch sweep moves, bit per operator */
    uint8_t ref;           /* pitch where key scaling is neutral; 0: no such patch */
    float   feedback[PAIRS]; /* cycles of phase at the operator's full level */
    float   tone_top;      /* depth at Tone 1, times what is written */
    float   tone_level;    /* level at Tone 1: deep modulation takes some away */
    float   key_rate;      /* decay times halve every 1 / key_rate octaves above ref */
    float   key_depth;     /* the same for depth */
    float   vib, vib_motion; /* semitones at Motion 0; added at 1 */
    float   trem;          /* level dip at Motion 1, 0..1 */
    float   sweep;         /* pitch starts at (1 + sweep) times the note */
    float   sweep_ms;
    opl_op  op[OPS];
} opl_patch;

#define NO_OP { 0, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f }

/* ---- Patches ------------------------------------------------------------------- */

static const opl_patch k_patch[SC_SEAT_ROLE_COUNT] = {
    /* A piano of wire: a half wave for the string, and a short bright one beside it. */
    [SC_SEAT_CHORDS] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.08f, 0.0f }, 2.4f, 1.0f, 0.3f, 0.5f, 0.0f, 0.10f, 0.35f, 0.0f, 1.0f, {
        { W_SINE, 1.0f,  0.0f,  0.0f, 0.200f, 0.7f, 0.5f, 420.0f, 0.35f, 0.7f, 60.0f },
        { W_SINE, 1.0f, -1.5f, -5.0f, 0.531f, 0.0f, 1.0f, 420.0f, 0.60f, 1.2f, 30.0f },
        { W_HALF, 3.0f,  0.0f,  0.0f, 0.130f, 0.8f, 0.5f,  90.0f, 0.15f, 0.6f, 60.0f },
        { W_HALF, 1.0f,  1.5f,  6.0f, 0.328f, 0.0f, 1.0f, 300.0f, 0.45f, 1.1f, 30.0f } } },
    /* Buzz bass: a half wave bent hard at the front. */
    [SC_SEAT_BASS] = {
        { PAIR_FM, PAIR_NONE }, 0x3, 36, { 0.18f, 0.0f }, 2.2f, 1.0f, 0.2f, 0.4f, 0.0f, 0.12f, 0.0f, 0.10f, 5.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.380f, 0.6f, 0.5f, 110.0f, 0.30f, 1.2f, 20.0f },
        { W_HALF, 1.0f, 0.0f, 0.0f, 1.589f, 0.0f, 1.0f, 320.0f, 0.62f, 1.4f, 16.0f }, NO_OP, NO_OP } },
    /* Tin pluck: a string and its octave, damped quickly. */
    [SC_SEAT_ARP] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.10f, 0.0f }, 2.4f, 1.0f, 0.4f, 0.6f, 0.0f, 0.15f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 2.0f,  0.0f,  0.0f, 0.260f, 0.6f, 0.5f,  90.0f, 0.15f, 0.5f, 50.0f },
        { W_SINE, 1.0f, -2.0f, -4.0f, 0.659f, 0.0f, 0.5f, 220.0f, 0.35f, 0.6f, 40.0f },
        { W_ABS,  3.0f,  0.0f,  0.0f, 0.120f, 0.7f, 0.5f,  40.0f, 0.05f, 0.4f, 50.0f },
        { W_SINE, 2.0f,  2.0f,  4.0f, 0.315f, 0.0f, 0.5f, 140.0f, 0.25f, 0.5f, 40.0f } } },
    /* Reed lead: a square with a nose. */
    [SC_SEAT_LEAD] = {
        { PAIR_FM, PAIR_NONE }, 0, 67, { 0.10f, 0.0f }, 2.4f, 0.9f, 0.0f, 0.6f, 0.08f, 0.40f, 0.0f, 0.0f, 1.0f, {
        { W_SINE,   2.0f, 0.0f, 0.0f, 0.240f, 0.4f, 12.0f, 300.0f, 0.75f, 0.0f, 34.0f },
        { W_SINE,   1.0f, 0.0f, 0.0f, 0.455f, 0.0f,  8.0f, 300.0f, 0.85f, 3.0f, 28.0f }, NO_OP, NO_OP } },
    /* Thin strings: two saws that beat, each made by a sine feeding on itself. */
    [SC_SEAT_SECTION] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.10f, 0.12f }, 2.2f, 0.95f, 0.0f, 0.6f, 0.0f, 0.18f, 0.25f, 0.0f, 1.0f, {
        { W_SINE, 1.0f,  0.0f,  0.0f, 0.240f, 0.3f, 110.0f, 900.0f, 0.75f, 0.0f, 120.0f },
        { W_SINE, 1.0f, -4.5f, -7.0f, 0.311f, 0.0f,  80.0f, 900.0f, 0.90f, 2.3f,  85.0f },
        { W_SINE, 1.0f,  0.0f,  0.0f, 0.260f, 0.3f, 140.0f, 900.0f, 0.75f, 0.0f, 120.0f },
        { W_SINE, 1.0f,  4.5f,  7.0f, 0.311f, 0.0f, 100.0f, 900.0f, 0.90f, 2.3f,  85.0f } } }
    /* SC_SEAT_DRUMS: k_kit */
};

/* ---- Drum kit ------------------------------------------------------------------
 *
 * A hit is two pairs in Hz. Of the pairs that play the noise (the last three ways) operator 1 has the
 * level, and both lend their phase. Macros are read once per hit, as in the FM kit:
 *   Tone    x0.6 at 0, x1 at 0.3, x1.5 at 1: pitch and depth of all but the body
 *   Shape   length x1.5 at 0, x1 at 0.25, x0.4 at 1
 *   Motion  a deeper and longer fall
 *   Space   length up to x1.8
 * One-shots that ignore note off, except the open hat. The strokes of claps and shakers are in sc_perc.c.
 *
 * The sampled kits have no table here: the cards these chips sat on had one more way out, 8 bits wide,
 * and that is how sc_pcm.c plays them. */
#define HIT(wave, hz, level, ms) { wave, hz, 0.0f, 0.0f, level, 0.0f, 0.0f, ms, 0.0f, 0.0f, 2.0f }
#define KIT(way0, way1, mask, fb0, fb1, sweep, sweep_ms) \
    { way0, way1 }, mask, 60, { fb0, fb1 }, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, sweep, sweep_ms

enum { KIT_UNKNOWN = SC_BAND_DV_COUNT, KIT_COUNT };
enum { HIT_OPS = 1, HIT_SAMPLED };

#include "sc_opl_kits.h"
#include "sc_opl_bank.h"

/* An effect sound: a one-shot that ignores note off. In a timed one `open` moves the depth. */
typedef struct opl_fx {
    uint8_t    hit;    /* 1: in Hz, as in the kit */
    sc_fx_ride ride;
    opl_patch  p;
} opl_fx;

#include "sc_fx_opl.h"

/* ---- Voice --------------------------------------------------------------------- */

typedef struct opl_voice {
    const opl_patch *p;
    float    sr;
    float    last_out;
    float    declick, declick_step;
    union {
        struct {
            uint32_t phase[OPS];
            uint32_t inc[OPS];    /* phase step at the nominal pitch */
            int32_t  at[OPS];     /* level now, 256 << POINT to a halving below the top */
            int32_t  step[OPS];
            int32_t  y1[PAIRS], y2[PAIRS]; /* last two outputs of an operator that feeds back */
            int32_t  fb[PAIRS];   /* 65536ths of a phase step per unit of their sum */
        };
        sc_pcm_voice pcm;         /* is_drum is HIT_SAMPLED */
    };
    float    cut, x1, slow_y; /* the low cut */
    float    base[OPS];       /* what pitch, velocity and Tone make of the written level, as a level */
    float    env[OPS];        /* 0 open .. SHUT, before the slow decay */
    float    slow[OPS];       /* slow decay, then release */
    float    fall[OPS];       /* a tick */
    float    slow_fall[OPS];
    float    rise[OPS];       /* what an attack leaves of env after a tick, as a factor; 0 at once */
    float    sweep, sweep_mul;
    uint32_t span;            /* of a timed effect, frames in all */
    float    bend;            /* pitch factor for this tick */
    uint32_t age;             /* ticks since note on */
    uint32_t noise;           /* the shift register */
    float    macros[SC_MACROS];
    uint16_t velocity;
    uint8_t  pitch;
    uint8_t  is_drum;         /* 0, or a HIT_ */
    uint8_t  left;            /* frames left in this tick */
    uint8_t  released, ended;
    uint8_t  open;            /* operators whose attack is over, bit per operator */
    uint8_t  dead;            /* and those that have ended */
    uint8_t  closing;         /* all that is heard has: this tick is the last, and what the low cut holds goes with it */
    uint8_t  hardware;
    uint8_t  fx;
    uint8_t  onset;
    int8_t   arp;
} opl_voice;

_Static_assert(sizeof(opl_voice) <= SC_VOICE_STATE_MAX, "voice state too large");

static const opl_patch *patch_for(uint8_t voice)
{
    if (voice < SC_SEAT_DRUMS)
        return &k_patch[voice];
    if (SC_VOICE_IS_INSTRUMENT(voice) && k_bank[SC_VOICE_INDEX(voice)].ref)
        return &k_bank[SC_VOICE_INDEX(voice)];
    return &k_patch[SC_SEAT_CHORDS];
}

static const opl_patch *kit_for(uint8_t voice, uint8_t id)
{
    if (SC_IS_PERC_VOICE(id))
        return &k_perc[sc__perc_kit(voice)][id - SC_BAND_DV_COUNT];
    if (id >= SC_BAND_DV_COUNT)
        return &k_kit[KIT_UNKNOWN];
    voice = sc__pcm_base(voice);
    return SC_VOICE_IS_KIT(voice) ? &k_kits[voice - SC_VOICE_KIT][id] : &k_kit[id];
}

/* Operators that are heard, bit per operator. */
static uint8_t carriers_of(const opl_patch *p)
{
    uint8_t c = 0;
    for (int k = 0; k < PAIRS; ++k)
        if (p->way[k] != PAIR_NONE)
            c |= (uint8_t)((p->way[k] == PAIR_ADD ? 3u : 2u) << (2 * k));
    return c;
}

/* ---- Small maths ---------------------------------------------------------------- */

static float unit(float m) { return m > 0.0f ? (m < 1.0f ? m : 1.0f) : 0.0f; } /* a NaN reads as 0 */

/* How far x lies below 1, in 256ths of a halving; SHUT for next to nothing. Plain arithmetic, so that every
 * build gets the same: the logarithm of the fraction by its series, good to a hundredth of a step. */
static float below(float x)
{
    if (!(x > 1.0f / 65536.0f))
        return SHUT;
    uint32_t bits;
    memcpy(&bits, &x, sizeof bits);
    int e = (int)(bits >> 23) - 127;
    bits = (bits & 0x7FFFFFu) | 0x3F800000u;
    float m;
    memcpy(&m, &bits, sizeof m);
    if (m > 1.4142135f) {
        m *= 0.5f;
        ++e;
    }
    const float t = (m - 1.0f) / (m + 1.0f), t2 = t * t;
    return -OCTAVE * ((float)e + 2.8853901f * t * (1.0f + t2 * (1.0f / 3.0f + t2 * (0.2f + t2 * (1.0f / 7.0f)))));
}

static double pitch_hz(int pitch)
{
    static const double semitone[12] = {
        1.0, 1.0594630943592953, 1.122462048309373, 1.189207115002721,
        1.2599210498948732, 1.3348398541700344, 1.4142135623730951, 1.4983070768766815,
        1.5874010519681994, 1.681792830507429, 1.7817974362806785, 1.8877486253633868
    };
    pitch = pitch < 0 ? 0 : pitch;
    double f = 8.175798915643707 * semitone[pitch % 12]; /* MIDI 0 */
    for (int o = 0; o < pitch / 12; ++o)
        f *= 2.0;
    return f;
}

/* Straight lines through (0, a), (mid, 1), (1, b). */
static float macro_scale(float m, float mid, float a, float b)
{
    return m < mid ? a + (1.0f - a) * (m / mid) : 1.0f + (b - 1.0f) * ((m - mid) / (1.0f - mid));
}

/* Fades an operator out as it nears the top of the band, where it would only alias. */
static float band_edge(float hz, float sr)
{
    const float r = hz / sr;
    return r <= 0.30f ? 1.0f : r >= 0.46f ? 0.0f : (0.46f - r) * (1.0f / 0.16f);
}

static uint32_t phase_inc(double hz, float sr)
{
    double r = hz / (double)sr;
    if (r > 0.48) r = 0.48;
    return (uint32_t)(r * 4294967296.0);
}

/* Level lost in a tick, for a time constant in seconds. */
static float per_tick(float seconds, float sr)
{
    const float ticks = seconds * sr * (1.0f / (float)OPL_TICK);
    return ticks > 0.25f ? NEPER / ticks : SHUT;
}

/* ---- Note setup ------------------------------------------------------------------ */

/* `cycles` of phase from an operator at the level it is written with, `full` of the top. */
static void set_feedback(opl_voice *v, int k, float cycles, float full)
{
    v->fb[k] = full > 1.0e-3f ? (int32_t)(0.5f * cycles * 1024.0f * 65536.0f / (4084.0f * full)) : 0;
}

/* Everything that follows from pitch, velocity and macros. Pure: running it again with the same values
 * changes nothing in a sounding note. */
static void apply_note(opl_voice *v)
{
    const opl_patch *p = v->p;
    const uint8_t carriers = carriers_of(p);
    const float vel = (float)v->velocity * (1.0f / 65535.0f);
    const float tone = v->macros[SC_MACRO_TONE], shape = v->macros[SC_MACRO_SHAPE], space = v->macros[SC_MACRO_SPACE];
    const int key = v->pitch + v->arp;
    const float octave = ((float)key - (float)p->ref) * (1.0f / 12.0f);
    const double hz = pitch_hz(key);
    const float bright = macro_scale(tone, 0.3f, 0.35f, p->tone_top);
    const float depth = bright * sc__fx_exp2(octave > 0.0f ? -p->key_depth * octave : 0.0f);
    const float loud = macro_scale(tone, 0.3f, 1.0f, p->tone_level);
    const float shorter = sc__fx_exp2(-p->key_rate * octave);
    const float inv = 1.0f - shape;
    const float slow_s = 10.0f * (0.25f * inv * inv + 0.004f) * shorter; /* on the time scale of the chip engine */
    const float fast = macro_scale(shape, 0.25f, 1.5f, 0.35f) * shorter;

    for (int i = 0; i < OPS; ++i) {
        const opl_op *d = &p->op[i];
        const int k = i / 2;
        if (p->way[k] == PAIR_NONE)
            continue;
        const float op_hz = (float)hz * d->ratio * sc__fx_exp2((d->cents + d->wide * space) * CENT);
        v->inc[i] = phase_inc((double)op_hz, v->sr);
        const float edge = d->level * band_edge(op_hz, v->sr);
        float full; /* of the top */
        if ((carriers >> i) & 1u) {
            full = edge * vel * loud * (1.0f / TOP);
            if (!(i & 1)) /* the one Tone turns up */
                full *= macro_scale(tone, 0.3f, 0.4f, 1.6f);
        } else {
            full = edge * depth * (1.0f - d->vel + d->vel * vel) * (1.0f / DEEPEST);
        }
        full = full < 1.0f ? full : 1.0f;
        v->base[i] = below(full);
        v->fall[i] = per_tick(d->decay_ms * 0.001f * fast, v->sr);
        if (!v->released)
            v->slow_fall[i] = d->fade > 0.0f ? per_tick(slow_s * d->fade, v->sr) : 0.0f;
        if (!(i & 1))
            set_feedback(v, k, p->feedback[k] * macro_scale(tone, 0.3f, 0.6f, 1.6f), full);
    }
}

/* worth: of a table entry against the others. */
static void apply_hit(opl_voice *v, float worth)
{
    const opl_patch *p = v->p;
    const uint8_t carriers = carriers_of(p);
    const float vel = (float)v->velocity * (1.0f / 65535.0f);
    /* The velocity curve of the other kits, so accents and ghosts sit the same. */
    const float level = worth * (0.25f * vel + 0.75f * vel * vel);
    const float tone = macro_scale(v->macros[SC_MACRO_TONE], 0.3f, 0.6f, 1.5f);
    const float motion = v->macros[SC_MACRO_MOTION];
    const float length = macro_scale(v->macros[SC_MACRO_SHAPE], 0.25f, 1.5f, 0.4f) *
                         (1.0f + 0.8f * v->macros[SC_MACRO_SPACE]) * (0.6f + 0.5f * vel);
    for (int i = 0; i < OPS; ++i) {
        const opl_op *d = &p->op[i];
        const bool body = ((p->sweep_ops >> i) & 1u) != 0;
        v->inc[i] = phase_inc((double)(d->ratio * (body ? 1.0f : tone)), v->sr);
        float full = (carriers >> i) & 1u ? d->level * level * (1.0f / TOP) : d->level * tone * (1.0f / DEEPEST);
        full = full < 1.0f ? full : 1.0f;
        v->base[i] = below(full);
        v->fall[i] = per_tick(d->decay_ms * 0.001f * length, v->sr);
        if (!(i & 1))
            set_feedback(v, i / 2, p->feedback[i / 2], full);
    }
    v->sweep *= 1.0f + 1.5f * motion;
    v->sweep_mul = 1.0f - 1.0f / (1.0f + p->sweep_ms * 0.001f * (1.0f + 0.5f * motion) * v->sr / (float)OPL_TICK);
}

static void opl_voice_init(void *vs, uint32_t sample_rate)
{
    opl_voice *v = (opl_voice *)vs;
    memset(v, 0, sizeof *v);
    v->p = &k_patch[SC_SEAT_CHORDS];
    v->sr = (float)sample_rate;
    v->ended = 1;
}

static void opl_note_on(void *vs, uint8_t role, uint8_t pitch, uint16_t velocity, const float macros[SC_MACROS])
{
    opl_voice *v = (opl_voice *)vs;
    const float tail = v->last_out; /* what a taken-over voice was playing */
    opl_voice_init(v, (uint32_t)v->sr);
    v->declick = tail;
    v->declick_step = (tail < 0.0f ? -tail : tail) / (DECLICK_S * v->sr);
    v->last_out = tail;
    v->ended = 0;
    v->pitch = pitch;
    v->velocity = velocity;
    v->bend = 1.0f;
    v->noise = 1u;
    for (int i = 0; i < SC_MACROS; ++i)
        v->macros[i] = unit(macros[i]);
    const bool drum = role == SC_SEAT_DRUMS || SC_VOICE_IS_KIT(role);
    const opl_fx *fx = SC_VOICE_IS_FX(role) ? &k_fx[role - SC_VOICE_FX] : NULL;
    const sc_pcm_hit *sampled = drum ? sc__pcm_hit(role, pitch) : NULL;
    if (sampled) {
        v->is_drum = HIT_SAMPLED;
        sc__pcm_start(&v->pcm, sampled, SC_PCM_HELD8, v->sr, velocity, macros);
        return;
    }
    v->fx = fx ? role : 0u;
    v->is_drum = drum || (fx && fx->hit) ? HIT_OPS : 0u;
    const float under = v->is_drum ? CUT_DRUM_HZ : CUT_NOTE * (float)pitch_hz(pitch);
    v->cut = 1.0f - 6.2831853f * (under < CUT_MOST_HZ ? under : CUT_MOST_HZ) / v->sr;
    v->p = fx ? &fx->p : drum ? kit_for(role, pitch) : patch_for(role);
    v->sweep = v->p->sweep;
    float worth = 1.0f;
    if (drum && SC_IS_PERC_VOICE(pitch)) {
        v->onset = sc__onset_of(role, pitch);
        worth = k_perc_level[sc__perc_kit(role)][pitch - SC_BAND_DV_COUNT];
    }
    if (v->is_drum) {
        apply_hit(v, worth);
    } else {
        v->sweep_mul = 1.0f - 1.0f / (1.0f + v->p->sweep_ms * 0.001f * v->sr / (float)OPL_TICK);
        apply_note(v);
    }
    if (SC_FX_TIMED(v->fx))
        v->span = 2u * (uint32_t)v->sr;
    for (int i = 0; i < OPS; ++i) {
        v->at[i] = (int32_t)SHUT << POINT;
        const float ms = v->p->op[i].attack_ms;
        v->env[i] = SHUT;
        /* from closed to 3 dB below the top in its time */
        v->rise[i] = ms > 0.3f ? sc__fx_exp2(-5.05f * (float)OPL_TICK / (ms * 0.001f * v->sr)) : 0.0f;
    }
}

static void opl_note_off(void *vs)
{
    opl_voice *v = (opl_voice *)vs;
    if (v->fx || v->is_drum == HIT_SAMPLED || (v->is_drum && v->pitch != SC_BAND_DV_HH_OPEN))
        return;
    v->released = 1;
    const float longer = v->is_drum ? 1.0f : 1.0f + 4.0f * v->macros[SC_MACRO_SPACE];
    for (int i = 0; i < OPS; ++i) {
        const float s = v->p->op[i].release_ms * 0.001f * longer;
        v->slow_fall[i] = per_tick(s < REL_MAX_S ? s : REL_MAX_S, v->sr);
    }
}

static void opl_set_span(void *vs, uint32_t frames)
{
    ((opl_voice *)vs)->span = frames;
}

static void opl_set_glide(void *vs, float semis, uint32_t frames)
{
    opl_voice *v = (opl_voice *)vs;
    if (v->is_drum || v->fx)
        return;
    v->sweep = semis;
    v->sweep_mul = sc__glide_rate(semis, (float)frames * (1.0f / (float)OPL_TICK));
}

static void opl_set_arp(void *vs, int8_t semi)
{
    opl_voice *v = (opl_voice *)vs;
    if (v->is_drum || v->fx)
        return;
    v->arp = semi;
    apply_note(v);
}

static void opl_set_macro(void *vs, uint8_t macro, float value)
{
    opl_voice *v = (opl_voice *)vs;
    if (macro >= SC_MACROS || v->is_drum) /* a drum hit keeps the macros it started with */
        return;
    v->macros[macro] = unit(value);
    if (macro != SC_MACRO_MOTION) /* read every tick */
        apply_note(v);
}

/* ---- Rendering ------------------------------------------------------------------- */

/* Close to a sine, `tenths` tenths of a turn a second. */
static float sway(uint32_t tenths, float into)
{
    const float turns = into * (float)tenths * 0.1f;
    const float t = 2.0f * (turns - (float)(uint32_t)turns) - 1.0f;
    return -4.0f * t * (1.0f - (t < 0.0f ? -t : t));
}

/* One envelope tick: the pitch, and the level each operator ramps to. */
static void opl_tick(opl_voice *v)
{
    const opl_patch *p = v->p;
    const uint8_t carriers = carriers_of(p);
    if ((v->dead & carriers) == carriers) { /* the last ramp has landed on nothing */
        v->ended = 1;
        return;
    }
    float quieter = 0.0f, deeper = 0.0f; /* levels to add */
    v->bend = 1.0f;
    if (v->sweep != 0.0f) { /* below 0: from under the note */
        const bool glides = v->sweep_mul < 0.0f; /* the sweep is in semitones then */
        v->bend = glides ? sc__fx_exp2(v->sweep * (1.0f / 12.0f)) : 1.0f + v->sweep;
        v->sweep = glides ? sc__glide_next(v->sweep, v->sweep_mul)
                 : v->sweep > 0.002f || v->sweep < -0.002f ? v->sweep * v->sweep_mul : 0.0f;
    }
    if (!v->is_drum) {
        const float motion = v->macros[SC_MACRO_MOTION];
        const float semi = p->vib + p->vib_motion * motion, trem = p->trem * motion;
        const float into = (float)v->age * (float)OPL_TICK / v->sr - LFO_DELAY_S;
        if (into > 0.0f && (semi > 0.0f || trem > 0.0f)) {
            const float fade = into < LFO_FADE_S ? into * (1.0f / LFO_FADE_S) : 1.0f;
            v->bend *= sc__fx_exp2(sway(VIB_TENTHS, into) * semi * fade * (1.0f / 12.0f));
            quieter = trem > 0.0f ? below(1.0f - trem * fade * (0.5f + 0.5f * sway(TREM_TENTHS, into))) : 0.0f;
        }
    }
    v->age++;
    bool striking = false; /* the strokes of a clap: nothing decays under them */
    if (v->onset) {
        const sc_onset *o = sc__onset(v->onset);
        striking = (v->age - 1u) * OPL_TICK < sc__onset_frames(o, (uint32_t)v->sr);
        if (striking)
            quieter = below(sc__onset_at(o, v->age * OPL_TICK, (uint32_t)v->sr));
    }
    if (SC_FX_TIMED(v->fx)) { /* on nothing at the last tick that ends within the span */
        sc_fx_now now;
        const uint32_t span = v->span > OPL_TICK ? v->span - OPL_TICK : 0u;
        sc__fx_at(&k_fx[v->fx - SC_VOICE_FX].ride, v->age * OPL_TICK, span, (uint32_t)v->sr, &now);
        v->bend *= sc__fx_exp2(now.semi * (1.0f / 12.0f));
        deeper = -OCTAVE * now.open;
        quieter = below(now.level * now.land);
        if (now.land <= 0.0f)
            v->dead = carriers;
    }
    for (int i = 0; i < OPS; ++i) {
        const opl_op *d = &p->op[i];
        const uint8_t bit = (uint8_t)(1u << i);
        if (p->way[i / 2] == PAIR_NONE)
            continue;
        const float corner = below(d->sustain);
        if (!(v->open & bit)) {
            if (!v->released) /* let go on the way up, it stays where it is */
                v->env[i] *= v->rise[i];
            if (v->env[i] < 4.0f) {
                v->env[i] = 0.0f;
                v->open |= bit;
            }
        } else if (!striking && v->env[i] < corner) {
            v->env[i] += v->fall[i];
            if (v->env[i] > corner)
                v->env[i] = corner;
        }
        if (v->released || ((v->open & bit) && v->env[i] >= corner))
            v->slow[i] += v->slow_fall[i];
        float to = v->base[i] + v->env[i] + v->slow[i];
        if (carriers & bit) {
            if (to > OVER && (v->released || (v->open & bit)))
                v->dead |= bit;
            to = v->dead & bit ? SHUT : to + quieter;
        } else {
            to += deeper;
        }
        to = to < 0.0f ? 0.0f : to < SHUT ? to : SHUT;
        v->step[i] = ((int32_t)(to * (float)(1 << POINT)) - v->at[i]) / OPL_TICK;
    }
    v->closing = (v->dead & carriers) == carriers;
}

/* What an operator puts out: 13 bits and a sign. */
static inline int32_t play(const uint16_t *wave, uint32_t phase, int32_t level)
{
    const uint32_t w = wave[phase & 1023u];
    const uint32_t sum = (w & 0x7FFFu) + (uint32_t)level;
    const int32_t y = sum < 0x0D00u ? k_opl_power[sum & 255u] >> (sum >> 8) : 0;
    return w & OPL_SIGN ? -y : y;
}

/* How far a carrier leans at this level. */
static inline float upright(float lean, int32_t level)
{
    return level < 0x0D00 ? lean * (float)(k_opl_power[level & 255] >> (level >> 8)) : 0.0f;
}

/* One pair inside one tick, added to `mix`. */
static void run_pair(opl_voice *v, int k, float *mix, uint32_t frames)
{
    const opl_patch *p = v->p;
    const int m = 2 * k, c = m + 1;
    const uint16_t *wm = k_opl_wave[p->op[m].wave], *wc = k_opl_wave[p->op[c].wave];
    const float lm = k_opl_lean[p->op[m].wave], lc = k_opl_lean[p->op[c].wave];
    const int32_t grid = v->hardware ? ~7 : ~0; /* the chip's own steps are 0.19 dB */
    uint32_t inc[2], pm = v->phase[m], pc = v->phase[c];
    int32_t am = v->at[m], ac = v->at[c], y1 = v->y1[k], y2 = v->y2[k];
    const int32_t sm = v->step[m], sc = v->step[c], fb = v->fb[k];
    for (int i = 0; i < 2; ++i) {
        inc[i] = v->inc[m + i];
        const bool moves = !v->is_drum || ((p->sweep_ops >> (m + i)) & 1u) != 0;
        if (moves && v->bend != 1.0f) {
            const float f = (float)inc[i] * v->bend;
            inc[i] = f < 2.0e9f ? (uint32_t)f : 2000000000u;
        }
    }
    const uint32_t im = inc[0], ic = inc[1];

#define LEVELS am += sm; ac += sc; const int32_t em = (am >> POINT) & grid, ec = (ac >> POINT) & grid
#define FIRST  const int32_t x = play(wm, (pm >> 22) + (uint32_t)(((y1 + y2) * fb) >> 16), em); y2 = y1; y1 = x
#define ON     pm += im; pc += ic
#define NOISE  const uint32_t bit = (n ^ (n >> 14)) & 1u; n = (n >> 1) | (bit << 22)

    switch (p->way[k]) {
    case PAIR_FM:
        if (lc == 0.0f) {
            for (uint32_t i = 0; i < frames; ++i) {
                LEVELS;
                FIRST;
                mix[i] += (float)play(wc, (pc >> 22) + (uint32_t)x, ec);
                ON;
            }
            break;
        }
        for (uint32_t i = 0; i < frames; ++i) {
            LEVELS;
            FIRST;
            mix[i] += (float)play(wc, (pc >> 22) + (uint32_t)x, ec) - upright(lc, ec);
            ON;
        }
        break;
    case PAIR_ADD:
        for (uint32_t i = 0; i < frames; ++i) {
            LEVELS;
            FIRST;
            mix[i] += (float)(x + play(wc, pc >> 22, ec)) - upright(lm, em) - upright(lc, ec);
            ON;
        }
        break;
    default: { /* the rhythm mode: its phases take one of a few values, and jump between them */
        uint32_t n = v->noise;
        const uint8_t way = p->way[k];
        for (uint32_t i = 0; i < frames; ++i) {
            LEVELS;
            (void)em;
            NOISE;
            const uint32_t a = pm >> 22, b = pc >> 22;
            uint32_t at;
            if (way == PAIR_SNARE) {
                const uint32_t h = (a >> 8) & 1u;
                at = (h << 9) | ((h ^ bit) << 8);
            } else {
                const uint32_t r = (((a >> 2) ^ (a >> 7)) | ((a >> 3) ^ (b >> 5)) | ((b >> 3) ^ (b >> 5))) & 1u;
                at = way == PAIR_CYM ? (r << 9) | 0x80u : (r << 9) | (r ^ bit ? 0xD0u : 0x34u);
            }
            mix[i] += (float)play(wc, at, ec);
            ON;
        }
        v->noise = n;
        break;
    }
    }
#undef LEVELS
#undef FIRST
#undef ON
#undef NOISE
    v->phase[m] = pm;
    v->phase[c] = pc;
    v->at[m] = am;
    v->at[c] = ac;
    v->y1[k] = y1;
    v->y2[k] = y2;
}

static bool opl_render(void *vs, float *buf, uint32_t frames)
{
    opl_voice *v = (opl_voice *)vs;
    float *const start = buf;
    uint32_t left = frames;
    if (v->is_drum == HIT_SAMPLED && !v->ended) {
        v->ended = !sc__pcm_render(&v->pcm, buf, frames, &v->last_out);
        left = 0;
    }
    while (left > 0 && !v->ended) {
        if (v->left == 0) {
            opl_tick(v);
            if (v->ended) {
                v->last_out = 0.0f;
                break;
            }
            v->left = OPL_TICK;
        }
        float mix[OPL_TICK] = { 0.0f };
        const uint32_t n = left < v->left ? left : v->left;
        for (int k = 0; k < PAIRS; ++k)
            if (v->p->way[k] != PAIR_NONE)
                run_pair(v, k, mix, n);
        float x1 = v->x1, y = v->slow_y;
        const float cut = v->cut;
        for (uint32_t i = 0; i < n; ++i) {
            y = mix[i] - x1 + cut * y;
            x1 = mix[i];
            if (v->closing)
                y *= (float)(v->left - 1u - i) / (float)(v->left - i);
            buf[i] += y * UNIT;
        }
        v->x1 = x1;
        v->slow_y = y;
        v->last_out = y * UNIT;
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

static void opl_set_hardware(void *vs, bool on)
{
    ((opl_voice *)vs)->hardware = on ? 1u : 0u;
}

const sc_engine_api sc_opl_engine = {
    "opl",
    sizeof(opl_voice),
    2,
    SC__CHAR_OPL,
    opl_voice_init,
    opl_note_on,
    opl_note_off,
    opl_set_macro,
    opl_render,
    opl_set_hardware,
    opl_set_span,
    opl_set_glide,
    opl_set_arp
};

/* ---- Native character: the way out ----------------------------------------------------
 *
 * A gentle low-pass and nothing below hearing. In hardware mode the converter that belonged to these chips
 * comes first: it had ten bits and moved them up and down with the level (YM3014), so what is loud is coarse
 * and what is quiet is not. Then the small amplifier of the card, which took more off the top. */
#define LOW_HZ     12.0f
#define TOP_HZ     13000.0f
#define BOARD_HZ   6200.0f
#define BOARD_GAIN 1.02f
#define DAC_TOP    4.0f    /* the largest a seat gets; a 512th of the octave it is in is a step */

typedef struct opl_char {
    float   pole, lp, lp_board;
    float   x1, y1, z;
    uint8_t hardware;
} opl_char;

_Static_assert(sizeof(opl_char) <= SC_CHAR_STATE_MAX, "character state too large");

static void opl_char_init(void *cs, uint32_t sample_rate)
{
    opl_char *c = (opl_char *)cs;
    memset(c, 0, sizeof *c);
    c->pole = 1.0f - 6.2831853f * LOW_HZ / (float)sample_rate;
    c->lp = sc__hardware_pole(TOP_HZ, sample_rate);
    c->lp_board = sc__hardware_pole(BOARD_HZ, sample_rate);
}

/* Nine bits below the leading one, and no finer than the lowest of seven ranges allows. */
static inline float converter(float x)
{
    float step = DAC_TOP / 512.0f;
    const float size = x < 0.0f ? -x : x;
    for (int range = 0; range < 7 && size < 256.0f * step; ++range)
        step *= 0.5f;
    const float q = x / step;
    return (float)(int32_t)(q >= 0.0f ? q + 0.5f : q - 0.5f) * step;
}

static void opl_char_process(void *cs, float *buf, uint32_t frames)
{
    opl_char *c = (opl_char *)cs;
    const bool board = c->hardware != 0;
    const float pole = c->pole, lp = board ? c->lp_board : c->lp, gain = board ? BOARD_GAIN : 1.0f;
    float x1 = c->x1, y1 = c->y1, z = c->z;
    for (uint32_t i = 0; i < frames; ++i) {
        const float x = board ? converter(buf[i]) : buf[i];
        y1 = x - x1 + pole * y1;
        x1 = x;
        z += lp * (gain * y1 - z);
        buf[i] = z;
    }
    c->x1 = x1;
    c->y1 = y1;
    c->z = z;
}

/* The filters keep what they hold, so nothing jumps. */
static void opl_char_set_hardware(void *cs, bool on)
{
    ((opl_char *)cs)->hardware = on ? 1u : 0u;
}

const sc_character_api sc_opl_character = {
    "2-op native",
    sizeof(opl_char),
    opl_char_init,
    opl_char_process,
    opl_char_set_hardware
};
