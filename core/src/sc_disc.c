/* 32-bit disc era engine: two recordings to a note, in a hall.
 *
 *   recording a -> 4-point curve -> envelope --+
 *                                              +-> shelf -> level
 *   recording b -> 4-point curve -> envelope --+
 *
 * A machine of this time had a few megabytes for its sounds and voices to spare, so a sound was no longer
 * one short recording: a piano had strings behind it, a pad was two pads that never quite agree. That
 * is the sound, and what sets it off from the 16-bit sampler, which plays the same recordings:
 *
 *  - Two layers. The second has an instrument, a distance, a level and an attack of its own, and stands a
 *    few cents beside the first. Both read the bundled recordings (sc_smp_read.h).
 *  - A curve through four samples in place of the bell: it keeps the top the older chip rounded off.
 *  - Envelopes in smooth curves, with no steps in them.
 *  - Drift: the layers wander a few cents against each other, slowly, each its own way. It is counted
 *    from note on, so a note is the same every time and loops repeat.
 *  - The hall is the band's room (sc_room.c), set as large as a loop allows.
 *
 * Liberties. Up to 32 voices of two layers, where it had 24 of one. No hardware mode: it had places and a
 * hall of its own (sc_hardware.c).
 *
 * Position is a whole number of samples and 16 bits of fraction, counted from note on; modulation moves
 * on a tick of DISC_TICK frames from note on. Every note starts from the same state; one that takes over a
 * sounding voice fades that out.
 *
 * Macros, each neutral at the home value (Tone 0.3, Shape 0.25, Motion and Space 0):
 *   Tone    darker below, brighter above; on drums the speed of the recording, and pitch goes with it
 *   Shape   long to short: how fast it dies away, and what is held starts to die as well
 *   Motion  more drift between the layers, and vibrato after a moment; on drums a hit that falls
 *   Space   how long a note rings on after it was let go
 */
#include "sc_disc.h"
#include "sc_internal.h"
#include "sc_chip.h" /* SC__CHAR_DISC */
#include "sc_fx.h"
#include "sc_glide.h"
#include "sc_perc.h"
#include "sc_smp_read.h"
#include "band_tables.h" /* sc_band_drum_voice: the ids a drums seat receives */

#include <string.h>

#define DISC_TICK   64
#define ONE         65536u
#define STEP_MAX    (16u * ONE)
#define DECLICK_S   0.002f
#define DB          0.16609640f /* log2(10) / 20: decibels to octaves of level */
#define VIB_HZ      5.0f
#define VIB_WAIT_S  0.3f
#define RELEASE_MAX_MS 620.0f   /* with the hall after it still inside the shortest loop, or that would not repeat */
#define SILENT_DB   72.0f       /* a release has fallen this far after its time */
#define GONE        0.00025f    /* and a level under this ends it */
#define LAYERS      2
#define DRIFT_CENTS 9.0f        /* that Motion adds, each way */

/* ---- Patches ----------------------------------------------------------------------- */

typedef struct disc_layer {
    uint8_t ins;                /* 1 + sc_smp_instrument_id; 0: no such layer */
    int8_t  semis;              /* plays this far from the note */
    float   gain;               /* the second one's: beside the first */
    float   cents;
    float   attack_ms;
} disc_layer;

typedef struct disc_patch {
    float      gain;            /* of both; 0: the engine does not have this instrument */
    disc_layer a, b;
    float      dies;            /* dB a second from the start on, on top of what the recordings do */
    float      release_ms;      /* to silence */
    float      soft;            /* 0..1: how much duller a soft note is */
    float      drift;           /* cents, each way, at Motion 0 */
    float      vib, vib_motion; /* semitones at Motion 0; added at 1 */
    float      slide_semi, slide_ms; /* pitch at the start, falling to the note */
} disc_patch;

#define INS(name) (1 + SC_SMP_I_##name)
#define NONE { 0, 0, 0.0f, 0.0f, 0.0f }

