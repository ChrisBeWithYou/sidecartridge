/* Four-channel engine: a small wavetable chip of the 8-bit years.
 *
 * That chip has two pulses, one channel that loops 32 steps of 16 levels, and one of noise. Here a
 * voice is one channel, and its patch says which: a pulse voice or a wave voice. A drum hit takes
 * two channels, a body and noise.
 *
 *  - Pulse: duty 12.5, 25, 50 or 75 percent, 4-bit level.
 *  - Wave: 32 steps of 4 bits (sc_quad_waves.h: 56 loops drawn for this project, in rows from dull
 *    to bright) at four coarse levels: full, half, quarter, nothing. A fade is three audible
 *    steps of 6 dB.
 *  - Noise: a 15-bit shift register, or 7 bits of it, whose 127 clocks go round fast enough to be a
 *    metallic tone. Its clock takes only the rates the chip can divide down to.
 *  - Round: those 127 clocks as a voice of its own, in tune with the note.
 *  - Envelope, length and sweep count on a 256 Hz sequencer: a count of the level, a cut, or a step
 *    of the pitch falls on one of its ticks. The chip's own envelope is four ticks and more to a
 *    count; quicker ones are what the drivers did by hand.
 *  - Programs run on a 60 Hz frame: duties and waves in a row, octave arpeggios, vibrato. Walking
 *    along a row of waves is this chip's filter. A wave gives way to the next at the start or the
 *    middle of its cycle, where all of them cross zero.
 *  - A chord on one voice (sc_arp.h) writes the channel's pitch anew at every step; phase and envelope go
 *    on. The wave is the one for the note it stands on and comes in at the next zero, as any other. A looping
 *    arpeggio of the patch gives way.
 *  - The echo of the time: a note that was let go comes back a moment later, quietly, on the same
 *    channel. Space brings it in; a few patches have it built in.
 *
 * Liberties. How hard a note is struck scales the whole voice in 15 steps, as a mixer behind the
 * chip would: a wave channel alone has no dynamics to speak of. Pitch is exact, where the chip's
 * dividers go out of tune up high. The waves are brought to one loudness.
 *
 * Aliasing: the steps are hard, their edges one sample wide each way (polyBLEP, as many edges per
 * sample as there are), so below 1 kHz all of the grit is there and nothing sings beside the note.
 * High up, where the partials of a wave no longer fit under the band, a duller one of its row
 * plays. test_quad states the bound. Noise is averaged over each sample.
 * A patch may ask for more of the chip, and only then it gets it: edges left as they fall between
 * samples (`raw`, below a given key), and a wave that loses its low bits when the channel turns it
 * down (`coarser`): 16 levels, then 8, then 4, as the chip shifts them out. Both are grit.
 *
 * Everything is counted from note on: ticks of QUAD_TICK samples, sequencer and frames worked out
 * from them in whole numbers. Every note starts from the same state; one that takes over a sounding
 * voice fades that out. Instruments and extra kits: sc_quad_bank.h.
 *
 * Macros, each neutral at the seat's default patch value:
 *   Tone    along the row of waves; thinner pulses
 *   Shape   long to short: envelope and length times, and how much is held; at 0 it stays held
 *   Motion  vibrato, and programs that go round go round faster
 *   Space   the quiet repeats after a note
 * The drum kit reads them as the other kits do; see "Drum kit".
 */
#include "sc_internal.h"
#include "sc_chip.h" /* SC__CHAR_QUAD */
#include "sc_quad.h"
#include "sc_quad_waves.h"
#include "sc_fx.h"
#include "sc_glide.h"
#include "sc_pcm.h"
#include "sc_perc.h"
#include "band_tables.h" /* sc_band_drum_voice: the ids a drums seat receives */

#include <string.h>

#define QUAD_TICK   64          /* samples per control tick; level steps ramp over one */
#define SEQ_HZ      256u        /* envelope, length, sweep */
#define FRAME_HZ    60u         /* programs */
#define DECLICK_S   0.002f
#define HALF        0x80000000u
#define STEP        (1u << 27)  /* a 32nd of a cycle */
#define TURN        4294967296.0f
#define NOISE_ONE   (1u << 24)  /* one clock of the register */
#define NOISE_MAX_HZ 262144.0f  /* bounds the work: at most 9 clocks a sample */
#define REPEAT_GAP  26          /* sequencer ticks from the end of a note to its repeat */
#define REPEAT_STEP 6           /* ticks per count while it dies away */
#define SOFT_STRIKE 7           /* of 15: ghost notes and the inside of a chord */
#define ROUND_TOP   95          /* highest key of SRC_ROUND: 127 clocks a cycle, 262144 a second */

/* ---- Patches ----------------------------------------------------------------------- */

typedef enum { SRC_PULSE = 0, SRC_WAVE, SRC_ROUND } quad_source;
enum { D12 = 0, D25, D50, D75 };       /* duty */
#define SEQ_MAX 8
#define STAY    0xFFu                  /* a program that ends on its last entry */

typedef struct quad_patch {
    uint8_t source;              /* quad_source */
    uint8_t row;                 /* of waves */
    uint8_t seq[SEQ_MAX], seqs;  /* duties, or places in the row, one after the other */
    uint8_t seq_frames;          /* each lasts this long */
    uint8_t seq_loop;            /* after the last go back to this one, or STAY */
    uint8_t soft;                /* a soft note starts this many entries in */
    int8_t  arp[4];              /* semitones, one a frame: a voice does not know the chord */
    uint8_t arps, arp_loop;      /* go round, or stay on the last */
    uint8_t hit, hit_short;      /* begins with this many ticks of noise; its register */
    float   hit_hz;              /* noise clock */
    uint8_t climb;               /* ticks from nothing to full */
    uint8_t step, sustain, tail; /* ticks per count down to `sustain` and below it, 0 = hold */
    uint8_t length;              /* cut after this many ticks, 0 = never */
    int8_t  release;             /* ticks per count; below 0, counts per tick */
    uint8_t repeat;              /* struck again every so many ticks, at half the level */
    float   vib, vib_motion;     /* semitones at Motion 0; added at 1 */
    float   slide_semi, slide_ms;/* pitch at the start, settling on the note in sequencer steps */
    float   gain;                /* 0: the engine does not have this instrument */
    float   tone_mid, shape_mid; /* neutral values */
    uint8_t by;                  /* counts the level falls at a time; 0 is one */
    uint8_t raw;                 /* edges of a wave stay raw below this key */
    uint8_t coarser;             /* a wave turned down loses bits */
} quad_patch;

enum { STAGE_CLIMB = 0, STAGE_FALL, STAGE_RELEASE, STAGE_WAIT, STAGE_REPEAT, STAGE_DONE };

