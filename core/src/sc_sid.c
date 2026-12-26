/* Three-oscillator engine: a voice in the manner of a 6581/8580.
 *
 *   osc 1 --+
 *   osc 2 --+-- filtered --> soft clip > multimode filter --+--> level envelope --> out
 *   osc 3 --+-- direct -------------------------------------+
 *
 *  - Oscillators: triangle, saw, pulse of any width, noise, three combined waveforms, and saw or
 *    pulse hard-synced to, or a triangle ring-modulated by, the oscillator before it (1 follows
 *    3). An oscillator goes through the filter or around it, as on the chip.
 *  - Level envelope: the chip's own. Eight bits, a linear attack, and a decay and release that
 *    count down at a rate which halves at fixed levels: a curve of straight pieces.
 *  - Filter: two poles; low, band and high outputs that add up; sixteen steps of resonance and a
 *    cutoff that moves in steps of 1/24 octave. Its input and its band integrator bend
 *    softly and a little unevenly, so it growls when pushed and its resonance never runs away.
 *  - The chip has one filter for all three voices. Here each note has its own, or a chord could
 *    not be struck twice in a row without its filter closing on the notes that ring. What the
 *    shared path adds, voices bending each other, is left to the native character: the seat's
 *    sum goes through one more soft clip and the roll-off of an output stage.
 *  - The playing tricks of the time are part of a patch and run on a 50 Hz frame counted from
 *    note on: octave arpeggios, a first moment of noise, pulse width that never stands still.
 *    An arpeggio of the patch holds octaves, or an open fifth: it does not know the chord.
 *  - A chord on one voice (sc_arp.h) steps the oscillators together, each at its own distance. Phases,
 *    envelopes and the filter go on; the filter stays where the lowest note puts it, since its cutoff was
 *    one register and the players of the time left it alone. A looping arpeggio of the patch gives way.
 *  - A patch may give oscillator 1 a program: up to eight frames, each with a waveform, a width,
 *    a pitch and a way through or around the filter, played once or round and round. That is how
 *    one voice of the chip was a snare for three frames and a bass for the rest of the note.
 *
 * Aliasing: saw, pulse, sync resets and ring flips have their edges corrected (polyBLEP); the
 * combined waves come band limited from a table (sc_sid_waves.h). The plain triangle is left as
 * it is, its folded partials being 40 dB down and more. Noise is a shift register read as it is:
 * its grit, the steps of envelope and cutoff, and what the soft clip adds are the character.
 *
 * Everything that moves does so on a tick of SID_TICK samples counted from note on and ramps in
 * between, so nothing depends on the block size. Every note starts from the same state. A note
 * that takes over a held one fades it out and, where the patch says so, glides from its pitch;
 * only that pitch is read. Instruments and extra kits: sc_sid_bank.h.
 *
 * Macros, each neutral at the seat's default patch value:
 *   Tone    filter cutoff
 *   Shape   long to short: decay, filter envelope and sustain, and the pulses get thinner
 *   Motion  pulse width, detune, vibrato and the slow wave on the filter
 *   Space   longer release, and a tail that stays open
 * The drum kit reads them as the other kits do; see "Drum kit".
 *
 * No libm: pitch and cutoff use sid_exp2, the filter's tangent is a ratio of polynomials.
 */
#include "sc_internal.h"
#include "sc_chip.h" /* SC__CHAR_SID */
#include "sc_sid.h"
#include "sc_sid_waves.h"
#include "sc_fx.h"
#include "sc_glide.h"
#include "sc_pcm.h"
#include "sc_perc.h"
#include "band_tables.h" /* sc_band_drum_voice: the ids a drums seat receives */

#include <string.h>

#define SID_TICK      32        /* samples per control tick */
#define SID_OSCS      3
#define FRAME_HZ      50.0f     /* arpeggio steps */
#define DECLICK_S     0.002f
#define RELEASE_MAX_S 2.2f      /* full scale to nothing */
#define FALL_COUNTS   756.0f    /* envelope counts from 255 to 0, see env_fall */
#define CUT_STEPS     24.0f     /* per octave */
#define SEMI_TO_LIN   0.057762265f   /* ln 2 / 12 */
#define CENT_TO_LIN   0.00057762265f
#define PI_F          3.14159265f
#define HALF          0x80000000u
#define NOISE_MAX     (1u << 29) /* two clocks of the register a sample: bounds the work */
#define UNIT          (1.0f / 2147483648.0f)
#define TURN          4294967296.0f

/* ---- Patches ----------------------------------------------------------------------- */

typedef enum {
    OSC_OFF = 0, OSC_TRI, OSC_SAW, OSC_PULSE, OSC_NOISE,
    OSC_TRI_SAW, OSC_PULSE_TRI, OSC_PULSE_SAW,  /* combined, the pulse at 50 % */
    OSC_RING,                                   /* triangle turned over by the one before */
    OSC_SYNC_SAW, OSC_SYNC_PULSE                /* starts over with the one before */
} sid_wave;

enum { LOW = 1, BAND = 2, HIGH = 4 }; /* filter outputs */
enum { THRU = 0, AROUND = 1 };        /* the filter */
enum { OF_NOTE = 0, OF_KEY = 1 };     /* what a frame's pitch counts from: the note, or key 0 */

#define SID_FRAMES 8

/* One frame of oscillator 1's program. */
typedef struct sid_frame {
    uint8_t wave;               /* sid_wave */
    uint8_t width;              /* pulse width in percent, 0: the moving one of the patch */
    int8_t  semi;
    uint8_t from;               /* OF_NOTE, OF_KEY */
    uint8_t around;
    uint8_t level;              /* percent of the oscillator's, 0: all of it */
} sid_frame;

typedef struct sid_osc {
    uint8_t wave;               /* sid_wave */
    uint8_t around;             /* 1: not through the filter */
    float   level;              /* 0: silent, but still leads a sync or ring */
    float   semi, cents;        /* against the note; the cents grow with Motion */
} sid_osc;

typedef struct sid_patch {
    sid_osc osc[SID_OSCS];
    float   level;
    float   pw, pw_sway, pw_motion, pw_hz; /* pulse width, its sway, more of it at Motion 1 */
    float   attack_ms, decay_ms;           /* full scale, all the way: 1/e after a fifth of it */
    uint8_t sustain;                       /* 0..15 */
    float   release_ms;
    float   cut, cut_key, cut_vel; /* octaves above 1 kHz at pitch 60; per octave; soft to hard */
    uint8_t res;                   /* 0..15 */
    uint8_t mode;                  /* LOW | BAND | HIGH */
    float   drive;                 /* into the filter */
    float   env_oct, env_attack_ms, env_ms, env_hold; /* filter envelope; where it comes to rest */
    float   lfo_hz, lfo_delay_s;
    float   lfo_cut, lfo_cut_motion;       /* octaves; added at Motion 1 */
    float   vib, vib_motion;               /* semitones; added at Motion 1 */
    float   spread;                        /* the cents grow by this factor at Motion 1 */
    float   sync_semi, sync_motion;        /* synced oscillators: by the filter envelope, the LFO */
    float   slide_semi, slide_ms;          /* pitch at the start, settling on the note */
    float   glide_ms;                      /* time constant from a held note, 0 = none */
    uint8_t tick_wave;                     /* oscillator 1 begins as this for tick_ms */
    float   tick_ms, tick_semi;
    int8_t  arp[4];                        /* semitones, one per frame */
    uint8_t arps, arp_loop;                /* 0 or 1 = none; go round, or stay on the last */
    float   tone_mid, shape_mid;           /* neutral values; 0 = the engine lacks it */
    sid_frame frame[SID_FRAMES];           /* oscillator 1 before it settles on its own wave, */
    uint8_t frames, frame_loop;            /* or, with frame_loop, for the whole note */
    float   lead_semi, lead_motion;        /* leaders of level 0: by the filter envelope, the LFO */
} sid_patch;

/* The level envelope: an 8-bit count. */
typedef struct sid_env {
    float   part;   /* fraction of a count left over */
    uint8_t level, wait;
} sid_env;