static const disc_patch k_patch[SC_SEAT_DRUMS] = {
    [SC_SEAT_CHORDS]  = { 1.020f, { INS(TINE_PIANO), 0, 1.0f, -3.0f, 0.0f }, { INS(GRAND_PIANO), 0, 0.55f, 3.0f, 0.0f },
                          0.0f, 240.0f, 0.6f, 1.0f, 0.0f, 0.10f, 0.0f, 0.0f },
    [SC_SEAT_BASS]    = { 1.780f, { INS(FINGER_BASS), 0, 1.0f, 0.0f, 0.0f }, { INS(PICK_BASS), 0, 0.30f, 4.0f, 0.0f },
                          0.0f, 90.0f, 0.5f, 0.0f, 0.0f, 0.15f, 0.0f, 0.0f },
    [SC_SEAT_ARP]     = { 1.220f, { INS(HARP), 0, 1.0f, -3.0f, 0.0f }, { INS(VIBES), 0, 0.50f, 4.0f, 0.0f },
                          0.0f, 420.0f, 0.4f, 1.0f, 0.0f, 0.15f, 0.0f, 0.0f },
    [SC_SEAT_LEAD]    = { 1.080f, { INS(FLUTE), 0, 1.0f, -3.0f, 8.0f }, { INS(CHOIR), 0, 0.40f, 5.0f, 60.0f },
                          0.0f, 160.0f, 0.4f, 2.0f, 0.0f, 0.30f, 0.0f, 0.0f },
    [SC_SEAT_SECTION] = { 0.630f, { INS(STRINGS), 0, 1.0f, -5.0f, 70.0f }, { INS(WARM_PAD), 0, 0.70f, 6.0f, 120.0f },
                          0.0f, 420.0f, 0.4f, 3.0f, 0.0f, 0.12f, 0.0f, 0.0f }
};

/* ---- Kits -------------------------------------------------------------------------- */

typedef struct disc_hit {
    uint16_t zone, under;       /* sc_smp_zone_id; what lies under it, 0: nothing (zone 0 is no drum) */
    float    semis;
    float    level, more;       /* peak of a full hit; the lower one's beside it */
    float    dies;              /* dB a second on top */
} disc_hit;

#define Z(name) SC_SMP_Z_##name

enum { KIT_OWN = 0, KIT_ROWS = 1 + SC_KIT_COUNT };
#define KIT_ROW(kit) (1 + (kit))

#include "sc_disc_kits.h"
#include "sc_disc_bank.h"

/* An effect sound: a note that ignores note off. In a timed one `ride` moves pitch, shelf and level. */
typedef struct disc_fx {
    uint16_t   zone;            /* a drum to play as the first layer, 0: p.a.ins */
    disc_patch p;
    sc_fx_ride ride;
} disc_fx;

#include "sc_fx_disc.h"

/* ---- Voice ------------------------------------------------------------------------- */

typedef struct disc_voice {
    smp_reader r[LAYERS];
    double     base[LAYERS];    /* step at the nominal pitch, in samples */
    const disc_patch *p;        /* of a note */
    uint32_t   sr;
    uint32_t   frac[LAYERS], inc[LAYERS]; /* how far past r.w[1], and per frame, in 65536ths of a sample */
    float      level[LAYERS];   /* gain, zone and stroke */
    float      env[LAYERS];     /* 1 at the start, dying */
    float      rise[LAYERS];    /* 0..1: the attack */
    float      climb[LAYERS];   /* what is left of it after a tick, as a factor */
    float      falling[LAYERS]; /* factor per tick in the loop */
    float      amp[LAYERS], amp_step[LAYERS]; /* ramping over the tick */
    float      dying, ending;   /* factor per tick: before the loop, and once let go */
    float      dies, release_ms;
    float      slide;           /* semitones away from the note */
    union {
        float    slide_mul;
        uint32_t span;          /* a timed effect, which has no slide: frames in all */
    };
    float      lp, lp_c;        /* one-pole low-pass */
    float      shelf, shelf_step;
    float      stroke;
    float      macros[SC_MACROS];
    uint32_t   age;             /* ticks since note on */
    float      last_out;
    float      declick, declick_step;
    uint8_t    pitch;
    uint8_t    left;            /* frames left in this tick */
    uint8_t    released, landing, ended;
    uint8_t    fx;              /* the id of an effect sound, else 0 */
    uint8_t    drum;            /* 1 + sc_band_drum_voice of a hit, else 0 */
    uint8_t    hot;             /* its peaks are rounded off */
} disc_voice;