typedef struct quad_voice {
    const quad_patch       *p;  /* a note, or */
    const struct quad_drum *d;  /* a drum hit */
    float    last_out;          /* last sample this voice added to the mix */
    float    declick, declick_step;
    uint32_t sr;
    uint32_t phase, inc, base;  /* base: at the nominal pitch */
    uint32_t age;               /* control ticks since note on */
    uint32_t seq;               /* sequencer ticks done */
    uint32_t frame;             /* the frame that was last worked out */
    uint32_t clock[2], noise_at;/* clocks of the register per sample; how far into one */
    float    amp[2], amp_step[2]; /* ramping: tone, and the noise of a drum */
    float    level;             /* the patch's gain, or how hard a drum is struck */
    float    slide;             /* semitones away from the note */
    union {
        float    slide_mul;
        uint32_t span;          /* a timed effect, which has no slide: frames in all */
    };
    float    climbed;           /* semitones: where a timed effect is */
    float    width;             /* SRC_ROUND: of an edge, in clocks */
    float    bend;              /* semitones: arpeggio and vibrato of this frame */
    float    macros[SC_MACROS];
    uint16_t len[2];            /* of a drum's two channels */
    uint16_t step, tail, length;/* after Shape */
    uint16_t wait, lfsr;
    uint8_t  sustain;
    uint8_t  vol;               /* 0..15, what the envelope says */
    uint8_t  strike;            /* 0..15, how hard */
    uint8_t  stage;
    uint8_t  strikes;           /* repeats built into the patch so far */
    uint8_t  echoes, repeat_vol;/* and those of Space */
    uint8_t  wave, next;        /* in k_quad_wave; the next one waits for a zero crossing */
    uint8_t  raw;               /* edges are not rounded */
    uint8_t  bits, next_bits;   /* a wave has lost, and will with the next one */
    uint8_t  duty;
    uint8_t  place;             /* a timed effect: where in the row it is */
    uint8_t  hitting;           /* the first moment: noise in place of the tone */
    uint8_t  second;            /* a drum's noise is on its second clock */
    uint8_t  left;              /* samples left in this tick */
    uint8_t  landing, ended, pitch;
    uint8_t  is_pcm;            /* a drum that is a sample */
    uint8_t  hardware;          /* see "Hardware mode" */
    uint8_t  fx;                /* the id of an effect sound, else 0 */
    uint8_t  onset;             /* a drum hit: sc_onset its noise starts with */
    sc_pcm_voice pcm;
    uint8_t  key;               /* the note it stands on: pitch, or a step of a chord above it */
    uint8_t  arping;            /* the note is a whole chord */
} quad_voice;

_Static_assert(sizeof(quad_voice) <= SC_VOICE_STATE_MAX, "voice state too large");

#define HOME  .tone_mid = 0.3f, .shape_mid = 0.25f

static const quad_patch k_patch[SC_SEAT_ROLE_COUNT] = {
    /* Struck bright, then two steps down the row: keys with a filter made of drawings. */
    [SC_SEAT_CHORDS] = { .source = SRC_WAVE, .row = ROW_SAW, .seq = { 5, 4, 3, 2 }, .seqs = 4,
        .seq_frames = 3, .seq_loop = STAY, .soft = 1, .step = 12, .sustain = 8, .tail = 34,
        .release = 3, .vib_motion = 0.10f, .gain = 0.37f, HOME },
    /* A saw that closes to nearly a sine: the bite is over in a 16th. */
    [SC_SEAT_BASS] = { .source = SRC_WAVE, .row = ROW_SAW, .seq = { 6, 4, 3, 2 }, .seqs = 4,
        .seq_frames = 3, .seq_loop = STAY, .soft = 1, .step = 16, .sustain = 11, .tail = 0,
        .release = -2, .vib_motion = 0.3f, .gain = 0.44f, HOME },
    /* Two frames of needle, then round; the level falls all the way. */
    [SC_SEAT_ARP] = { .source = SRC_PULSE, .seq = { D12, D25 }, .seqs = 2, .seq_frames = 2,
        .seq_loop = STAY, .step = 5, .sustain = 4, .tail = 9, .release = 2,
        .vib_motion = 0.4f, .gain = 0.44f, .tone_mid = 0.1f, .shape_mid = 0.55f },
    /* A quarter pulse after a tick of square, late vibrato. */
    [SC_SEAT_LEAD] = { .source = SRC_PULSE, .seq = { D50, D25 }, .seqs = 2, .seq_frames = 3,
        .seq_loop = STAY, .step = 24, .sustain = 12, .tail = 0, .release = 1,
        .vib = 0.10f, .vib_motion = 0.45f, .gain = 0.44f, HOME },
    /* Hollow waves that breathe between two drawings. */
    [SC_SEAT_SECTION] = { .source = SRC_WAVE, .row = ROW_HOLLOW, .seq = { 1, 2, 3, 2 }, .seqs = 4,
        .seq_frames = 9, .seq_loop = 0, .climb = 26, .step = 40, .sustain = 15, .tail = 0,
        .release = 6, .vib = 0.05f, .vib_motion = 0.25f, .gain = 0.21f, HOME }
    /* SC_SEAT_DRUMS: k_kit */
};

/* ---- Drum kit ------------------------------------------------------------------------
 *
 * Two channels a hit. The body is a wave or a pulse whose pitch falls in sequencer steps, the noise
 * may change its clock once. Both have a curved level table: 16 levels, or on a wave the four coarse
 * ones. There is no filter: what a hat or a snare is comes from the clock and the register alone.
 *
 * Macros are read once per hit:
 *   Tone    noise clock x0.5 at 0, x1 at 0.3, x2 at 1, to the nearest rate the chip has
 *   Shape   length x1.5 at 0, x1 at 0.25, x0.4 at 1
 *   Motion  sweep depth and time: as written at 0, much deeper at 1
 *   Space   length up to x1.8
 *
 * Drums are one-shots and ignore note off, except the open hat, which note off chokes.
 *
 * Clap and hand percussion are in sc_quad_perc.h. Claps, shakers and tambourines begin with the strokes of
 * sc_perc.c: the noise waits at full level under them and decays after the last.
 * Here they are written on the sequencer, which is a little faster than their 240 Hz.
 *
 * The sampled kits take kick, snare and toms from sc_pcm.c, on sixteen levels: a loop of 32 steps that
 * is written anew before it comes round. The rest is one of the kits here.
 */
enum { BODY_NONE = 0, BODY_WAVE, BODY_PULSE };
enum { LONG = 0, SHORT = 1 };          /* register */

typedef struct quad_drum {
    uint8_t body, shape;               /* a wave, or a duty */
    float   hz, fall_semi, fall_ms;    /* starts this much higher */
    float   body_level, body_ms;
    uint8_t body_hold, body_curve;     /* ticks at full level; power of the fall */
    float   clock;                     /* of the noise */
    uint8_t reg;
    float   then_clock, then_ms;       /* another one after this long; 0 = no change */
    uint8_t then_reg;
    float   noise_level, noise_ms;
    uint8_t noise_hold, noise_curve, noise_attack;
} quad_drum;