typedef struct sid_voice {
    const sid_patch       *p;   /* a note, or */
    const struct sid_drum *d;   /* a drum hit */
    float    sr;
    float    last_out;          /* last sample this voice added to the mix */
    float    declick, declick_step;
    union {
        struct {
            uint32_t phase[SID_OSCS], inc[SID_OSCS]; /* inc at the nominal pitch */
            uint32_t now[SID_OSCS];     /* in this tick */
            uint32_t width[SID_OSCS];
            float    carry[SID_OSCS];   /* edge correction owed to the next sample */
        };
        sc_pcm_voice pcm;       /* a sampled drum */
    };
    uint32_t lfsr[2];           /* oscillator 1, and the others */
    uint32_t tick_phase, tick_inc; /* oscillator 1 off the note's pitch; tick_inc 0: on it */
    sid_env  env[2];            /* the second only for the body of a drum */
    float    up, down, off;     /* counts per tick: attack, decay, release (drum: each decay) */
    float    out, out_step;     /* level behind the filter, ramping */
    float    dir, dir_step;     /* and around it */
    float    s1, s2;            /* filter integrators */
    float    c[3], c_step[3];   /* filter coefficients, ramping */
    float    level;             /* velocity included */
    float    cut;               /* octaves above 1 kHz before anything that moves */
    float    env_up, env_fall, env_mul;
    float    lfo, sway;         /* cycles */
    float    slide;             /* semitones away from the note */
    union {
        float    slide_mul;
        uint32_t span;          /* a timed effect, which has no slide: frames in all */
    };
    uint32_t age;               /* ticks since note on */
    int16_t  cut_step;          /* where the filter stands */
    uint16_t macros[SC_MACROS];
    uint16_t velocity;
    uint8_t  wave[SID_OSCS];    /* in this tick */
    uint8_t  pitch, role;
    uint8_t  sustain;           /* 0..255 */
    uint8_t  left;              /* samples left in this tick */
    uint8_t  falling, released, landing, ended;
    uint8_t  is_pcm;
    uint8_t  hardware;          /* its oscillators go through the uneven converter */
    uint8_t  frame;             /* of the program, from 1; 0 = none, or over */
    uint8_t  arping;            /* the note is a whole chord, */
    int8_t   arp;               /* and stands this many semitones above pitch */
} sid_voice;

_Static_assert(sizeof(sid_voice) <= SC_VOICE_STATE_MAX, "voice state too large");

#define O(wave, lvl, semi, cents)      { OSC_##wave, THRU, lvl, semi, cents }
#define O_AROUND(wave, lvl, semi, cents) { OSC_##wave, AROUND, lvl, semi, cents }