_Static_assert(sizeof(disc_voice) <= SC_VOICE_STATE_MAX, "voice state too large");

static float unit(float m) { return m > 0.0f ? (m < 1.0f ? m : 1.0f) : 0.0f; } /* a NaN reads as 0 */

/* Straight lines through (0, a), (mid, b), (1, c). */
static float macro_line(float m, float mid, float a, float b, float c)
{
    return m < mid ? a + (b - a) * (m / mid) : b + (c - b) * ((m - mid) / (1.0f - mid));
}

static float fall_per_tick(const disc_voice *v, float db_per_s)
{
    return sc__fx_exp2(-db_per_s * DB * (float)DISC_TICK / (float)v->sr);
}

static double semis_up(float semis) { return (double)sc__fx_exp2(semis * (1.0f / 12.0f)); }

static const sc_smp_zone *zone_for(uint8_t ins, int key)
{
    const sc_smp_instrument *in = &sc_smp_instruments[ins - 1];
    const sc_smp_zone *z = &sc_smp_zones[in->first_zone];
    int k = 0;
    while (k + 1 < in->zone_count && key > z[k].key_hi)
        ++k;
    return z + k;
}

static const disc_patch *patch_for(uint8_t voice)
{
    if (voice < SC_SEAT_DRUMS)
        return &k_patch[voice];
    if (SC_VOICE_IS_INSTRUMENT(voice) && k_bank[SC_VOICE_INDEX(voice)].gain > 0.0f)
        return &k_bank[SC_VOICE_INDEX(voice)];
    return &k_patch[SC_SEAT_CHORDS];
}

static int kit_row(uint8_t voice)
{
    if (!SC_VOICE_IS_KIT(voice))
        return KIT_OWN;
    const int row = KIT_ROW(voice - SC_VOICE_KIT);
    return k_kit[row][SC_BAND_DV_KICK].level > 0.0f ? row : KIT_OWN;
}

static void disc_voice_init(void *vs, uint32_t sample_rate)
{
    disc_voice *v = (disc_voice *)vs;
    memset(v, 0, sizeof *v);
    v->p = &k_patch[SC_SEAT_CHORDS];
    v->sr = sample_rate;
    v->ended = 1;
}

/* What Tone leaves of the top. A hit has none of it: there Tone is the speed. */
static float shelf_for(const disc_voice *v)
{
    return v->drum ? 1.0f : v->stroke * macro_line(v->macros[SC_MACRO_TONE], 0.3f, 0.08f, 1.0f, 2.0f);
}

/* Shape and Space, in factors per tick. Pure: running it again changes nothing in a sounding note. */
static void apply_shape(disc_voice *v)
{
    const float shape = v->macros[SC_MACRO_SHAPE];
    const float cut = shape > 0.25f ? (shape - 0.25f) * (1.0f / 0.75f) : 0.0f;
    const float dies = v->dies + cut * cut * 80.0f;
    v->dying = fall_per_tick(v, dies);
    for (int k = 0; k < LAYERS; ++k) {
        const sc_smp_zone *z = v->r[k].z;
        if (!z)
            continue;
        const float speed = (float)(v->base[k] * (double)v->sr * 65536.0 / (double)z->rate_q16);
        v->falling[k] = fall_per_tick(v, dies + 0.1f * (float)z->decay_cb_s * speed *
                                                    macro_line(shape, 0.25f, 0.4f, 1.0f, 2.5f));
    }
    const float ms = v->release_ms * macro_line(shape, 0.25f, 1.5f, 1.0f, 0.5f) *
                     (1.0f + 5.0f * v->macros[SC_MACRO_SPACE]);
    v->ending = fall_per_tick(v, SILENT_DB * 1000.0f / (ms < 4.0f ? 4.0f : ms < RELEASE_MAX_MS ? ms : RELEASE_MAX_MS));
}