#define WAVE_OF(row, k) (uint8_t)((row) * QUAD_ROW_LEN + (k))
#define SINE        WAVE_OF(ROW_SAW, 0)
#define THUD(wave, f, semi, sweep, lvl, ms, hold) .body = BODY_WAVE, .shape = wave, .hz = f, \
    .fall_semi = semi, .fall_ms = sweep, .body_level = lvl, .body_ms = ms, .body_hold = hold, .body_curve = 3
#define BLIP(duty, f, semi, sweep, lvl, ms, hold) .body = BODY_PULSE, .shape = duty, .hz = f, \
    .fall_semi = semi, .fall_ms = sweep, .body_level = lvl, .body_ms = ms, .body_hold = hold, .body_curve = 2
#define HISS(f, r, lvl, ms, hold, pow) .clock = f, .reg = r, .noise_level = lvl, \
    .noise_ms = ms, .noise_hold = hold, .noise_curve = pow
#define THEN(f, r, after) .then_clock = f, .then_reg = r, .then_ms = after

enum { KIT_UNKNOWN = SC_BAND_DV_COUNT, KIT_COUNT };

static const quad_drum k_kit[KIT_COUNT] = {
    [SC_BAND_DV_KICK] = { THUD(SINE, 49.0f, 26.0f, 17.0f, 0.55f, 330.0f, 7),
        HISS(16384.0f, LONG, 0.24f, 16.0f, 1, 1) },
    [SC_BAND_DV_SNARE] = { THUD(WAVE_OF(ROW_HOLLOW, 0), 184.0f, 12.0f, 9.0f, 0.34f, 130.0f, 4),
        HISS(65536.0f, LONG, 0.31f, 210.0f, 3, 2), THEN(32768.0f, LONG, 18.0f) },
    [SC_BAND_DV_XSTICK] = { BLIP(D25, 1180.0f, 5.0f, 5.0f, 0.19f, 42.0f, 1),
        HISS(131072.0f, SHORT, 0.13f, 14.0f, 1, 1) },
    [SC_BAND_DV_HH_CLOSED] = { HISS(262144.0f, LONG, 0.42f, 62.0f, 1, 2) },
    [SC_BAND_DV_HH_OPEN] = { HISS(262144.0f, LONG, 0.49f, 430.0f, 4, 2) },
    [SC_BAND_DV_HH_PEDAL] = { HISS(131072.0f, LONG, 0.20f, 46.0f, 1, 2) },
    [SC_BAND_DV_RIDE] = { HISS(262144.0f, LONG, 0.36f, 520.0f, 1, 3), THEN(262144.0f, SHORT, 12.0f) },
    [SC_BAND_DV_CRASH] = { HISS(262144.0f, LONG, 0.52f, 1300.0f, 6, 3), THEN(131072.0f, LONG, 40.0f) },
    [SC_BAND_DV_TOM_LOW] = { THUD(SINE, 82.0f, 12.0f, 34.0f, 0.46f, 420.0f, 5),
        HISS(10922.0f, LONG, 0.20f, 26.0f, 1, 1) },
    [SC_BAND_DV_TOM_MID] = { THUD(SINE, 116.0f, 12.0f, 30.0f, 0.46f, 370.0f, 5),
        HISS(13107.0f, LONG, 0.20f, 24.0f, 1, 1) },
    [SC_BAND_DV_TOM_HI] = { THUD(SINE, 164.0f, 12.0f, 26.0f, 0.46f, 320.0f, 4),
        HISS(16384.0f, LONG, 0.20f, 22.0f, 1, 1) },
    [SC_BAND_DV_TOM_FLOOR] = { THUD(SINE, 62.0f, 12.0f, 38.0f, 0.47f, 490.0f, 6),
        HISS(8192.0f, LONG, 0.20f, 28.0f, 1, 1) },
    [KIT_UNKNOWN] = { HISS(262144.0f, LONG, 0.21f, 62.0f, 1, 2) } /* a quiet closed hat */
};

#include "sc_quad_bank.h"
#include "sc_quad_perc.h"

/* An effect sound: a one-shot that ignores note off. In a timed one `open` is a place in the row. */
typedef struct quad_fx {
    uint8_t    hit;              /* 1: `d` instead of `p` */
    sc_fx_ride ride;
    quad_patch p;
    quad_drum  d;
} quad_fx;

#include "sc_fx_quad.h"

/* ---- Small maths ------------------------------------------------------------------- */

/* 2^x within 0.01 %, for x in -100..100 (clamped): the series of exp on the fraction, the
 * whole part straight into the exponent bits. */