static const sid_patch k_patch[SC_SEAT_ROLE_COUNT] = {
    /* Two pulses whose widths walk against each other, and a filter that opens on the strike. */
    [SC_SEAT_CHORDS] = {
        .osc = { O(PULSE, 1.0f, 0.0f, -5.0f), O(PULSE, 1.0f, 0.0f, 5.0f) },
        .level = 0.448f, .pw = 0.42f, .pw_sway = 0.12f, .pw_motion = 0.25f, .pw_hz = 0.55f,
        .attack_ms = 4.0f, .decay_ms = 2600.0f, .sustain = 9, .release_ms = 300.0f,
        .cut = 1.1f, .cut_key = 0.4f, .cut_vel = 1.2f, .res = 4, .mode = LOW, .drive = 0.8f,
        .env_oct = 1.6f, .env_ms = 260.0f, .lfo_hz = 0.4f, .lfo_cut_motion = 0.5f, .spread = 1.6f,
        .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Saw and pulse into a resonant low-pass that snaps shut; a triangle holds the bottom. */
    [SC_SEAT_BASS] = {
        .osc = { O(SAW, 0.9f, 0.0f, 0.0f), O(PULSE, 0.8f, 0.0f, 6.0f),
                 O_AROUND(TRI, 0.8f, 0.0f, 0.0f) },
        .level = 0.42f, .pw = 0.35f, .pw_sway = 0.10f, .pw_motion = 0.2f, .pw_hz = 0.8f,
        .attack_ms = 2.0f, .decay_ms = 1500.0f, .sustain = 9, .release_ms = 90.0f,
        .cut = -0.7f, .cut_key = 0.5f, .cut_vel = 1.4f, .res = 9, .mode = LOW, .drive = 1.1f,
        .env_oct = 2.5f, .env_ms = 110.0f, .lfo_hz = 3.0f, .lfo_cut_motion = 1.0f, .spread = 1.0f,
        .glide_ms = 26.0f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* A narrow pulse with an octave on top, gone before the next 16th. */
    [SC_SEAT_ARP] = {
        .osc = { O(PULSE, 1.0f, 0.0f, 0.0f), O(PULSE, 0.5f, 12.0f, 4.0f) },
        .level = 0.57f, .pw = 0.28f, .pw_sway = 0.06f, .pw_motion = 0.2f, .pw_hz = 0.9f,
        .attack_ms = 2.0f, .decay_ms = 900.0f, .sustain = 2, .release_ms = 340.0f,
        .cut = 0.8f, .cut_key = 0.5f, .cut_vel = 1.2f, .res = 8, .mode = LOW, .drive = 0.8f,
        .env_oct = 2.6f, .env_ms = 75.0f, .lfo_hz = 0.5f, .lfo_cut_motion = 0.9f, .spread = 2.0f,
        .tone_mid = 0.1f, .shape_mid = 0.55f },
    /* A wide, restless pulse over a saw, with a late vibrato. */
    [SC_SEAT_LEAD] = {
        .osc = { O(PULSE, 1.0f, 0.0f, -4.0f), O(SAW, 0.7f, 0.0f, 4.0f) },
        .level = 0.465f, .pw = 0.36f, .pw_sway = 0.12f, .pw_motion = 0.2f, .pw_hz = 1.1f,
        .attack_ms = 4.0f, .decay_ms = 1200.0f, .sustain = 12, .release_ms = 220.0f,
        .cut = 1.4f, .cut_key = 0.5f, .cut_vel = 1.2f, .res = 6, .mode = LOW, .drive = 1.0f,
        .env_oct = 0.9f, .env_ms = 300.0f, .lfo_hz = 5.6f, .lfo_delay_s = 0.22f,
        .lfo_cut_motion = 0.3f, .vib = 0.13f, .vib_motion = 0.45f, .spread = 1.5f,
        .glide_ms = 26.0f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Pulse strings: slow widths, a saw between them. */
    [SC_SEAT_SECTION] = {
        .osc = { O(PULSE, 0.9f, 0.0f, -7.0f), O(PULSE, 0.9f, 0.0f, 7.0f), O(SAW, 0.6f, 0.0f, 0.0f) },
        .level = 0.31f, .pw = 0.40f, .pw_sway = 0.18f, .pw_motion = 0.2f, .pw_hz = 0.33f,
        .attack_ms = 90.0f, .decay_ms = 4000.0f, .sustain = 13, .release_ms = 560.0f,
        .cut = 0.9f, .cut_key = 0.4f, .cut_vel = 0.7f, .res = 2, .mode = LOW, .drive = 0.7f,
        .env_oct = 0.7f, .env_attack_ms = 260.0f, .env_ms = 1500.0f, .env_hold = 0.4f,
        .lfo_hz = 0.27f, .lfo_cut_motion = 0.8f, .spread = 1.2f,
        .tone_mid = 0.3f, .shape_mid = 0.25f }
    /* SC_SEAT_DRUMS: k_kit */
};

/* ---- Drum kit ------------------------------------------------------------------------
 *
 * Drums on this chip were small tables of waveforms, one row per frame: a tick of noise, a few
 * milliseconds of pulse, then a falling triangle. A hit here is two such tables. The body goes
 * around the filter; the noise goes through it, and the filter snaps shut or open on its own
 * curve. Each has an envelope of the chip's kind. The third oscillator only leads ring steps.
 *
 * Macros are read once per hit:
 *   Tone    noise clock and filter x0.6 at 0, x1 at 0.3, x1.5 at 1
 *   Shape   length x1.5 at 0, x1 at 0.25, x0.4 at 1
 *   Motion  sweep depth and time: as written at 0, much deeper at 1
 *   Space   length up to x1.8
 *
 * Drums are one-shots and ignore note off, except the open hat, which note off chokes.
 *
 * Clap and hand percussion are in sc_sid_perc.h. Claps, shakers and tambourines begin with the strokes of
 * sc_perc.c: the noise waits at full level under them and decays after the last.
 *
 * The sampled kits take kick, snare and toms from sc_pcm.c, on sixteen levels: that is what came of
 * moving the chip's volume register fast enough. They go around the filter. The rest is a kit here.
 */
#define DRUM_STEPS 3

typedef struct sid_step {
    uint8_t wave;               /* OSC_OFF after the first: the row before was the last */
    float   ms;                 /* 0: to the end */
    float   hz;                 /* of the oscillator; noise is clocked 16 times as fast */
} sid_step;

typedef struct sid_drum {
    sid_step body[DRUM_STEPS], noise[DRUM_STEPS];
    float    body_level, body_ms, noise_level, noise_ms;
    float    fall_semi, fall_ms;   /* the body starts this much higher */
    float    lead_hz;              /* what a ring step is turned over by */
    float    cut, snap_oct, snap_ms;
    uint8_t  res, mode, loop;      /* loop: the noise table goes round */
} sid_drum;

#define BODY(lvl, ms, semi, sweep_ms) .body_level = lvl, .body_ms = ms, .fall_semi = semi, .fall_ms = sweep_ms
#define HISS(lvl, ms)                 .noise_level = lvl, .noise_ms = ms
#define FILTER(type, oct, q, snap, snap_time) \
    .mode = type, .cut = oct, .res = q, .snap_oct = snap, .snap_ms = snap_time

enum { KIT_UNKNOWN = SC_BAND_DV_COUNT, KIT_COUNT };

static const sid_drum k_kit[KIT_COUNT] = {
    [SC_BAND_DV_KICK] = {
        .body = { { OSC_PULSE, 5.0f, 60.0f }, { OSC_TRI, 0.0f, 49.0f } }, BODY(0.95f, 420.0f, 30.0f, 16.0f),
        .noise = { { OSC_NOISE, 0.0f, 900.0f } }, HISS(0.55f, 24.0f), FILTER(LOW, 1.2f, 4, 1.5f, 5.0f) },
    [SC_BAND_DV_SNARE] = {
        .body = { { OSC_TRI, 0.0f, 186.0f } }, BODY(0.68f, 190.0f, 12.0f, 8.0f),
        .noise = { { OSC_NOISE, 0.0f, 2100.0f } }, HISS(0.68f, 340.0f),
        FILTER(BAND | HIGH, 1.0f, 5, 1.6f, 22.0f) },
    [SC_BAND_DV_XSTICK] = {
        .body = { { OSC_PULSE, 3.0f, 1650.0f }, { OSC_TRI, 0.0f, 1100.0f } }, BODY(0.30f, 60.0f, 4.0f, 2.0f),
        .noise = { { OSC_NOISE, 0.0f, 2600.0f } }, HISS(0.45f, 30.0f), FILTER(BAND, 1.4f, 10, 0.0f, 5.0f) },
    [SC_BAND_DV_HH_CLOSED] = {
        .noise = { { OSC_NOISE, 0.0f, 3000.0f } }, HISS(0.50f, 100.0f), FILTER(HIGH, 2.9f, 6, 0.4f, 8.0f) },
    [SC_BAND_DV_HH_OPEN] = {
        .noise = { { OSC_NOISE, 0.0f, 3000.0f } }, HISS(0.52f, 620.0f), FILTER(HIGH, 2.8f, 6, 0.4f, 30.0f) },
    [SC_BAND_DV_HH_PEDAL] = {
        .noise = { { OSC_NOISE, 0.0f, 2300.0f } }, HISS(0.42f, 70.0f), FILTER(HIGH, 2.4f, 5, 0.0f, 8.0f) },
    [SC_BAND_DV_RIDE] = {
        .noise = { { OSC_NOISE, 5.0f, 3000.0f }, { OSC_RING, 0.0f, 5230.0f } }, HISS(0.50f, 700.0f),
        .lead_hz = 2471.0f, FILTER(HIGH, 2.8f, 4, 0.4f, 15.0f) },
    [SC_BAND_DV_CRASH] = {
        .noise = { { OSC_NOISE, 26.0f, 2800.0f }, { OSC_RING, 6.0f, 3130.0f } }, HISS(0.77f, 1450.0f),
        .lead_hz = 1187.0f, .loop = 1, FILTER(HIGH, 1.7f, 3, 0.8f, 60.0f) },
    [SC_BAND_DV_TOM_LOW] = {
        .body = { { OSC_PULSE, 4.0f, 90.0f }, { OSC_TRI, 0.0f, 82.0f } }, BODY(0.95f, 480.0f, 13.0f, 34.0f),
        .noise = { { OSC_NOISE, 0.0f, 700.0f } }, HISS(0.50f, 45.0f), FILTER(LOW, 1.0f, 5, 1.0f, 8.0f) },
    [SC_BAND_DV_TOM_MID] = {
        .body = { { OSC_PULSE, 4.0f, 128.0f }, { OSC_TRI, 0.0f, 116.0f } }, BODY(0.95f, 430.0f, 13.0f, 30.0f),
        .noise = { { OSC_NOISE, 0.0f, 850.0f } }, HISS(0.50f, 42.0f), FILTER(LOW, 1.2f, 5, 1.0f, 8.0f) },
    [SC_BAND_DV_TOM_HI] = {
        .body = { { OSC_PULSE, 4.0f, 180.0f }, { OSC_TRI, 0.0f, 164.0f } }, BODY(0.95f, 380.0f, 13.0f, 26.0f),
        .noise = { { OSC_NOISE, 0.0f, 1000.0f } }, HISS(0.50f, 38.0f), FILTER(LOW, 1.4f, 5, 1.0f, 8.0f) },
    [SC_BAND_DV_TOM_FLOOR] = {
        .body = { { OSC_PULSE, 4.0f, 68.0f }, { OSC_TRI, 0.0f, 62.0f } }, BODY(0.95f, 560.0f, 13.0f, 38.0f),
        .noise = { { OSC_NOISE, 0.0f, 600.0f } }, HISS(0.50f, 48.0f), FILTER(LOW, 0.8f, 5, 1.0f, 8.0f) },
    [KIT_UNKNOWN] = { /* a quiet closed hat */
        .noise = { { OSC_NOISE, 0.0f, 3000.0f } }, HISS(0.28f, 120.0f), FILTER(HIGH, 3.0f, 6, 0.0f, 8.0f) }
};

#include "sc_sid_bank.h"
#include "sc_sid_perc.h"

/* An effect sound: a one-shot that ignores note off. In a timed one `open` moves the filter. */
typedef struct sid_fx {
    uint8_t    hit;                /* 1: `d` instead of `p` */
    sc_fx_ride ride;
    sid_patch  p;
    sid_drum   d;
} sid_fx;

#include "sc_fx_sid.h"

/* ---- Small maths ------------------------------------------------------------------- */

/* 2^x within 0.01 %, for x in -100..100 (clamped): the series of exp on the fraction, the
 * whole part straight into the exponent bits. */
static float sid_exp2(float x)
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
static float fall_factor(float ms, float sr)
{
    const float x = ms * 0.001f * sr * (1.0f / (float)SID_TICK);
    return x / (x + 1.0f);
}

/* Envelope counts per tick for so many counts in so many milliseconds. */
static float count_rate(float counts, float ms, float sr)
{
    const float ticks = ms * 0.001f * sr * (1.0f / (float)SID_TICK);
    return ticks * 400.0f > counts ? counts / ticks : 400.0f; /* bounds the loop in env_run */
}

/* Macros are kept as 16-bit fractions; out of range clamps, a NaN reads as 0. */
static uint16_t macro_store(float m)
{
    return m > 0.0f ? (m < 1.0f ? (uint16_t)(m * 65535.0f + 0.5f) : 65535u) : 0u;
}

static float macro_get(const sid_voice *v, int k)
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
    const uint32_t inc = (uint32_t)(r * 4294967296.0);
    return inc ? inc : 1u;
}

static uint32_t bent(uint32_t inc, float bend)
{
    const float f = (float)inc * bend;
    return f < 1.0f ? 1u : f < 2.0e9f ? (uint32_t)f : 2000000000u;
}

/* One cycle of a triangle, -1..1, starting at 0 and going up. x >= 0. */
static float sway(float x)
{
    x -= (float)(int)x;
    return x < 0.25f ? 4.0f * x : x < 0.75f ? 2.0f - 4.0f * x : 4.0f * x - 4.0f;
}

/* Soft clip: slope 1 at 0, flat at +-1 from +-1.5 on. */
static float clip(float x)
{
    if (x > 1.5f) return 1.0f;
    if (x < -1.5f) return -1.0f;
    return x - x * x * x * (4.0f / 27.0f);
}

static const sid_patch *patch_for(uint8_t voice)
{
    if (voice < SC_SEAT_DRUMS)
        return &k_patch[voice];
    if (SC_VOICE_IS_INSTRUMENT(voice) && k_bank[SC_VOICE_INDEX(voice)].tone_mid > 0.0f)
        return &k_bank[SC_VOICE_INDEX(voice)];
    return &k_patch[SC_SEAT_CHORDS];
}

static const sid_drum *kit_for(uint8_t voice, uint8_t id)
{
    if (SC_IS_PERC_VOICE(id))
        return &k_perc[sc__perc_kit(voice)][id - SC_BAND_DV_COUNT];
    if (id >= SC_BAND_DV_COUNT)
        return &k_kit[KIT_UNKNOWN];
    voice = sc__pcm_base(voice);
    return SC_VOICE_IS_KIT(voice) ? &k_kits[voice - SC_VOICE_KIT][id] : &k_kit[id];
}

/* ---- The level envelope --------------------------------------------------------------- */

/* Falls by `rate` counts, not below `floor`. The nearer to 0, the more counts a step takes. */
static void env_fall(sid_env *e, float rate, uint8_t floor)
{
    e->part += rate;
    int n = (int)e->part;
    e->part -= (float)n;
    for (; n > 0 && e->level > floor; --n) {
        const uint8_t l = e->level;
        const uint8_t need = l > 93 ? 1 : l > 54 ? 2 : l > 26 ? 4 : l > 14 ? 8 : l > 6 ? 16 : 30;
        if (++e->wait >= need) {
            e->wait = 0;
            e->level--;
        }
    }
}

/* ---- Note setup ---------------------------------------------------------------------- */

/* Everything that follows from pitch, velocity and macros. Pure: running it again with the
 * same values changes nothing in a sounding note. */
static void apply_note(sid_voice *v)
{
    const sid_patch *p = v->p;
    const float vel = (float)v->velocity * (1.0f / 65535.0f);
    const float shape = macro_get(v, SC_MACRO_SHAPE);
    const float time = macro_line(shape, p->shape_mid, 1.5f, 1.0f, 0.35f);
    const float hold = (float)p->sustain * 17.0f * macro_line(shape, p->shape_mid, 1.1f, 1.0f, 0.7f);
    const float wide = 1.0f + p->spread * macro_get(v, SC_MACRO_MOTION);
    const int key = v->pitch + v->arp;
    const double hz = pitch_hz((uint8_t)(key < 0 ? 0 : key));

    for (int k = 0; k < SID_OSCS; ++k) {
        const sid_osc *o = &p->osc[k];
        v->inc[k] = phase_inc(hz * (double)sid_exp2(o->semi * (1.0f / 12.0f)) *
                              (1.0 + (double)(o->cents * wide * CENT_TO_LIN)), v->sr);
    }
    /* a short note is made up for a little */
    v->level = vel * p->level * macro_line(shape, p->shape_mid, 1.0f, 1.0f, 1.2f);
    v->sustain = (uint8_t)(hold < 255.0f ? hold + 0.5f : 255.0f);
    v->up = count_rate(255.0f, p->attack_ms, v->sr);
    v->down = count_rate(FALL_COUNTS, p->decay_ms * time, v->sr);
    v->env_mul = fall_factor(p->env_ms * time, v->sr);
    v->cut = p->cut + p->cut_key * ((float)v->pitch - 60.0f) * (1.0f / 12.0f) +
             p->cut_vel * (vel - 0.75f) +
             macro_line(macro_get(v, SC_MACRO_TONE), p->tone_mid, -2.0f, 0.0f, 2.5f);
}

static void apply_hit(sid_voice *v)
{
    const sid_drum *d = v->d;
    const float vel = (float)v->velocity * (1.0f / 65535.0f);
    const float tone = macro_line(macro_get(v, SC_MACRO_TONE), 0.3f, -0.737f, 0.0f, 0.585f);
    const float motion = macro_get(v, SC_MACRO_MOTION);
    const float length = macro_line(macro_get(v, SC_MACRO_SHAPE), 0.25f, 1.5f, 1.0f, 0.4f) *
                         (1.0f + 0.8f * macro_get(v, SC_MACRO_SPACE)) * (0.6f + 0.5f * vel);
    /* The velocity curve of the other kits, so accents and ghosts sit the same. */
    v->level = 0.25f * vel + 0.75f * vel * vel;
    v->cut = d->cut + tone;
    v->up = count_rate(FALL_COUNTS, d->noise_ms * length, v->sr);
    v->down = count_rate(FALL_COUNTS, d->body_ms * length, v->sr);
    v->env_mul = fall_factor(d->snap_ms * length, v->sr);
    v->slide = d->fall_semi * (1.0f + 0.6f * motion);
    v->slide_mul = fall_factor(d->fall_ms * (1.0f + 0.5f * motion), v->sr);
    v->env[0].level = d->noise_level > 0.0f ? 255 : 0;
    v->env[1].level = d->body_level > 0.0f ? 255 : 0;
    v->inc[2] = phase_inc((double)(d->lead_hz * sid_exp2(tone)), v->sr);
}

static uint32_t start_of(uint8_t wave)
{
    return wave == OSC_TRI ? 0x40000000u : wave == OSC_PULSE || wave == OSC_SYNC_PULSE ? 0x01000000u
                                                                                       : HALF;
}

static void sid_voice_init(void *vs, uint32_t sample_rate)
{
    sid_voice *v = (sid_voice *)vs;
    memset(v, 0, sizeof *v);
    v->p = &k_patch[SC_SEAT_CHORDS];
    v->sr = (float)sample_rate;
    v->ended = 1;
}

static void sid_note_on(void *vs, uint8_t role, uint8_t pitch, uint16_t velocity,
                        const float macros[SC_MACROS])
{
    /* Where in their cycle the waves start: their fundamentals rise together, so that a triangle
     * around the filter adds to what comes out of it. Detuned ones start a little apart (0.15
     * and -0.17), or two of the same would begin as one of twice the level. */
    static const uint32_t apart[SID_OSCS] = { 0u, 0x26666666u, 0xD47AE148u };
    sid_voice *v = (sid_voice *)vs;
    const float tail = v->last_out; /* what a taken-over voice was playing */
    const bool legato = !v->ended && !v->released && v->role == role;
    const float from = (float)v->pitch - (float)pitch;
    sid_voice_init(v, (uint32_t)v->sr);
    v->declick = tail;
    v->declick_step = (tail < 0.0f ? -tail : tail) / (DECLICK_S * v->sr);
    v->last_out = tail;
    v->ended = 0;
    v->pitch = pitch;
    v->velocity = velocity;
    v->role = role; /* a role, an instrument id or a kit id */
    v->lfsr[0] = 0x7FFFF8u;
    v->lfsr[1] = 0x2C54A3u;
    v->env_fall = 1.0f;
    for (int i = 0; i < SC_MACROS; ++i)
        v->macros[i] = macro_store(macros[i]);

    const sid_fx *fx = SC_VOICE_IS_FX(role) ? &k_fx[role - SC_VOICE_FX] : NULL;
    if (role == SC_SEAT_DRUMS || SC_VOICE_IS_KIT(role) || (fx && fx->hit)) {
        v->d = fx ? &fx->d : kit_for(role, pitch);
        const sc_pcm_hit *hit = sc__pcm_hit(role, pitch);
        if (hit) {
            v->is_pcm = 1;
            sc__pcm_start(&v->pcm, hit, SC_PCM_HELD4, v->sr, velocity, macros);
            return;
        }
        v->lfsr[1] ^= (uint32_t)(pitch < (fx ? SC_BAND_DV_COUNT : SC_BAND_DV_ALL) ? pitch : SC_BAND_DV_COUNT) * 0x01249u;
        v->env_up = 1.0f;
        v->falling = 1;
        for (int k = 0; k < SID_OSCS; ++k)
            v->phase[k] = 0x40000000u;
        apply_hit(v);
        if (!fx && SC_IS_PERC_VOICE(pitch))
            v->level *= k_perc_level[sc__perc_kit(role)][pitch - SC_BAND_DV_COUNT];
        return;
    }
    const sid_patch *p = v->p = fx ? &fx->p : patch_for(role);
    const bool glide = legato && p->glide_ms > 0.0f;
    v->slide = glide ? from : p->slide_semi;
    v->slide_mul = fall_factor(glide ? p->glide_ms : p->slide_ms, v->sr);
    for (int k = 0; k < SID_OSCS; ++k)
        v->phase[k] = start_of(p->osc[k].wave) + (p->osc[k].cents != 0.0f ? apart[k] : 0u);
    v->tick_phase = start_of(p->frames ? p->frame[0].wave : p->tick_wave);
    if (SC_FX_TIMED(role))
        v->span = 2u * (uint32_t)v->sr;
    apply_note(v);
}

static void sid_note_off(void *vs)
{
    sid_voice *v = (sid_voice *)vs;
    if (SC_VOICE_IS_FX(v->role))
        return;
    if (v->d) {
        if (v->pitch != SC_BAND_DV_HH_OPEN)
            return;
        v->released = 1;
        v->up = v->down = count_rate(FALL_COUNTS, 14.0f, v->sr);
        return;
    }
    const float ms = v->p->release_ms * (1.0f + 4.0f * macro_get(v, SC_MACRO_SPACE));
    v->released = v->falling = 1;
    v->off = count_rate(FALL_COUNTS, ms < 1000.0f * RELEASE_MAX_S ? ms : 1000.0f * RELEASE_MAX_S,
                        v->sr);
}

static void sid_set_span(void *vs, uint32_t frames)
{
    ((sid_voice *)vs)->span = frames;
}

static void sid_set_glide(void *vs, float semis, uint32_t frames)
{
    sid_voice *v = (sid_voice *)vs;
    if (v->d || SC_VOICE_IS_FX(v->role))
        return;
    v->slide = semis;
    v->slide_mul = sc__glide_rate(semis, (float)frames / (float)SID_TICK);
}

static void sid_set_macro(void *vs, uint8_t macro, float value)
{
    sid_voice *v = (sid_voice *)vs;
    if (macro >= SC_MACROS || v->d) /* a drum hit keeps the macros it started with */
        return;
    const uint16_t m = macro_store(value);
    if (m == v->macros[macro])
        return;
    v->macros[macro] = m;
    apply_note(v);
}

/* ---- One tick -------------------------------------------------------------------------- */

/* Damping of the filter: 1.5 at resonance 0, 0.18 at 15. */
static float damping(uint8_t res) { return 1.5f - (float)res * 0.088f; }

static void move_filter(sid_voice *v, float oct, uint8_t res)
{
    /* not below 90 Hz: a closed filter still lets a bass through */
    if (!(oct > -3.5f)) oct = -3.5f;
    if (oct > 4.3f) oct = 4.3f;
    const int16_t step = (int16_t)((int)((oct + 8.0f) * CUT_STEPS + 0.5f));
    if (step == v->cut_step) {
        v->c_step[0] = v->c_step[1] = v->c_step[2] = 0.0f;
        return;
    }
    v->cut_step = step;
    float x = 1000.0f * PI_F * sid_exp2((float)step * (1.0f / CUT_STEPS) - 8.0f) / v->sr;
    if (!(x < 1.32f)) x = 1.32f; /* 0.42 of the rate */
    const float x2 = x * x;
    const float g = x * (945.0f - x2 * (105.0f - x2)) / (945.0f - x2 * (420.0f - 15.0f * x2));
    float to[3];
    to[0] = 1.0f / (1.0f + g * (g + damping(res)));
    to[1] = g * to[0];
    to[2] = g * to[1];
    for (int i = 0; i < 3; ++i) {
        if (v->age == 0)
            v->c[i] = to[i];
        v->c_step[i] = (to[i] - v->c[i]) * (1.0f / (float)SID_TICK);
    }
}

/* Which frame of oscillator 1's program plays now, from 1; 0 once it is over. */
static uint8_t program(const sid_patch *p, float seconds)
{
    uint32_t k = (uint32_t)(seconds * FRAME_HZ);
    if (p->frame_loop && p->frames)
        k %= p->frames;
    return k < p->frames ? (uint8_t)(k + 1u) : 0u;
}

/* Settles towards 0 and returns where it was. */
static float take_slide(sid_voice *v)
{
    const float was = v->slide, s = v->slide_mul < 0.0f ? sc__glide_next(was, v->slide_mul) : was * v->slide_mul;
    v->slide = s > 0.01f || s < -0.01f ? s : 0.0f;
    return was;
}

static uint32_t width_of(float w)
{
    return (uint32_t)((w < 0.05f ? 0.05f : w > 0.95f ? 0.95f : w) * TURN);
}

/* Which row of a drum's table plays now, and its share of the pitch. */
static void drum_row(sid_voice *v, int osc, const sid_step *row, bool loop, float bend)
{
    const float ticks_per_ms = v->sr * (0.001f / (float)SID_TICK);
    uint32_t end[DRUM_STEPS], at = v->age;
    int rows = 0, k = 0;
    for (; rows < DRUM_STEPS && row[rows].wave != OSC_OFF; ++rows) {
        const uint32_t n = row[rows].ms > 0.0f ? (uint32_t)(row[rows].ms * ticks_per_ms + 0.5f) : 0u;
        end[rows] = (rows ? end[rows - 1] : 0u) + (n ? n : 1u);
    }
    if (rows == 0) {
        v->wave[osc] = OSC_OFF;
        v->now[osc] = 1u;
        return;
    }
    if (loop)
        at %= end[rows - 1];
    while (k < rows - 1 && at >= end[k])
        ++k;
    v->wave[osc] = row[k].wave;
    v->now[osc] = phase_inc((double)(row[k].hz * bend), v->sr);
}

static void drum_tick(sid_voice *v)
{
    const sid_drum *d = v->d;
    const float tone = v->cut - d->cut;
    drum_row(v, 0, d->body, false, v->slide != 0.0f ? sid_exp2(take_slide(v) * (1.0f / 12.0f)) : 1.0f);
    drum_row(v, 1, d->noise, d->loop != 0, sid_exp2(tone));
    v->now[2] = v->inc[2];
    v->wave[2] = OSC_OFF;
    v->width[0] = v->width[1] = HALF;
    bool striking = false; /* the strokes of a clap: the noise stays at the top under them */
    float stroke = 1.0f;
    if (!SC_VOICE_IS_FX(v->role) && SC_IS_PERC_VOICE(v->pitch)) {
        const sc_onset *o = sc__onset(sc__onset_of(v->role, v->pitch));
        striking = v->age * SID_TICK < sc__onset_frames(o, (uint32_t)v->sr);
        if (striking)
            stroke = sc__onset_at(o, (v->age + 1u) * SID_TICK, (uint32_t)v->sr);
    }
    if (v->age > 0) {
        if (!striking)
            env_fall(&v->env[0], v->up, 0);
        env_fall(&v->env[1], v->down, 0);
    }
    if (v->env[0].level == 0 && v->env[1].level == 0)
        v->landing = 1;
    v->out_step = ((float)v->env[0].level * (1.0f / 255.0f) * v->level * stroke * d->noise_level - v->out) *
                  (1.0f / (float)SID_TICK);
    v->dir_step = ((float)v->env[1].level * (1.0f / 255.0f) * v->level * d->body_level - v->dir) *
                  (1.0f / (float)SID_TICK);
    move_filter(v, v->cut + d->snap_oct * v->env_fall, d->res);
    v->env_fall *= striking ? 1.0f : v->env_mul;
    if (v->env_fall < 1.0e-6f) v->env_fall = 0.0f;
    v->age++;
}

static void note_tick(sid_voice *v)
{
    const sid_patch *p = v->p;
    const float dt = (float)SID_TICK / v->sr, seconds = (float)v->age * dt;
    const float motion = macro_get(v, SC_MACRO_MOTION);
    const uint8_t before = v->wave[0];
    sc_fx_now now = { 0.0f, 0.0f, 1.0f, 1.0f };
    if (SC_FX_TIMED(v->role)) /* on zero at the last tick that ends within the span */
        sc__fx_at(&k_fx[v->role - SC_VOICE_FX].ride, (v->age + 1u) * SID_TICK, v->span > SID_TICK ? v->span - SID_TICK : 0u,
                  (uint32_t)v->sr, &now);

    /* Envelopes. */
    sid_env *e = &v->env[0];
    if (v->released) {
        env_fall(e, v->off, 0);
    } else if (v->falling) {
        env_fall(e, v->down, v->sustain);
    } else {
        e->part += v->up;
        const int n = (int)e->part;
        e->part -= (float)n;
        if (e->level + n >= 255) {
            e->level = 255;
            e->part = 0.0f;
            v->falling = 1;
        } else {
            e->level = (uint8_t)(e->level + n);
        }
    }
    if (v->falling && e->level == 0)
        v->landing = 1;
    if (SC_FX_TIMED(v->role)) {
        if (now.land <= 0.0f)
            v->landing = 1;
        v->out_step = (now.level * now.land * v->level - v->out) * (1.0f / (float)SID_TICK);
    } else {
        v->out_step = ((float)e->level * (1.0f / 255.0f) * v->level - v->out) * (1.0f / (float)SID_TICK);
    }
    if (v->env_up < 1.0f) {
        const float a = p->env_attack_ms * 0.001f > dt ? v->env_up + dt / (p->env_attack_ms * 0.001f) : 1.0f;
        v->env_up = a < 1.0f ? a : 1.0f;
    } else {
        v->env_fall *= v->env_mul;
        if (v->env_fall < 1.0e-6f) v->env_fall = 0.0f;
    }
    const float env = v->env_up < 1.0f ? v->env_up : p->env_hold + (1.0f - p->env_hold) * v->env_fall;

    /* Pitch: slide, arpeggio, vibrato. */
    float semi = v->slide != 0.0f ? take_slide(v) : now.semi, lfo = 0.0f, lin = 0.0f;
    if (p->arps > 1 && !(v->arping && p->arp_loop)) {
        uint32_t k = (uint32_t)(seconds * FRAME_HZ);
        k = p->arp_loop ? k % p->arps : k < p->arps ? k : p->arps - 1u;
        semi += (float)p->arp[k];
    }
    if (p->lfo_hz > 0.0f && seconds > p->lfo_delay_s) {
        const float into = seconds - p->lfo_delay_s;
        const float x = 2.0f * v->lfo - 1.0f;
        lfo = 4.0f * x * (1.0f - (x < 0.0f ? -x : x)) * (into < 0.3f ? into * (1.0f / 0.3f) : 1.0f);
        lin = lfo * (p->vib + p->vib_motion * motion) * SEMI_TO_LIN;
        v->lfo += p->lfo_hz * dt;
        if (v->lfo >= 1.0f) v->lfo -= 1.0f;
    }
    const float bend = (semi != 0.0f ? sid_exp2(semi * (1.0f / 12.0f)) : 1.0f) *
                       (1.0f + lin + lin * lin * 0.5f);
    const float depth = p->pw_sway + p->pw_motion * motion;
    const float thin = macro_line(macro_get(v, SC_MACRO_SHAPE), p->shape_mid, 1.15f, 1.0f, 0.55f);
    for (int k = 0; k < SID_OSCS; ++k) {
        float b = bend;
        v->wave[k] = p->osc[k].wave;
        if (v->wave[k] >= OSC_SYNC_SAW) {
            const float s = p->sync_semi * env + p->sync_motion * motion * lfo;
            if (s != 0.0f) b *= sid_exp2(s * (1.0f / 12.0f));
        }
        if (p->osc[k].level == 0.0f && v->wave[k] != OSC_OFF) {
            const float s = p->lead_semi * env + p->lead_motion * motion * lfo;
            if (s != 0.0f) b *= sid_exp2(s * (1.0f / 12.0f));
        }
        v->now[k] = b == 1.0f ? v->inc[k] : bent(v->inc[k], b);
        /* the widths of two pulses walk against each other */
        v->width[k] = width_of(p->pw * thin + depth * sway(v->sway + (k == 1 ? 0.5f : k == 2 ? 0.25f : 0.0f)));
    }
    v->tick_inc = 0u;
    if (p->tick_ms > 0.0f && seconds < p->tick_ms * 0.001f) {
        v->wave[0] = p->tick_wave;
        v->tick_inc = bent(v->now[0], sid_exp2(p->tick_semi * (1.0f / 12.0f)));
    }
    v->frame = program(p, seconds);
    if (v->frame) { /* a frame off the note's pitch has a phase of its own: the note's runs on unheard,
              * so that it comes back in step with the other oscillators */
        const sid_frame *f = &p->frame[v->frame - 1];
        v->wave[0] = f->wave;
        if (f->width) v->width[0] = width_of((float)f->width * 0.01f);
        if (f->from == OF_KEY)
            v->tick_inc = phase_inc(pitch_hz((uint8_t)f->semi), v->sr);
        else if (f->semi)
            v->tick_inc = bent(v->now[0], sid_exp2((float)f->semi * (1.0f / 12.0f)));
    }
    if (p->frames && v->wave[0] != before)
        v->carry[0] = 0.0f;
    v->sway += p->pw_hz * dt;
    if (v->sway >= 1.0f) v->sway -= 1.0f;

    float oct = v->cut + p->env_oct * env + (p->lfo_cut + p->lfo_cut_motion * motion) * lfo;
    if (v->released)
        oct += (2.2f * macro_get(v, SC_MACRO_SPACE) - 1.2f) * (1.0f - (float)e->level * (1.0f / 255.0f));
    move_filter(v, SC_FX_TIMED(v->role) ? oct + now.open : oct, p->res);
    v->age++;
}

/* ---- Oscillators ----------------------------------------------------------------------- */

/* Corrections of a step of height 2 that lies u samples behind (0..1) or ahead of now. */
static float after(float u) { return u + u - u * u - 1.0f; }
static float ahead(float u) { return 1.0f - u - u + u * u; }

static float saw_at(uint32_t p) { return (float)(int32_t)(p ^ HALF) * UNIT; }
static float tri_at(uint32_t p)
{
    return (float)(int32_t)((p & HALF ? ~p : p) & 0x7FFFFFFFu) * (2.0f * UNIT) - 1.0f;
}

static void run_tri(float *x, uint32_t n, uint32_t p, uint32_t inc, float gain)
{
    for (uint32_t i = 0; i < n; ++i, p += inc)
        x[i] += tri_at(p) * gain;
}

static void run_saw(float *x, uint32_t n, uint32_t p, uint32_t inc, float gain)
{
    const float inv = 1.0f / (float)inc;
    for (uint32_t i = 0; i < n; ++i, p += inc) {
        float y = saw_at(p);
        if (p < inc)
            y -= after((float)p * inv);
        else if (0u - p < inc)
            y -= ahead((float)(0u - p) * inv);
        x[i] += y * gain;
    }
}

/* Free of DC at any width. */
static void run_pulse(float *x, uint32_t n, uint32_t p, uint32_t inc, uint32_t width, float gain)
{
    const float inv = 1.0f / (float)inc, dc = (float)width * (2.0f / TURN) - 1.0f;
    for (uint32_t i = 0; i < n; ++i, p += inc) {
        const uint32_t q = p - width;
        float y = (p < width ? 1.0f : -1.0f) - dc;
        if (p < inc)
            y += after((float)p * inv);
        else if (0u - p < inc)
            y += ahead((float)(0u - p) * inv);
        if (q < inc)
            y -= after((float)q * inv);
        else if (0u - q < inc)
            y -= ahead((float)(0u - q) * inv);
        x[i] += y * gain;
    }
}

/* A 23-bit shift register, clocked 16 times a cycle, eight of its bits read as a level. */
static float noise_level(uint32_t r)
{
    const uint32_t b = ((r >> 13) & 0x80u) | ((r >> 12) & 0x40u) | ((r >> 9) & 0x20u) |
                       ((r >> 7) & 0x10u) | ((r >> 6) & 0x08u) | ((r >> 3) & 0x04u) |
                       ((r >> 1) & 0x02u) | (r & 0x01u);
    return (float)b * (2.0f / 255.0f) - 1.0f;
}

static uint32_t run_noise(float *x, uint32_t n, uint32_t p, uint32_t inc, uint32_t r, float gain)
{
    const uint32_t clock = 1u << 28;
    const float inv = 1.0f / (float)inc;
    float level = noise_level(r);
    for (uint32_t i = 0; i < n; ++i) { /* the average over the sample: exact edges */
        uint32_t need = inc, part = clock - (p & (clock - 1u));
        float sum = 0.0f;
        while (need >= part) {
            sum += level * (float)part;
            need -= part;
            p += part;
            part = clock;
            r = ((r << 1) | (((r >> 22) ^ (r >> 17)) & 1u)) & 0x7FFFFFu;
            level = noise_level(r);
        }
        sum += level * (float)need;
        p += need;
        x[i] += sum * inv * gain;
    }
    return r;
}

static void run_table(float *x, uint32_t n, uint32_t p, uint32_t inc, const int16_t *wave, float gain)
{
    int level = 0;
    while (level < CW_LEVELS - 1 && (float)(CW_TOP >> level) * (float)inc > 0.5f * TURN)
        ++level;
    const int16_t *w = wave + k_cw_offset[level];
    const int to_index = 32 - k_cw_bits[level], to_frac = to_index - 12;
    gain *= CW_UNIT / (32768.0f * 4096.0f);
    for (uint32_t i = 0; i < n; ++i, p += inc) {
        const uint32_t at = p >> to_index;
        const int32_t f = (int32_t)((p >> to_frac) & 4095u);
        x[i] += (float)(w[at] * 4096 + (w[at + 1] - w[at]) * f) * gain;
    }
}

/* A triangle whose sign follows the square of the oscillator before it (m, mi). */
static float run_ring(float *x, uint32_t n, uint32_t p, uint32_t inc, uint32_t m, uint32_t mi,
                      float carry, float gain)
{
    const uint32_t mi2 = mi << 1;
    const float minv = 1.0f / (float)mi2;
    for (uint32_t i = 0; i < n; ++i, p += inc, m += mi) {
        const float sign = m & HALF ? -1.0f : 1.0f;
        const uint32_t left = 0u - (m << 1); /* to the next flip */
        float y = tri_at(p) * sign + carry;
        carry = 0.0f;
        if (left - 1u < mi2) {
            const float u = (float)left * minv;
            const float half = -sign * tri_at(p + (uint32_t)(u * (float)inc));
            y += half * ahead(u);
            carry = half * after(1.0f - u);
        }
        x[i] += y * gain;
    }
    return carry;
}

/* Saw or pulse that starts over whenever the oscillator before it does. Returns its phase. */
static uint32_t run_sync(float *x, uint32_t n, uint32_t p, uint32_t inc, uint32_t m, uint32_t mi,
                         bool saw, uint32_t width, float *owed, float gain)
{
    const float inv = 1.0f / (float)inc, minv = 1.0f / (float)mi;
    float carry = *owed;
    /* The mean over one cycle of the leader: whole cycles, then a piece of one. */
    const float ratio = (float)inc * minv, w = (float)width * (1.0f / TURN);
    const float whole = (float)(int)ratio, f = ratio - whole;
    const float dc = saw ? (f * f - f) / ratio
                         : (whole * (2.0f * w - 1.0f) + (f < w ? f : w + w - f)) / ratio;
    for (uint32_t i = 0; i < n; ++i, m += mi) {
        float y = (saw ? saw_at(p) : p < width ? 1.0f : -1.0f) + carry;
        float reset = 2.0f; /* none in this sample */
        uint32_t left = 0u - m;
        carry = 0.0f;
        if (left - 1u < mi)
            reset = (float)left * minv;
        left = 0u - p;
        if (left - 1u < inc && (float)left * inv < reset) {
            const float u = (float)left * inv, half = saw ? -1.0f : 1.0f;
            y += half * ahead(u);
            carry += half * after(1.0f - u);
        }
        left = width - p;
        if (!saw && left - 1u < inc && (float)left * inv < reset) {
            const float u = (float)left * inv;
            y -= ahead(u);
            carry -= after(1.0f - u);
        }
        if (reset <= 1.0f) {
            const uint32_t at = p + (uint32_t)(reset * (float)inc);
            const float half = saw ? 0.5f * (-1.0f - saw_at(at)) : at < width ? 0.0f : 1.0f;
            y += half * ahead(reset);
            carry += half * after(1.0f - reset);
            p = (uint32_t)((1.0f - reset) * (float)inc);
        } else {
            p += inc;
        }
        x[i] += (y - dc) * gain;
    }
    *owed = carry;
    return p;
}

/* Fades an oscillator out as its fundamental nears the top of the band. */
static float band_edge(uint32_t inc)
{
    const float r = (float)inc * (1.0f / TURN);
    return r <= 0.36f ? 1.0f : r >= 0.46f ? 0.0f : (0.46f - r) * 10.0f;
}

/* Adds oscillator k to x and returns where its phase stands afterwards. The leader of a synced
 * or ringing oscillator is read at the start of the span. */
static uint32_t run_osc(sid_voice *v, int k, float *x, uint32_t n, float gain)
{
    const int lead = k ? k - 1 : SID_OSCS - 1;
    const bool first = k == 0 && v->tick_inc != 0u; /* its own wave runs on unheard meanwhile */
    const uint32_t p = first ? v->tick_phase : v->phase[k];
    const uint32_t inc = first ? v->tick_inc : v->now[k];
    const uint8_t wave = v->wave[k];
    if (wave != OSC_NOISE)
        gain *= band_edge(inc);
    switch (wave) {
    case OSC_TRI:   run_tri(x, n, p, inc, gain); break;
    case OSC_SAW:   run_saw(x, n, p, inc, gain); break;
    case OSC_PULSE: run_pulse(x, n, p, inc, v->width[k], gain); break;
    case OSC_NOISE: v->lfsr[k > 0] = run_noise(x, n, p, inc, v->lfsr[k > 0], gain); break;
    case OSC_TRI_SAW:
    case OSC_PULSE_TRI:
    case OSC_PULSE_SAW: run_table(x, n, p, inc, k_cw[wave - OSC_TRI_SAW], gain); break;
    case OSC_RING:
        v->carry[k] = run_ring(x, n, p, inc, v->phase[lead], v->now[lead], v->carry[k], gain);
        break;
    case OSC_SYNC_SAW:
    case OSC_SYNC_PULSE: {
        const uint32_t at = run_sync(x, n, p, inc, v->phase[lead], v->now[lead], wave == OSC_SYNC_SAW,
                                     v->width[k], &v->carry[k], gain);
        if (!first)
            return at;
        v->tick_phase = at;
        return v->phase[0] + v->now[0] * n;
    }
    default: break;
    }
    if (first) {
        v->tick_phase = p + inc * n;
        return v->phase[0] + v->now[0] * n;
    }
    return p + inc * n;
}

/* Hardware mode: the converter of a waveform.
 *
 * The 6581 makes a voltage of an oscillator's 12 bits with a ladder of resistors that do not match
 * (2.2 to 1 where 2 to 1 is needed, and the last one missing). So the bits do not weigh what they should,
 * and where a high one takes over from all those below it the output falls back: by 3 % of its range in
 * the middle, half as much at the quarters. A saw or a triangle gets kinks at fixed heights, however
 * loud it is played, and they go into the filter with it. A pulse has two values and stays a pulse.
 * Worked out for that ladder and put into the 16 steps of its upper four bits, each a straight piece. */
#define LADDER_SLOPE 1.1084f
static const float k_ladder[16] = {
    0.1102f, 0.1045f, 0.0906f, 0.0849f, 0.0553f, 0.0496f, 0.0358f, 0.0301f,
    -0.0301f, -0.0358f, -0.0496f, -0.0553f, -0.0849f, -0.0906f, -0.1045f, -0.1102f
};

static float ladder(float x)
{
    const int k = (int)((x + 1.0f) * 8.0f); /* x below -1: rounds towards 0 or is clamped */
    return x * LADDER_SLOPE + k_ladder[k < 0 ? 0 : k > 15 ? 15 : k];
}

static uint32_t run_converted(sid_voice *v, int k, float *x, uint32_t n, float gain)
{
    const uint8_t wave = v->wave[k];
    if (!v->hardware || wave == OSC_PULSE || wave == OSC_SYNC_PULSE || wave == OSC_OFF)
        return run_osc(v, k, x, n, gain);
    float y[SID_TICK] = { 0.0f };
    const uint32_t at = run_osc(v, k, y, n, 1.0f);
    for (uint32_t i = 0; i < n; ++i)
        x[i] += ladder(y[i]) * gain;
    return at;
}

/* Renders inside one tick, n <= SID_TICK. */
static void sid_run(sid_voice *v, float *buf, uint32_t n)
{
    const sid_patch *p = v->p;
    const sid_drum *d = v->d;
    float x[SID_TICK] = { 0.0f }, direct[SID_TICK] = { 0.0f };
    uint32_t next[SID_OSCS];
    bool around = d != NULL;

    if (d) { /* the body goes around the filter, the noise through it */
        next[0] = v->env[1].level || v->dir != 0.0f ? run_converted(v, 0, direct, n, 1.0f) : v->phase[0];
        next[1] = run_converted(v, 1, x, n, 1.0f);
        next[2] = v->phase[2] + v->now[2] * n;
    } else {
        for (int k = 0; k < SID_OSCS; ++k) {
            const sid_osc *o = &p->osc[k];
            const sid_frame *f = k == 0 && v->frame ? &p->frame[v->frame - 1] : NULL;
            if (o->level > 0.0f) {
                const bool past = (f ? f->around : o->around) != 0;
                const float part = f && f->level ? (float)f->level * 0.01f : 1.0f;
                around = around || past;
                next[k] = run_converted(v, k, past ? direct : x, n, o->level * part);
            } else {
                next[k] = v->phase[k] + v->now[k] * n;
            }
        }
    }
    for (int k = 0; k < SID_OSCS; ++k)
        v->phase[k] = next[k];

    const float damp = damping(d ? d->res : p->res), drive = d ? 1.0f : p->drive;
    const uint8_t mode = d ? d->mode : p->mode;
    /* low, band and high output from input, band and low; a ringing band is held back a little */
    const float mh = mode & HIGH ? 1.0f : 0.0f;
    const float mb = (mode & BAND ? 0.35f + 0.65f * damp : 0.0f) - mh * damp;
    const float ml = (mode & LOW ? 1.0f : 0.0f) - mh;
    const float uneven = 0.12f, rest = clip(uneven);
    float s1 = v->s1, s2 = v->s2, c0 = v->c[0], c1 = v->c[1], c2 = v->c[2], out = v->out;
    const float d0 = v->c_step[0], d1 = v->c_step[1], d2 = v->c_step[2], out_step = v->out_step;
    for (uint32_t i = 0; i < n; ++i) {
        c0 += d0; c1 += d1; c2 += d2;
        const float in = clip(x[i] * drive * 0.5f + uneven) - rest, h = in - s2;
        const float band = c0 * s1 + c1 * h;
        const float low = s2 + c1 * s1 + c2 * h;
        const float held = s1 > 1.5f ? 1.5f : s1 < -1.5f ? -1.5f : s1;
        s1 = 2.0f * band - s1 - held * held * held * (4.0f / 27.0f);
        s2 = 2.0f * low - s2;
        out += out_step;
        x[i] = 2.0f * (in * mh + band * mb + low * ml) * out;
    }
    v->s1 = s1;
    v->s2 = s2;
    v->c[0] = c0; v->c[1] = c1; v->c[2] = c2;

    if (around) { /* a note has one envelope for both ways */
        float a = d ? v->dir : v->out;
        const float step = d ? v->dir_step : out_step;
        for (uint32_t i = 0; i < n; ++i) {
            a += step;
            x[i] += direct[i] * a;
        }
        if (d) v->dir = a;
    }
    v->out = out;
    for (uint32_t i = 0; i < n; ++i)
        buf[i] += x[i];
    v->last_out = x[n - 1];
}

static void hold_noise(sid_voice *v)
{
    for (int k = 0; k < SID_OSCS; ++k)
        if (v->wave[k] == OSC_NOISE && v->now[k] > NOISE_MAX)
            v->now[k] = NOISE_MAX;
    if (v->wave[0] == OSC_NOISE && v->tick_inc > NOISE_MAX)
        v->tick_inc = NOISE_MAX;
}

/* A step may fall inside a tick: what the tick has worked out moves by the same interval. */
static void sid_set_arp(void *vs, int8_t semi)
{
    sid_voice *v = (sid_voice *)vs;
    if (v->d)
        return;
    const uint32_t was = v->inc[0];
    v->arping = 1;
    v->arp = semi;
    apply_note(v);
    if (v->age == 0 || was == v->inc[0])
        return;
    const float by = (float)v->inc[0] / (float)was;
    for (int k = 0; k < SID_OSCS; ++k)
        v->now[k] = bent(v->now[k], by);
    if (v->tick_inc && !(v->frame && v->p->frame[v->frame - 1].from == OF_KEY))
        v->tick_inc = bent(v->tick_inc, by);
    hold_noise(v);
}

static bool sid_render(void *vs, float *buf, uint32_t frames)
{
    sid_voice *v = (sid_voice *)vs;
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
            if (v->d)
                drum_tick(v);
            else
                note_tick(v);
            hold_noise(v);
            v->left = SID_TICK;
        }
        const uint32_t n = left < v->left ? left : v->left;
        sid_run(v, buf, n);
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

/* Hardware mode: a sample never was an oscillator. It was played on the volume control, whose four bits
 * have a ladder of the same kind, so its sixteen levels come out uneven in the same way. */
static bool sid_out(void *vs, float *buf, uint32_t frames)
{
    sid_voice *v = (sid_voice *)vs;
    if (!v->hardware || !v->is_pcm)
        return sid_render(vs, buf, frames);
    const float gain = v->pcm.gain, inv = gain > 0.0f ? 1.0f / gain : 0.0f;
    bool more;
    do {
        float x[SC_CHUNK];
        const uint32_t n = frames < SC_CHUNK ? frames : SC_CHUNK;
        memset(x, 0, sizeof x);
        more = sid_render(vs, x, n);
        for (uint32_t i = 0; i < n; ++i)
            if (x[i] != 0.0f)
                buf[i] += ladder(x[i] * inv) * gain;
        buf += n;
        frames -= n;
    } while (more && frames > 0);
    return more;
}

static void sid_set_hardware(void *vs, bool on)
{
    ((sid_voice *)vs)->hardware = on ? 1u : 0u;
}

const sc_engine_api sc_sid_engine = {
    "sid",
    sizeof(sid_voice),
    3,
    SC__CHAR_SID,
    sid_voice_init,
    sid_note_on,
    sid_note_off,
    sid_set_macro,
    sid_out,
    sid_set_hardware,
    sid_set_span,
    sid_set_glide,
    sid_set_arp
};

/* ---- Native character: the way out ----------------------------------------------------
 *
 * What the voices of a seat share: a DC blocker, a soft clip that leaves one note nearly alone
 * and leans on a chord, so that its notes bend each other as they did in the one filter, and
 * the gentle roll-off of an output stage. */
#define DC_CUTOFF_HZ  12.0f
#define LP_CUTOFF_HZ  14000.0f
#define HEADROOM      1.6f      /* the clip is flat at this level */

/* Hardware mode. The amplifier at the output leans: it rests away from the middle of its range, so one
 * half of a wave is bent before the other, and more so the louder the seat plays. The filter behind it is
 * two parts on the board, a high-pass and a low-pass that is higher than the one above really is. */
#define BOARD_LEAN    0.30f
#define BOARD_HP_HZ   16.0f
#define BOARD_LP_HZ   15900.0f
#define BOARD_GAIN    1.03f     /* back to the loudness without all this */

typedef struct sid_char {
    float dc_pole, lp;
    float x1, y1;      /* DC blocker */
    float z;           /* low-pass */
    /* hardware mode */
    float in, pole_board, lp_board;
    uint8_t hardware;
} sid_char;

_Static_assert(sizeof(sid_char) <= SC_CHAR_STATE_MAX, "character state too large");

static void sid_char_init(void *cs, uint32_t sample_rate)
{
    sid_char *c = (sid_char *)cs;
    const float w = 2.0f * PI_F * LP_CUTOFF_HZ / (float)sample_rate;
    memset(c, 0, sizeof *c);
    c->dc_pole = 1.0f - 2.0f * PI_F * DC_CUTOFF_HZ / (float)sample_rate;
    c->lp = w / (w + 1.0f);
    c->pole_board = 1.0f - sc__hardware_pole(BOARD_HP_HZ, sample_rate);
    c->lp_board = sc__hardware_pole(BOARD_LP_HZ, sample_rate);
}

static float sid_amplifier(float x)
{
    const float rest = BOARD_LEAN - BOARD_LEAN * BOARD_LEAN * BOARD_LEAN * (4.0f / 27.0f);
    return (clip(x * (1.0f / HEADROOM) + BOARD_LEAN) - rest) * (HEADROOM * BOARD_GAIN);
}

static void sid_char_board(sid_char *c, float *buf, uint32_t frames)
{
    const float pole = c->pole_board, lp = c->lp_board;
    float x1 = c->x1, y1 = c->y1, z = c->z;
    for (uint32_t i = 0; i < frames; ++i) {
        const float x = sid_amplifier(buf[i]);
        y1 = x - x1 + pole * y1;
        x1 = x;
        z += lp * (y1 - z);
        buf[i] = z;
    }
    c->x1 = x1;
    c->y1 = y1;
    c->z = z;
}

/* The filters keep what they hold; the last input is bent the new way, so nothing jumps. */
static void sid_char_set_hardware(void *cs, bool on)
{
    sid_char *c = (sid_char *)cs;
    if (on == (c->hardware != 0))
        return;
    c->hardware = on ? 1u : 0u;
    c->x1 = on ? sid_amplifier(c->in) : clip(c->in * (1.0f / HEADROOM)) * HEADROOM;
}

static void sid_char_process(void *cs, float *buf, uint32_t frames)
{
    sid_char *c = (sid_char *)cs;
    if (frames > 0)
        c->in = buf[frames - 1];
    if (c->hardware) {
        sid_char_board(c, buf, frames);
        return;
    }
    const float pole = c->dc_pole, lp = c->lp;
    float x1 = c->x1, y1 = c->y1, z = c->z;
    for (uint32_t i = 0; i < frames; ++i) {
        const float x = clip(buf[i] * (1.0f / HEADROOM)) * HEADROOM;
        y1 = x - x1 + pole * y1;
        x1 = x;
        z += lp * (y1 - z);
        buf[i] = z;
    }
    c->x1 = x1;
    c->y1 = y1;
    c->z = z;
}

const sc_character_api sc_sid_character = {
    "sid native",
    sizeof(sid_char),
    sid_char_init,
    sid_char_process,
    sid_char_set_hardware
};