static double step_of(const disc_voice *v, const sc_smp_zone *z)
{
    return (double)z->rate_q16 / 65536.0 / (double)v->sr;
}

static void start_hit(disc_voice *v, uint8_t voice, uint8_t drum, uint16_t velocity)
{
    const int row = kit_row(voice);
    const bool perc = SC_IS_PERC_VOICE(drum);
    const disc_hit *h = perc ? &k_perc[drum - SC_BAND_DV_COUNT] : drum < SC_BAND_DV_COUNT ? &k_kit[row][drum] : &k_unknown;
    const float vel = (float)velocity * (1.0f / 65535.0f);
    v->drum = (uint8_t)(1u + drum);
    /* The velocity curve of the other kits, so accents and ghosts sit the same. */
    const float level = h->level * (1.0f / 0.89f) * (0.25f * vel + 0.75f * vel * vel) *
                        (perc ? k_perc_level[row][drum - SC_BAND_DV_COUNT] : 1.0f);
    v->hot = drum == SC_BAND_DV_CLAP; /* nearly all peak: recorded hot, or it is not heard */
    const uint16_t zone[LAYERS] = { h->zone, h->under };
    for (int k = 0; k < LAYERS && (k == 0 || zone[k]); ++k) {
        const sc_smp_zone *z = &sc_smp_zones[zone[k]];
        smp_open(&v->r[k], z);
        v->level[k] = k ? level * h->more : level;
        v->env[k] = v->rise[k] = 1.0f;
        v->base[k] = step_of(v, z) * semis_up(h->semis + (perc ? k_perc_semis[row] : 0.0f)) *
                     (double)macro_line(v->macros[SC_MACRO_TONE], 0.3f, 0.75f, 1.0f, 1.4f);
    }
    v->slide = 12.0f * v->macros[SC_MACRO_MOTION];
    v->slide_mul = 1.0f - (float)DISC_TICK / (0.03f * (float)v->sr);
    v->shelf = 1.0f;
    v->dies = h->dies;
    v->release_ms = 40.0f;
    apply_shape(v);
}

static void disc_note_on(void *vs, uint8_t role, uint8_t pitch, uint16_t velocity,
                         const float macros[SC_MACROS])
{
    disc_voice *v = (disc_voice *)vs;
    const float tail = v->last_out; /* what a taken-over voice was playing */
    disc_voice_init(v, v->sr);
    v->declick = tail;
    v->declick_step = (tail < 0.0f ? -tail : tail) / (DECLICK_S * (float)v->sr);
    v->last_out = tail;
    v->ended = 0;
    v->pitch = pitch;
    for (int i = 0; i < SC_MACROS; ++i)
        v->macros[i] = unit(macros[i]);
    if (role == SC_SEAT_DRUMS || SC_VOICE_IS_KIT(role)) {
        start_hit(v, role, pitch, velocity);
        return;
    }
    v->fx = SC_VOICE_IS_FX(role) ? role : 0u;
    const disc_fx *fx = v->fx ? &k_fx[role - SC_VOICE_FX] : NULL;
    const disc_patch *p = v->p = fx ? &fx->p : patch_for(role);
    const float vel = (float)velocity * (1.0f / 65535.0f);
    const float level = p->gain * (0.35f * vel + 0.65f * vel * vel);
    for (int k = 0; k < LAYERS; ++k) {
        const disc_layer *y = k ? &p->b : &p->a;
        const bool drum = k == 0 && fx && fx->zone;
        if (!drum && !y->ins)
            continue;
        const int key = pitch + y->semis;
        const sc_smp_zone *z = drum ? &sc_smp_zones[fx->zone] : zone_for(y->ins, key);
        smp_open(&v->r[k], z);
        v->level[k] = level * y->gain * sc__fx_exp2(0.1f * (float)z->level_cb * DB);
        v->base[k] = step_of(v, z) * smp_ratio(key - z->root_key) * semis_up(0.01f * y->cents);
        v->env[k] = 1.0f;
        v->rise[k] = y->attack_ms > 0.0f ? 0.0f : 1.0f;
        /* 1 - e^-3 of the way in its time, as a capacitor would */
        v->climb[k] = y->attack_ms > 0.0f ?
            sc__fx_exp2(-4.328f * (float)DISC_TICK / (y->attack_ms * 0.001f * (float)v->sr)) : 0.0f;
    }
    const float corner = 900.0f + 2.0f * 8.1758f * (float)smp_ratio(pitch);
    v->lp_c = 1.0f - sc__fx_exp2(-9.0647203f * (corner < 7000.0f ? corner : 7000.0f) / (float)v->sr);
    v->slide = p->slide_semi;
    v->slide_mul = p->slide_ms > 0.0f ?
        1.0f - 1.0f / (1.0f + p->slide_ms * 0.001f * (float)v->sr / (float)DISC_TICK) : 0.0f;
    if (SC_FX_TIMED(role))
        v->span = 2u * v->sr;
    v->stroke = 1.0f - p->soft * (1.0f - vel);
    v->shelf = shelf_for(v);
    v->dies = p->dies;
    v->release_ms = p->release_ms;
    apply_shape(v);
}