static float quad_exp2(float x)
{
    if (!(x > -100.0f)) x = -100.0f;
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

static uint32_t phase_inc(double hz, uint32_t sr)
{
    double r = hz / (double)sr;
    if (r > 0.45) r = 0.45;
    const uint32_t inc = (uint32_t)(r * 4294967296.0);
    return inc ? inc : 1u;
}

static uint32_t bent(uint32_t inc, float semi)
{
    if (semi == 0.0f)
        return inc;
    const float f = (float)inc * quad_exp2(semi * (1.0f / 12.0f));
    return f < 1.0f ? 1u : f < 0.45f * TURN ? (uint32_t)f : (uint32_t)(0.45f * TURN);
}

/* 0..1; a NaN reads as 0. */
static float unit(float m) { return m > 0.0f ? (m < 1.0f ? m : 1.0f) : 0.0f; }

/* Straight lines through (0, a), (mid, b), (1, c). */
static float macro_line(float m, float mid, float a, float b, float c)
{
    return m < mid ? a + (b - a) * (m / mid) : b + (c - b) * ((m - mid) / (1.0f - mid));
}

/* Factor per sequencer tick of an exponential fall with this time constant. */
static float fall_factor(float ms)
{
    const float x = ms * (0.001f * (float)SEQ_HZ);
    return x / (x + 1.0f);
}

static uint16_t ms_ticks(float ms) { return (uint16_t)(ms * (0.001f * (float)SEQ_HZ) + 0.5f); }

/* The nearest clock the noise channel has: 524288 / r / 2^(s + 1), r being 1/2 or 1 to 7. */
static uint32_t noise_clock(float hz, uint32_t sr)
{
    static const float ratio[4] = { 1.0f, 1.0f / 3.0f, 0.2f, 1.0f / 7.0f }; /* the others are octaves */
    float best = NOISE_MAX_HZ, off = 1.0e9f;
    if (hz > NOISE_MAX_HZ) hz = NOISE_MAX_HZ;
    if (!(hz > 32.0f)) hz = 32.0f;
    for (int k = 0; k < 4; ++k)
        for (float f = NOISE_MAX_HZ * ratio[k]; f > 16.0f; f *= 0.5f) {
            const float d = f > hz ? f / hz : hz / f;
            if (d < off) {
                off = d;
                best = f;
            }
        }
    return (uint32_t)(best / (float)sr * (float)NOISE_ONE);
}

static const quad_patch *patch_for(uint8_t voice)
{
    if (voice < SC_SEAT_DRUMS)
        return &k_patch[voice];
    if (SC_VOICE_IS_INSTRUMENT(voice) && k_bank[SC_VOICE_INDEX(voice)].gain > 0.0f)
        return &k_bank[SC_VOICE_INDEX(voice)];
    return &k_patch[SC_SEAT_CHORDS];
}

static const quad_drum *kit_for(uint8_t voice, uint8_t id)
{
    if (SC_IS_PERC_VOICE(id))
        return &k_perc[sc__perc_kit(voice)][id - SC_BAND_DV_COUNT];
    if (id >= SC_BAND_DV_COUNT)
        return &k_kit[KIT_UNKNOWN];
    voice = sc__pcm_base(voice);
    return SC_VOICE_IS_KIT(voice) ? &k_kits[voice - SC_VOICE_KIT][id] : &k_kit[id];
}

/* The four levels of the wave channel. */
static float coarse(int vol) { return vol >= 11 ? 1.0f : vol >= 6 ? 0.5f : vol >= 1 ? 0.25f : 0.0f; }

/* ---- Note setup ---------------------------------------------------------------------- */

static uint16_t scaled(uint8_t ticks, float by)
{
    const float t = (float)ticks * by;
    return ticks == 0 ? 0u : t < 1.0f ? 1u : (uint16_t)(t + 0.5f);
}

/* Shape, in ticks. Pure: running it again changes nothing in a sounding note. */
static void apply_shape(quad_voice *v)
{
    const quad_patch *p = v->p;
    const float shape = v->macros[SC_MACRO_SHAPE];
    const float time = macro_line(shape, p->shape_mid, 1.6f, 1.0f, 0.35f);
    const float hold = (float)p->sustain * macro_line(shape, p->shape_mid, 1.1f, 1.0f, 0.6f);
    v->step = scaled(p->step, time);
    v->tail = shape > 0.0f ? scaled(p->tail, time) : 0u; /* the long end: what is held stays */
    v->length = scaled(p->length, time);
    v->sustain = (uint8_t)(hold < 15.0f ? hold + 0.5f : 15.0f);
}

static void quad_voice_init(void *vs, uint32_t sample_rate)
{
    quad_voice *v = (quad_voice *)vs;
    memset(v, 0, sizeof *v);
    v->p = &k_patch[SC_SEAT_CHORDS];
    v->sr = sample_rate;
    v->phase = STEP / 2u; /* in the middle of the first step, so a note sounds on its first sample */
    v->ended = 1;
}

static void start_hit(quad_voice *v, uint8_t voice, uint8_t id, uint16_t velocity)
{
    const quad_drum *d = v->d = v->fx ? &k_fx[v->fx - SC_VOICE_FX].d : kit_for(voice, id);
    const float vel = (float)velocity * (1.0f / 65535.0f), motion = v->macros[SC_MACRO_MOTION];
    const float clock = macro_line(v->macros[SC_MACRO_TONE], 0.3f, 0.5f, 1.0f, 2.0f);
    const float length = macro_line(v->macros[SC_MACRO_SHAPE], 0.25f, 1.5f, 1.0f, 0.4f) *
                         (1.0f + 0.8f * v->macros[SC_MACRO_SPACE]) * (0.6f + 0.5f * vel);
    /* The velocity curve of the other kits, so accents and ghosts sit the same. */
    v->level = 0.25f * vel + 0.75f * vel * vel;
    if (!v->fx && SC_IS_PERC_VOICE(id)) {
        v->level *= k_perc_level[sc__perc_kit(voice)][id - SC_BAND_DV_COUNT];
        v->onset = sc__onset_of(voice, id);
    }
    v->wave = v->next = v->duty = d->shape; /* of a body; only one is read */
    v->base = d->body != BODY_NONE ? phase_inc((double)d->hz, v->sr) : 1u;
    v->slide = d->fall_semi * (1.0f + 0.6f * motion);
    v->slide_mul = fall_factor(d->fall_ms * (1.0f + 0.5f * motion));
    v->clock[0] = noise_clock(d->clock * clock, v->sr);
    v->clock[1] = d->then_clock > 0.0f ? noise_clock(d->then_clock * clock, v->sr) : v->clock[0];
    v->lfsr = (uint16_t)(0x2A5Du ^ ((id < (v->fx ? SC_BAND_DV_COUNT : SC_BAND_DV_ALL) ? id : SC_BAND_DV_COUNT) * 0x0125u));
    v->len[0] = d->body != BODY_NONE ? (uint16_t)(d->body_hold + ms_ticks(d->body_ms * length) + 1u) : 0u;
    v->len[1] = d->noise_level > 0.0f ? (uint16_t)(d->noise_hold + d->noise_attack +
                                                   ms_ticks(d->noise_ms * length) + 1u) : 0u;
}

static void quad_note_on(void *vs, uint8_t role, uint8_t pitch, uint16_t velocity,
                         const float macros[SC_MACROS])
{
    quad_voice *v = (quad_voice *)vs;
    const float tail = v->last_out; /* what a taken-over voice was playing */
    quad_voice_init(v, v->sr);
    v->declick = tail;
    v->declick_step = (tail < 0.0f ? -tail : tail) / (DECLICK_S * (float)v->sr);
    v->last_out = tail;
    v->ended = 0;
    v->pitch = pitch;
    for (int i = 0; i < SC_MACROS; ++i)
        v->macros[i] = unit(macros[i]);

    v->fx = SC_VOICE_IS_FX(role) ? role : 0u;
    const quad_fx *fx = v->fx ? &k_fx[role - SC_VOICE_FX] : NULL;
    if (role == SC_SEAT_DRUMS || SC_VOICE_IS_KIT(role) || (fx && fx->hit)) {
        const sc_pcm_hit *hit = sc__pcm_hit(role, pitch);
        start_hit(v, role, pitch, velocity);
        if (hit) {
            v->is_pcm = 1;
            v->strike = (uint8_t)(((uint32_t)velocity * 15u + 32767u) / 65535u);
            sc__pcm_start(&v->pcm, hit, SC_PCM_HELD4, (float)v->sr, velocity, macros);
        }
        return;
    }
    const quad_patch *p = v->p = fx ? &fx->p : patch_for(role);
    const uint32_t strike = ((uint32_t)velocity * 15u + 32767u) / 65535u;
    v->strike = (uint8_t)(strike < 1u ? 1u : strike);
    v->level = p->gain;
    if (p->source == SRC_ROUND)
        while (v->pitch > ROUND_TOP) /* the fastest clock there is */
            v->pitch = (uint8_t)(v->pitch - 12);
    v->key = v->pitch;
    v->base = phase_inc(pitch_hz(v->key), v->sr);
    v->slide = p->slide_semi;
    v->slide_mul = fall_factor(p->slide_ms);
    if (SC_FX_TIMED(role))
        v->span = 2u * v->sr;
    v->lfsr = 0x7FFFu;
    v->raw = v->pitch < p->raw;
    v->clock[0] = p->hit ? noise_clock(p->hit_hz, v->sr) : 0u;
    v->stage = p->climb ? STAGE_CLIMB : STAGE_FALL;
    v->vol = p->climb ? 0 : 15;
    apply_shape(v);
    v->wait = v->step;
}

/* The note is over: let it come back quietly, at most twice, or end. */
static void finish(quad_voice *v)
{
    const float full = v->echoes == 0 ? 7.0f : 3.5f;
    const int vol = (int)(full * v->macros[SC_MACRO_SPACE] + 0.5f);
    v->vol = 0;
    if (vol < 1 || v->echoes == 2) {
        v->stage = STAGE_DONE;
        return;
    }
    v->echoes++;
    v->repeat_vol = (uint8_t)vol;
    v->stage = STAGE_WAIT;
    v->wait = REPEAT_GAP;
}

static void quad_note_off(void *vs)
{
    quad_voice *v = (quad_voice *)vs;
    if (v->fx)
        return;
    if (v->d) {
        if (v->pitch == SC_BAND_DV_HH_OPEN)
            v->len[0] = v->len[1] = 1; /* over at the next tick */
        return;
    }
    if (v->stage > STAGE_FALL)
        return;
    v->stage = STAGE_RELEASE;
    v->wait = v->p->release > 0 ? (uint16_t)v->p->release : 1u;
}

static void quad_set_span(void *vs, uint32_t frames)
{
    ((quad_voice *)vs)->span = frames;
}

static void quad_set_glide(void *vs, float semis, uint32_t frames)
{
    quad_voice *v = (quad_voice *)vs;
    if (v->d || v->fx)
        return;
    v->slide = semis;
    v->slide_mul = sc__glide_rate(semis, (float)frames * (float)SEQ_HZ / (float)v->sr);
}

static void quad_set_macro(void *vs, uint8_t macro, float value)
{
    quad_voice *v = (quad_voice *)vs;
    if (macro >= SC_MACROS || v->d) /* a drum hit keeps the macros it started with */
        return;
    v->macros[macro] = unit(value);
    if (macro == SC_MACRO_SHAPE)
        apply_shape(v);
}

/* ---- One tick -------------------------------------------------------------------------- */

static bool run_down(quad_voice *v)
{
    if (v->wait > 0)
        v->wait--;
    return v->wait == 0;
}

/* One tick of the sequencer: the envelope counts. */
static void clock_level(quad_voice *v)
{
    const quad_patch *p = v->p;
    switch (v->stage) {
    case STAGE_CLIMB:
        v->vol = (uint8_t)(v->seq >= p->climb ? 15u : 15u * v->seq / p->climb);
        if (v->seq >= p->climb)
            v->stage = STAGE_FALL;
        break;
    case STAGE_FALL:
        if (p->repeat && v->strikes < 3 && v->seq % p->repeat == 0) {
            v->vol = (uint8_t)(15u >> ++v->strikes);
            v->wait = v->step;
        } else if (v->vol > v->sustain ? v->step : v->tail) {
            if (run_down(v)) {
                const int by = p->by ? p->by : 1;
                const int to = v->vol > v->sustain && v->vol - by < v->sustain ? v->sustain : v->vol - by;
                v->vol = (uint8_t)(to > 0 ? to : 0);
                v->wait = v->vol > v->sustain ? v->step : v->tail;
            }
        }
        if (v->length && v->seq >= v->length)
            v->vol = 0;
        if (v->vol == 0 && (!p->repeat || v->strikes == 3))
            finish(v);
        break;
    case STAGE_RELEASE:
        if (run_down(v)) {
            const int by = p->release < 0 ? -p->release : 1;
            v->vol = (uint8_t)(v->vol > by ? v->vol - by : 0);
            v->wait = p->release > 0 ? (uint16_t)p->release : 1u;
        }
        if (v->vol == 0)
            finish(v);
        break;
    case STAGE_WAIT:
        if (run_down(v)) {
            v->vol = v->repeat_vol;
            v->wait = REPEAT_STEP;
            v->stage = STAGE_REPEAT;
        }
        break;
    case STAGE_REPEAT:
        if (run_down(v)) {
            v->wait = REPEAT_STEP;
            if (--v->vol == 0)
                finish(v);
        }
        break;
    default:
        break;
    }
}

/* One frame of the program: duty or wave, arpeggio, vibrato. */
static void run_frame(quad_voice *v)
{
    static const float vib[10] = { 0.0f, 0.59f, 0.95f, 0.95f, 0.59f, 0.0f, -0.59f, -0.95f, -0.95f, -0.59f };
    const quad_patch *p = v->p;
    const uint32_t f = v->frame;
    const float motion = v->macros[SC_MACRO_MOTION], tone = v->macros[SC_MACRO_TONE];

    int arp = 0;
    if (p->arps > 1 && !(v->arping && p->arp_loop))
        arp = p->arp[p->arp_loop ? f % p->arps : f < p->arps ? f : p->arps - 1u];
    while (v->key + arp > (p->source == SRC_ROUND ? ROUND_TOP : 115) && arp > 0)
        arp -= 12;
    v->bend = (float)arp;
    if (f > 15u) {
        const uint32_t into = f - 15u;
        const float depth = (p->vib + p->vib_motion * motion) * (into < 18u ? (float)into * (1.0f / 18.0f) : 1.0f);
        v->bend += depth * vib[into % 10u];
    }

    uint32_t each = p->seq_frames;
    if (p->seq_loop != STAY)
        each = (uint32_t)((float)each * (1.0f - 0.6f * motion) + 0.5f);
    uint32_t k = f / (each ? each : 1u) + (v->strike < 9 ? p->soft : 0u);
    if (k >= p->seqs)
        k = p->seq_loop == STAY ? p->seqs - 1u : p->seq_loop + (k - p->seq_loop) % (uint32_t)(p->seqs - p->seq_loop);
    int place = p->seq[k];
    if (SC_FX_TIMED(v->fx))
        place = v->place;
    const float up = (tone - p->tone_mid) / (1.0f - p->tone_mid);
    if (p->source == SRC_PULSE) {
        place = tone < 0.67f * p->tone_mid ? (place == D50 ? D50 : place == D12 ? D25 : D50)
              : up >= 0.7f ? D12 : up >= 0.35f ? (place == D50 ? D25 : D12) : place;
        if (v->strike <= SOFT_STRIKE && !p->soft && !v->fx && place < D50)
            ++place; /* a soft one is a step rounder, where the patch does not say how */
        v->duty = (uint8_t)place;
        return;
    }
    if (p->source == SRC_ROUND)
        return;
    place += tone < p->tone_mid ? -(int)((1.0f - tone / p->tone_mid) * 2.0f + 0.5f) : (int)(up * 3.0f + 0.5f);
    place = place < 0 ? 0 : place > QUAD_ROW_LEN - 1 ? QUAD_ROW_LEN - 1 : place;
    /* A slide from above is heard: the wave is one for where the note is now, not where it lands. */
    const float room = 0.45f * TURN / (float)bent(v->base, (float)arp + v->climbed + (v->slide > 0.0f ? v->slide : 0.0f));
    while (place > 0 && (float)k_quad_top[p->row * QUAD_ROW_LEN + place] > room)
        --place;
    v->next = (uint8_t)(p->row * QUAD_ROW_LEN + place);
}

/* SRC_ROUND: how far its edges are rounded each way, in clocks: a sample and a half, or more where Tone wants
 * it duller. That takes level, all of these partials being equally loud; the return value makes up
 * for what Tone took, and only for that: high up the pitch alone rounds them more than Tone asks, and
 * then Tone takes and gives nothing. */
static float round_edges(quad_voice *v)
{
    const float own = 1.5f * (float)v->inc * ((float)QUAD_ROUND / TURN);
    const float asked = macro_line(v->macros[SC_MACRO_TONE], v->p->tone_mid, 8.0f, 3.0f, 1.5f);
    v->width = own > asked ? own : asked;
    /* The power of a triangle this wide, against the width the note has where Tone is neutral. */
    const float lost = own > 3.0f ? 4.5f * (v->width / own) : 1.5f * v->width;
    float root = 0.5f * (1.0f + lost); /* its square root: lost is 2 to 12 */
    for (int k = 0; k < 4; ++k)
        root = 0.5f * (root + lost / root);
    return root;
}

/* Over the coming tick. What rounding leaves of a level that should be 0 is taken off first. */
static void ramp(float *step, float *amp, float to)
{
    if (*amp < 1.0e-6f && *amp > -1.0e-6f)
        *amp = 0.0f;
    *step = (to - *amp) * (1.0f / (float)QUAD_TICK);
}

static void quad_set_arp(void *vs, int8_t semi)
{
    quad_voice *v = (quad_voice *)vs;
    if (v->d)
        return;
    int key = v->pitch + semi;
    while (key > (v->p->source == SRC_ROUND ? ROUND_TOP : 127))
        key -= 12;
    v->arping = 1;
    v->key = (uint8_t)(key < 0 ? 0 : key);
    v->base = phase_inc(pitch_hz(v->key), v->sr);
    v->raw = v->key < v->p->raw;
    run_frame(v); /* the same frame again: only the note is another */
    v->inc = bent(v->base, v->bend + v->slide + v->climbed);
    if (v->p->source == SRC_ROUND)
        (void)round_edges(v);
}

static void note_tick(quad_voice *v, uint32_t seq)
{
    static const float duty_gain[4] = { 1.3f, 1.1f, 1.0f, 1.1f };
    const quad_patch *p = v->p;
    const uint32_t frame = (uint32_t)((uint64_t)v->age * QUAD_TICK * FRAME_HZ / v->sr);
    sc_fx_now now = { 0.0f, 0.0f, 1.0f, 1.0f };
    if (SC_FX_TIMED(v->fx)) { /* no envelope and no slide; on zero at the last tick that ends within the span */
        sc__fx_at(&k_fx[v->fx - SC_VOICE_FX].ride, (v->age + 1u) * QUAD_TICK, v->span > QUAD_TICK ? v->span - QUAD_TICK : 0u,
                  v->sr, &now);
        v->climbed = now.semi;
        v->place = (uint8_t)(now.open + 0.5f);
        v->vol = (uint8_t)(now.level * 15.0f + 0.5f);
        if (v->vol < 1) v->vol = 1;
        if (now.land <= 0.0f) v->stage = STAGE_DONE;
    } else if (v->seq < seq) {
        while (v->seq < seq) {
            v->seq++;
            clock_level(v);
            v->slide = v->slide_mul < 0.0f ? sc__glide_next(v->slide, v->slide_mul) : v->slide * v->slide_mul;
        }
        if (v->slide < 0.01f && v->slide > -0.01f) v->slide = 0.0f;
    }
    if (v->age == 0 || frame != v->frame) {
        v->frame = frame;
        run_frame(v);
        if (v->age == 0)
            v->wave = v->next;
    }
    if (p->coarser || v->hardware)
        v->next_bits = (uint8_t)(v->vol >= 11 ? 0 : v->vol >= 6 ? 1 : 2);
    if (v->age == 0)
        v->bits = v->next_bits;
    v->inc = bent(v->base, v->bend + v->slide + v->climbed);
    v->hitting = p->hit > v->seq;
    float to = v->level;
    if (p->source == SRC_WAVE)
        to *= coarse(v->vol) * (float)v->strike * (1.0f / 15.0f);
    else if (p->source == SRC_ROUND)
        to *= (float)((v->vol * v->strike + 7) / 15) * (1.0f / 15.0f) *
              round_edges(v);
    else
        to *= (float)((v->vol * v->strike + 7) / 15) * (1.0f / 15.0f) * duty_gain[v->duty];
    if (SC_FX_TIMED(v->fx))
        to *= now.land;
    ramp(&v->amp_step[0], &v->amp[0], to);
    v->landing = v->stage == STAGE_DONE;
}

/* The level table of a drum: 0..1 after `at` of `len` ticks. */
static float drum_level(uint32_t at, uint32_t attack, uint32_t hold, uint32_t len, int curve)
{
    if (at >= len)
        return 0.0f;
    if (at < attack)
        return (float)(at + 1u) / (float)attack;
    if (at <= attack + hold)
        return 1.0f;
    const float y = 1.0f - (float)(at - attack - hold) / (float)(len - attack - hold);
    float e = y;
    for (int k = 1; k < curve; ++k)
        e *= y;
    return e;
}

static void drum_tick(quad_voice *v, uint32_t seq)
{
    const quad_drum *d = v->d;
    for (; v->seq < seq; v->seq++)
        v->slide *= v->slide_mul;
    v->inc = bent(v->base, v->slide);
    const sc_onset *o = sc__onset(v->onset);
    const bool striking = seq < o->count; /* the strokes of a clap: the decay comes after them */
    v->second = d->then_clock > 0.0f && seq >= (uint32_t)o->count + ms_ticks(d->then_ms);
    int vol[2];
    vol[0] = (int)(drum_level(seq, 0, d->body_hold, v->len[0], d->body_curve) * 15.0f + 0.5f);
    vol[1] = striking ? o->level[seq] : (int)(drum_level(seq - o->count, d->noise_attack, d->noise_hold, v->len[1], d->noise_curve) * 15.0f + 0.5f);
    ramp(&v->amp_step[0], &v->amp[0], v->level * d->body_level *
         (d->body == BODY_WAVE ? coarse(vol[0]) : (float)vol[0] * (1.0f / 15.0f)));
    ramp(&v->amp_step[1], &v->amp[1], v->level * d->noise_level * (float)vol[1] * (1.0f / 15.0f));
    v->landing = !striking && vol[0] == 0 && vol[1] == 0;
}

/* ---- Channels -------------------------------------------------------------------------- */

static float square(float x) { return x * x; }

/* Free of DC at any duty. Returns where the phase stands. */
static uint32_t run_pulse(float *x, uint32_t n, uint32_t p, uint32_t inc, uint8_t duty, float *level, float step)
{
    float amp = *level;
    static const uint32_t widths[4] = { 1u << 29, 1u << 30, 1u << 31, 3u << 30 };
    const uint32_t width = widths[duty & 3u];
    const float inv = 1.0f / (float)inc, dc = (float)width * (2.0f / TURN) - 1.0f;
    for (uint32_t i = 0; i < n; ++i, p += inc) {
        const uint32_t q = p - width;
        float y = (p < width ? 1.0f : -1.0f) - dc;
        if (p < inc)
            y -= square(1.0f - (float)p * inv);
        else if (0u - p < inc)
            y += square(1.0f - (float)(0u - p) * inv);
        if (q < inc)
            y += square(1.0f - (float)q * inv);
        else if (0u - q < inc)
            y -= square(1.0f - (float)(0u - q) * inv);
        amp += step;
        x[i] += y * amp;
    }
    *level = amp;
    return p;
}

/* The 32 steps as they are when the channel has shifted `bits` of the 4 out; still free of DC. */
static void shifted(int16_t *to, const int16_t *w, int bits)
{
    int lo = w[0], sum = 0;
    for (int i = 1; i < 32; ++i)
        lo = w[i] < lo ? w[i] : lo;
    for (int i = 0; i < 32; ++i) {
        to[i] = (int16_t)(((w[i] - lo) / 32) >> bits << bits);
        sum += to[i];
    }
    for (int i = 0; i < 32; ++i)
        to[i] = (int16_t)(32 * to[i] - sum);
}

/* The 32 steps. Every edge less than a sample away is rounded; at a high note there are several. */
static uint32_t run_wave(quad_voice *v, float *x, uint32_t n, uint32_t p, uint32_t inc, float *level, float step)
{
    float amp = *level;
    int16_t less[32];
    const int16_t *w = k_quad_wave[v->wave];
    float g = k_quad_gain[v->wave];
    const float inv = 1.0f / (float)inc;
    const uint32_t near = v->raw ? 0u : inc; /* an edge this close is rounded */
    if (v->bits) {
        shifted(less, w, v->bits);
        w = less;
    }
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t k = p >> 27, since = p & (STEP - 1u);
        float y = (float)w[k];
        if (since < near) {
            uint32_t j = k;
            for (uint32_t e = since; e < inc; e += STEP, --j)
                y -= 0.5f * (float)(w[j & 31u] - w[(j - 1u) & 31u]) * square(1.0f - (float)e * inv);
        }
        if (STEP - since < near) {
            uint32_t j = k;
            for (uint32_t e = STEP - since; e < inc; e += STEP, ++j)
                y += 0.5f * (float)(w[(j + 1u) & 31u] - w[j & 31u]) * square(1.0f - (float)e * inv);
        }
        amp += step;
        x[i] += y * g * amp;
        const uint32_t was = p;
        p += inc;
        if (((was ^ p) & HALF) && (v->wave != v->next || v->bits != v->next_bits) &&
            (p < was || v->next < ROW_SYNC * QUAD_ROW_LEN)) {
            v->wave = v->next;
            v->bits = v->next_bits;
            w = k_quad_wave[v->wave];
            g = k_quad_gain[v->wave];
            if (v->bits) {
                shifted(less, w, v->bits);
                w = less;
            }
        }
    }
    *level = amp;
    return p;
}