static void disc_note_off(void *vs)
{
    disc_voice *v = (disc_voice *)vs;
    if (v->fx || (v->drum && v->drum != 1 + SC_BAND_DV_HH_OPEN))
        return;
    v->released = 1;
}

static void disc_set_macro(void *vs, uint8_t macro, float value)
{
    disc_voice *v = (disc_voice *)vs;
    if (macro >= SC_MACROS || v->drum) /* a drum hit keeps the macros it started with */
        return;
    v->macros[macro] = unit(value);
    apply_shape(v);
}

static void disc_set_span(void *vs, uint32_t frames)
{
    disc_voice *v = (disc_voice *)vs;
    if (SC_FX_TIMED(v->fx))
        v->span = frames;
}

static void disc_set_glide(void *vs, float semis, uint32_t frames)
{
    disc_voice *v = (disc_voice *)vs;
    if (v->drum || v->fx)
        return;
    v->slide = semis;
    v->slide_mul = sc__glide_rate(semis, (float)frames * (1.0f / (float)DISC_TICK));
}

/* Another note of the chord on the same recordings: they read on, only faster. */
static void disc_set_arp(void *vs, int8_t semi)
{
    disc_voice *v = (disc_voice *)vs;
    if (v->drum || v->fx)
        return;
    int key = v->pitch + semi;
    while (key > 127)
        key -= 12;
    key = key < 0 ? 0 : key;
    for (int k = 0; k < LAYERS; ++k) {
        const disc_layer *y = k ? &v->p->b : &v->p->a;
        if (!v->r[k].z)
            continue;
        const double was = v->base[k];
        v->base[k] = step_of(v, v->r[k].z) * smp_ratio(key + y->semis - v->r[k].z->root_key) * semis_up(0.01f * y->cents);
        const double step = (double)v->inc[k] * (v->base[k] / was) + 0.5;
        v->inc[k] = step < (double)STEP_MAX ? (uint32_t)step : STEP_MAX;
    }
}

/* ---- Rendering ----------------------------------------------------------------------- */

/* Close to a sine, `tenths` tenths of a turn a second, `at` of a turn in. */
static float wave(const disc_voice *v, uint32_t tenths, float at)
{
    const uint32_t turn = v->sr * 10u;
    float t = (float)(uint32_t)((uint64_t)v->age * DISC_TICK * tenths % turn) / (float)turn + at;
    t = 2.0f * (t >= 1.0f ? t - 1.0f : t) - 1.0f;
    return 4.0f * t * (1.0f - (t < 0.0f ? -t : t));
}

/* Semitones off the note at the coming tick, for layer k. */
static float sway(const disc_voice *v, int k)
{
    if (v->drum || v->fx)
        return 0.0f;
    const float motion = v->macros[SC_MACRO_MOTION], drift = v->p->drift + DRIFT_CENTS * motion;
    float semis = drift > 0.0f ? 0.01f * drift * wave(v, k ? 7u : 5u, k ? 0.0f : 0.5f) : 0.0f; /* from zero, apart */
    const float depth = v->p->vib + v->p->vib_motion * motion;
    const float in = (float)((uint64_t)v->age * DISC_TICK) / (float)v->sr - VIB_WAIT_S;
    if (depth > 0.0f && in > 0.0f)
        semis += depth * (in < 0.4f ? 2.5f * in : 1.0f) * wave(v, (uint32_t)(VIB_HZ * 10.0f + 0.5f), 0.0f);
    return semis;
}