/* The loop summed up twice, `at` in it: inside a clock a parabola. */
static float round_area(uint32_t at)
{
    const uint64_t place = (uint64_t)at * QUAD_ROUND;
    const uint32_t k = (uint32_t)(place >> 32);
    const float in = (float)(uint32_t)place * (1.0f / TURN);
    const float half = (k_quad_round[k] ? 0.5f : -0.5f) - 0.5f / (float)QUAD_ROUND;
    return k_quad_area[k] + in * (k_quad_sum[k] + in * half);
}

/* The 7-bit register in tune: 127 clocks to a cycle, free of DC. What a sample gets is the loop under a
 * triangle that reaches `reach` clocks each way, more than a sample: as if every edge were rounded that
 * far. Taken from the double sum, so any pitch costs the same. */
static uint32_t run_round(float *x, uint32_t n, uint32_t p, uint32_t inc, float reach, float *level, float step)
{
    float amp = *level;
    const uint32_t r = (uint32_t)(reach * (TURN / (float)QUAD_ROUND));
    const float inv = 1.0f / (reach * reach);
    for (uint32_t i = 0; i < n; ++i, p += inc) {
        const float y = (round_area(p + r) - 2.0f * round_area(p) + round_area(p - r)) * inv;
        amp += step;
        x[i] += y * amp;
    }
    *level = amp;
    return p;
}

/* The register, averaged over each sample: clocks may be faster than the sample rate. */
static void run_noise(quad_voice *v, float *x, uint32_t n, uint32_t inc, bool shorter, float *level, float step)
{
    float amp = *level;
    uint32_t r = v->lfsr, at = v->noise_at;
    const float inv = 1.0f / (float)inc;
    float bit = r & 1u ? -1.0f : 1.0f;
    for (uint32_t i = 0; i < n; ++i) {
        uint32_t need = inc, part = NOISE_ONE - at;
        float sum = 0.0f;
        while (need >= part) {
            sum += bit * (float)part;
            need -= part;
            at = 0;
            part = NOISE_ONE;
            const uint32_t in = (r ^ (r >> 1)) & 1u;
            r = (r >> 1) | (in << 14);
            if (shorter)
                r = (r & ~0x40u) | (in << 6);
            bit = r & 1u ? -1.0f : 1.0f;
        }
        sum += bit * (float)need;
        at += need;
        amp += step;
        x[i] += sum * inv * amp;
    }
    *level = amp;
    v->lfsr = (uint16_t)r;
    v->noise_at = at;
}

/* ---- Hardware mode ----------------------------------------------------------------------
 *
 *  - Every wave loses its low bits when the channel turns it down, not only those whose patch asks for it,
 *    and so does a sampled drum: a softer hit has 8 levels or 4 instead of 16.
 *  - A channel's converter has no zero in the middle. It counts up from the bottom, so the louder a
 *    note, the further its wave stands off the line, and the capacitor at the output pulls it back in
 *    a few milliseconds. That is the knock at the start of each note and at each step of a fade. LIFT is
 *    how much of it there is: all of it would be 1, and would cost half the headroom.
 * There is no filter behind it to speak of and no more grit than this: the 16 levels are here anyway. */