static uint32_t bent(const disc_voice *v, int k, float semis)
{
    const double step = (semis == 0.0f ? v->base[k] : v->base[k] * semis_up(semis)) * (double)ONE + 0.5;
    return step < (double)STEP_MAX ? (uint32_t)step : STEP_MAX;
}

/* Pitch and level at the end of the coming tick. */
static void disc_tick(disc_voice *v)
{
    if (v->lp < 1.0e-12f && v->lp > -1.0e-12f)
        v->lp = 0.0f;
    float shelf = shelf_for(v);
    const bool timed = SC_FX_TIMED(v->fx);
    sc_fx_now now = { 0 };
    if (timed) { /* on zero at the last tick that ends within the span */
        sc__fx_at(&k_fx[v->fx - SC_VOICE_FX].ride, (v->age + 1u) * DISC_TICK,
                  v->span > DISC_TICK ? v->span - DISC_TICK : 0u, v->sr, &now);
        shelf = sc__fx_exp2(now.open);
    } else if (v->age > 0) {
        v->slide = v->slide_mul < 0.0f ? sc__glide_next(v->slide, v->slide_mul) : v->slide * v->slide_mul;
        if (v->slide < 0.005f && v->slide > -0.005f)
            v->slide = 0.0f;
    }
    bool sounds = false;
    for (int k = 0; k < LAYERS; ++k) {
        if (!v->r[k].z)
            continue;
        float to;
        if (timed) {
            v->inc[k] = bent(v, k, now.semi);
            to = v->level[k] * now.level * now.land;
            sounds = sounds || now.land > 0.0f;
        } else {
            v->inc[k] = bent(v, k, v->slide + sway(v, k));
            if (v->rise[k] < 1.0f && !v->released) { /* let go on the way up, it stays where it is */
                v->rise[k] = 1.0f - (1.0f - v->rise[k]) * v->climb[k];
                if (v->rise[k] > 0.999f)
                    v->rise[k] = 1.0f;
            }
            v->env[k] *= v->r[k].looped ? v->falling[k] : v->dying;
            if (v->released)
                v->env[k] *= v->ending;
            const float env = v->env[k] * v->rise[k];
            const bool lives = (env > GONE || (v->rise[k] < 1.0f && !v->released)) && v->r[k].over < 4;
            to = lives ? v->level[k] * env : 0.0f;
            sounds = sounds || lives;
            if (v->age == 0 && v->rise[k] >= 1.0f)
                v->amp[k] = to; /* a recording has a start of its own */
        }
        v->amp_step[k] = (to - v->amp[k]) * (1.0f / (float)DISC_TICK);
    }
    v->landing = !sounds;
    v->shelf_step = v->age == 0 ? 0.0f : (shelf - v->shelf) * (1.0f / (float)DISC_TICK);
    if (v->age == 0)
        v->shelf = shelf;
    v->age++;
}

/* Slope 1 at 0, flat at +-1 from +-1.5 on. */
static float bend(float x)
{
    if (x > 1.5f) return 1.0f;
    if (x < -1.5f) return -1.0f;
    return x - x * x * x * (4.0f / 27.0f);
}

#define HOT_TOP 0.95f

/* One layer inside one tick, added to `mix`: a curve through the four samples around the position. */
static void run_layer(disc_voice *v, int k, float *mix, uint32_t n)
{
    smp_reader *r = &v->r[k];
    int32_t *w = r->w;
    const uint32_t inc = v->inc[k];
    const float amp_step = v->amp_step[k];
    uint32_t frac = v->frac[k];
    float amp = v->amp[k];
    for (uint32_t i = 0; i < n; ++i) {
        const float t = (float)frac * (1.0f / 65536.0f);
        const float a = (float)w[0], b = (float)w[1], c = (float)w[2], d = (float)w[3];
        const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * d, c3 = 0.5f * (d - a) + 1.5f * (b - c);
        amp += amp_step;
        mix[i] += (((c3 * t + c2) * t + c1) * t + b) * (1.0f / 32768.0f) * amp;
        for (frac += inc; frac >= ONE; frac -= ONE) {
            w[0] = w[1];
            w[1] = w[2];
            w[2] = w[3];
            w[3] = smp_next(r);
        }
    }
    v->frac[k] = frac;
    v->amp[k] = amp;
}

static void disc_run(disc_voice *v, float *buf, uint32_t n)
{
    float mix[DISC_TICK] = { 0.0f };
    for (int k = 0; k < LAYERS; ++k)
        if (v->r[k].z)
            run_layer(v, k, mix, n);
    const bool open = v->shelf == 1.0f && v->shelf_step == 0.0f, hot = v->hot != 0;
    const float c = v->lp_c, shelf_step = v->shelf_step;
    float lp = v->lp, shelf = v->shelf, y = 0.0f;
    for (uint32_t i = 0; i < n; ++i) {
        const float x = mix[i];
        lp += c * (x - lp);
        shelf += shelf_step;
        y = open ? x : lp + shelf * (x - lp);
        if (hot)
            y = HOT_TOP * bend(y * (1.0f / HOT_TOP));
        buf[i] += y;
    }
    v->lp = lp;
    v->shelf = shelf;
    v->last_out = y;
}

static bool disc_render(void *vs, float *buf, uint32_t frames)
{
    disc_voice *v = (disc_voice *)vs;
    float *const start = buf;
    uint32_t left = frames;
    if (v->ended)
        v->last_out = 0.0f;
    while (left > 0 && !v->ended) {
        if (v->left == 0) {
            if (v->landing) { /* the last ramp has reached zero */
                v->ended = 1;
                v->last_out = 0.0f;
                break;
            }
            disc_tick(v);
            v->left = DISC_TICK;
        }
        const uint32_t n = left < v->left ? left : v->left;
        disc_run(v, buf, n);
        v->left = (uint8_t)(v->left - n);
        if (v->left == 0 && v->shelf_step != 0.0f && !SC_FX_TIMED(v->fx))
            v->shelf = shelf_for(v); /* where the ramp was going, without its rounding */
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

const sc_engine_api sc_disc_engine = {
    "disc",
    sizeof(disc_voice),
    1,
    SC__CHAR_DISC,
    disc_voice_init,
    disc_note_on,
    disc_note_off,
    disc_set_macro,
    disc_render,
    NULL, /* set_hardware */
    disc_set_span,
    disc_set_glide,
    disc_set_arp
};

/* ---- Native character: the way out ----------------------------------------------------
 *
 * A clean converter: a little warmth before it would clip, and what lies below hearing goes. */
#define LOW_HZ    18.0f
#define HEADROOM  1.8f

typedef struct disc_char { float pole, x1, y1; } disc_char;

_Static_assert(sizeof(disc_char) <= SC_CHAR_STATE_MAX, "character state too large");

static void disc_char_init(void *cs, uint32_t sample_rate)
{
    disc_char *c = (disc_char *)cs;
    memset(c, 0, sizeof *c);
    c->pole = 1.0f - 6.2831853f * LOW_HZ / (float)sample_rate;
}

static void disc_char_process(void *cs, float *buf, uint32_t frames)
{
    disc_char *c = (disc_char *)cs;
    const float pole = c->pole;
    float x1 = c->x1, y1 = c->y1;
    for (uint32_t i = 0; i < frames; ++i) {
        const float x = bend(buf[i] * (1.0f / HEADROOM)) * HEADROOM;
        y1 = x - x1 + pole * y1;
        x1 = x;
        buf[i] = y1;
    }
    c->x1 = x1;
    c->y1 = y1;
}

const sc_character_api sc_disc_character = {
    "disc native",
    sizeof(disc_char),
    disc_char_init,
    disc_char_process,
    NULL /* set_hardware */
};