#define LIFT 0.35f

/* One channel: its level at the start of the span, stepped as the channel itself does it. Two added up first
 * would round another way in another block. */
static void lift(float *x, uint32_t n, float level, float step)
{
    for (uint32_t i = 0; i < n; ++i) {
        level += step;
        x[i] += level * LIFT;
    }
}

/* Renders inside one tick, n <= QUAD_TICK. */
static void quad_run(quad_voice *v, float *buf, uint32_t n)
{
    float x[QUAD_TICK] = { 0.0f };
    const quad_drum *d = v->d;
    float *amp = v->amp;
    const float *step = v->amp_step;
    const bool silent = amp[0] == 0.0f && step[0] == 0.0f;
    if (v->hardware) {
        lift(x, n, amp[0], step[0]);
        if (d)
            lift(x, n, amp[1], step[1]);
    }
    if (d && v->len[1] > 0)
        run_noise(v, x, n, v->clock[v->second], (v->second ? d->then_reg : d->reg) != 0, &amp[1], step[1]);
    if (v->hitting) {
        run_noise(v, x, n, v->clock[0], v->p->hit_short != 0, &amp[0], step[0]);
    } else if (silent) { /* between a note and its repeat, or a drum without a body */
        v->phase += v->inc * n;
        v->wave = v->next;
        v->bits = v->next_bits;
    } else if (!d && v->p->source == SRC_ROUND) {
        v->phase = run_round(x, n, v->phase, v->inc, v->width, &amp[0], step[0]);
    } else if (d ? d->body == BODY_WAVE : v->p->source == SRC_WAVE) {
        v->phase = run_wave(v, x, n, v->phase, v->inc, &amp[0], step[0]);
    } else {
        v->phase = run_pulse(x, n, v->phase, v->inc, v->duty, &amp[0], step[0]);
    }
    for (uint32_t i = 0; i < n; ++i)
        buf[i] += x[i];
    v->last_out = x[n - 1];
}

static bool quad_render(void *vs, float *buf, uint32_t frames)
{
    quad_voice *v = (quad_voice *)vs;
    float *const start = buf;
    uint32_t left = frames;
    if (v->is_pcm && !v->ended) {
        v->ended = !sc__pcm_render(&v->pcm, buf, frames, &v->last_out);
        left = 0;
    }
    while (left > 0 && !v->ended) {
        if (v->left == 0) {
            if (v->landing) { /* the last ramp has reached zero */
                v->ended = 1;
                v->last_out = 0.0f;
                break;
            }
            const uint32_t seq = (uint32_t)((uint64_t)v->age * QUAD_TICK * SEQ_HZ / v->sr);
            if (v->d)
                drum_tick(v, seq);
            else
                note_tick(v, seq);
            v->age++;
            v->left = QUAD_TICK;
        }
        const uint32_t n = left < v->left ? left : v->left;
        quad_run(v, buf, n);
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

static bool quad_out(void *vs, float *buf, uint32_t frames)
{
    quad_voice *v = (quad_voice *)vs;
    if (!v->hardware || !v->is_pcm || v->strike >= 11)
        return quad_render(vs, buf, frames);
    const float steps = v->strike >= 6 ? 4.0f : 2.0f; /* each way */
    const float gain = v->pcm.gain, up = gain > 0.0f ? steps / gain : 0.0f, down = gain / steps;
    bool more;
    do {
        float x[SC_CHUNK];
        const uint32_t n = frames < SC_CHUNK ? frames : SC_CHUNK;
        memset(x, 0, sizeof x);
        more = quad_render(vs, x, n);
        for (uint32_t i = 0; i < n; ++i) {
            const float at = x[i] * up;
            buf[i] += (float)(int32_t)(at >= 0.0f ? at + 0.5f : at - 0.5f) * down;
        }
        buf += n;
        frames -= n;
    } while (more && frames > 0);
    return more;
}

static void quad_set_hardware(void *vs, bool on)
{
    ((quad_voice *)vs)->hardware = on ? 1u : 0u;
}

const sc_engine_api sc_quad_engine = {
    "quad",
    sizeof(quad_voice),
    1,
    SC__CHAR_QUAD,
    quad_voice_init,
    quad_note_on,
    quad_note_off,
    quad_set_macro,
    quad_out,
    quad_set_hardware,
    quad_set_span,
    quad_set_glide,
    quad_set_arp
};

/* ---- Native character: the way out ----------------------------------------------------
 *
 * What stands behind the four channels: a small amplifier that bends a little, and more to one side
 * than to the other, which is the buzz of a chord; and the capacitor at the output, a high-pass
 * low enough to leave a bass alone. */
#define HP_CUTOFF_HZ  28.0f
#define HEADROOM      1.5f      /* the bend is flat at this level */
#define LEAN          0.10f

typedef struct quad_char {
    float pole, rest;
    float x1, y1;
} quad_char;

_Static_assert(sizeof(quad_char) <= SC_CHAR_STATE_MAX, "character state too large");

/* Slope 1 at 0, flat at +-1 from +-1.5 on. */
static float soft(float x)
{
    if (x > 1.5f) return 1.0f;
    if (x < -1.5f) return -1.0f;
    return x - x * x * x * (4.0f / 27.0f);
}

static void quad_char_init(void *cs, uint32_t sample_rate)
{
    quad_char *c = (quad_char *)cs;
    memset(c, 0, sizeof *c);
    c->pole = 1.0f - 6.2831853f * HP_CUTOFF_HZ / (float)sample_rate;
    c->rest = soft(LEAN);
}

static void quad_char_process(void *cs, float *buf, uint32_t frames)
{
    quad_char *c = (quad_char *)cs;
    const float pole = c->pole, rest = c->rest;
    float x1 = c->x1, y1 = c->y1;
    for (uint32_t i = 0; i < frames; ++i) {
        const float x = (soft(buf[i] * (1.0f / HEADROOM) + LEAN) - rest) * HEADROOM;
        y1 = x - x1 + pole * y1;
        x1 = x;
        buf[i] = y1;
    }
    c->x1 = x1;
    c->y1 = y1;
}

const sc_character_api sc_quad_character = {
    "quad native",
    sizeof(quad_char),
    quad_char_init,
    quad_char_process,
    NULL /* set_hardware: it is what stood behind that chip already */
};
