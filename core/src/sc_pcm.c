/* The sample player of the drum kits: short hits from constant tables, the way the chips did it.
 *
 *   table -> read at its own low rate -> the chip's reduction -> held -> level
 *
 *  - The machines of the time played kick, snare and toms as short samples at a few thousand values a
 *    second, with nothing to smooth the steps. The steps are the sound: they put a rough copy of
 *    the hit above half its rate. So there is no interpolation. A step that falls inside a frame
 *    is weighed by when it fell, which keeps the staircase on time at any output rate.
 *  - Three reductions (sc_pcm_way). 8 bits, for the FM engine. One bit a step, for the 8-bit one:
 *    a counter of 64 steps to each side that can only go up or down, so loud highs cannot keep up and
 *    come out dull and gritty. Sixteen levels, for the 6581-style and the four-channel engine:
 *    a tail is cut to nothing where it falls under half a level.
 *  - How hard a hit is struck scales it after the reduction, on the curve of the other kits.
 *  - A kit here has samples for some drums only. Hats, cymbals and the stick stay the engine's own:
 *    sc__pcm_base() says which of its kits they come from.
 *
 * Macros, read once per hit:
 *   Tone    speed x0.75 at 0, x1 at 0.3, x1.4 at 1; pitch goes with it, as it did
 *   Shape   as recorded up to 0.25, cut down to 0.4 of the length at 1
 *   Motion  starts up to twice as fast and falls to its speed
 *   Space   nothing: a sample has the tail it has
 *
 * Position is counted from note on in whole numbers and nothing is read of what came before, so a
 * loop repeats exactly and the output does not depend on the block size. */
#include "sc_pcm.h"
#include "sc_internal.h"
#include "sc_pcm_data.h"
#include "band_tables.h" /* sc_band_drum_voice */

#include <string.h>

#define ONE        (1u << 24)
#define STEP_MAX   (64u << 24)
#define TICK       32          /* frames between two looks at the bend */
#define FADE       64u         /* frames a hit is faded over where it is cut, and at its end */
#define DELTA_HZ   SC_PCM_DELTA_HZ
#define BEND_S     0.030f

/* ---- Kits (tune them here) ------------------------------------------------------------ */

static const sc_pcm_hit k_hits[SC_KIT_COUNT - SC_KIT_BANKED][SC_BAND_DV_COUNT] = {
    /* Hits of our own engines on top of each other, driven hard. */
    [SC_KIT_SAMPLED - SC_KIT_BANKED] = {
        [SC_BAND_DV_KICK]      = { &sc_pcm_hard_kick, 1.00f, 0.95f },
        [SC_BAND_DV_SNARE]     = { &sc_pcm_hard_snare, 1.00f, 0.90f },
        [SC_BAND_DV_TOM_FLOOR] = { &sc_pcm_hard_tom, 0.80f, 0.72f },
        [SC_BAND_DV_TOM_LOW]   = { &sc_pcm_hard_tom, 1.00f, 0.72f },
        [SC_BAND_DV_TOM_MID]   = { &sc_pcm_hard_tom, 1.26f, 0.72f },
        [SC_BAND_DV_TOM_HI]    = { &sc_pcm_hard_tom, 1.59f, 0.72f } },
    /* A drummer's kit, recorded. */
    [SC_KIT_REAL - SC_KIT_BANKED] = {
        [SC_BAND_DV_KICK]      = { &sc_pcm_real_kick, 1.00f, 0.95f },
        [SC_BAND_DV_SNARE]     = { &sc_pcm_real_snare, 1.00f, 0.92f },
        [SC_BAND_DV_TOM_FLOOR] = { &sc_pcm_real_tom, 0.80f, 0.80f },
        [SC_BAND_DV_TOM_LOW]   = { &sc_pcm_real_tom, 1.00f, 0.80f },
        [SC_BAND_DV_TOM_MID]   = { &sc_pcm_real_tom, 1.26f, 0.80f },
        [SC_BAND_DV_TOM_HI]    = { &sc_pcm_real_tom, 1.59f, 0.80f } }
};

/* Who plays the hats, the cymbals and the stick. */
static const uint8_t k_rest[SC_KIT_COUNT - SC_KIT_BANKED] = {
    [SC_KIT_SAMPLED - SC_KIT_BANKED] = SC_VOICE_KIT + SC_KIT_TIGHT,
    [SC_KIT_REAL - SC_KIT_BANKED] = SC_SEAT_DRUMS
};

static bool sampled(uint8_t voice)
{
    return SC_VOICE_IS_KIT(voice) && voice >= SC_VOICE_KIT + SC_KIT_BANKED;
}

const sc_pcm_hit *sc__pcm_hit(uint8_t voice, uint8_t drum)
{
    if (!sampled(voice) || drum >= SC_BAND_DV_COUNT)
        return NULL;
    const sc_pcm_hit *h = &k_hits[voice - SC_VOICE_KIT - SC_KIT_BANKED][drum];
    return h->sample ? h : NULL;
}

uint8_t sc__pcm_base(uint8_t voice)
{
    return sampled(voice) ? k_rest[voice - SC_VOICE_KIT - SC_KIT_BANKED] : voice;
}

/* ---- Reading ---------------------------------------------------------------------------- */

static uint32_t count_of(const sc_pcm_voice *v)
{
    return v->way == SC_PCM_DELTA ? v->s->delta_count : v->s->held_count;
}

/* The value at v->at. The one-bit way has to pass every step in turn. */
static float value_at(sc_pcm_voice *v)
{
    if (v->way == SC_PCM_DELTA) {
        const uint32_t i = v->at;
        if ((v->s->delta[i >> 3] >> (i & 7u)) & 1u)
            v->counter = (uint8_t)(v->counter <= 125u ? v->counter + 2u : v->counter);
        else
            v->counter = (uint8_t)(v->counter >= 2u ? v->counter - 2u : v->counter);
        return (float)((int)v->counter - 64) * (1.0f / 64.0f);
    }
    const int x = (int)v->s->held[v->at] - 128;
    if (v->way == SC_PCM_HELD4) {
        const int level = (x + 128 + 8) / 16 - 8; /* nearest of sixteen */
        return (float)(level > 7 ? 7 : level) * (1.0f / 8.0f);
    }
    return (float)x * (1.0f / 128.0f);
}

static void set_step(sc_pcm_voice *v)
{
    const float s = (float)v->base * (1.0f + v->bend);
    v->step = s < (float)STEP_MAX ? (uint32_t)s : STEP_MAX;
    if (v->step == 0u)
        v->step = 1u;
    v->per_step = 1.0f / (float)v->step;
}

/* Straight lines through (0, a), (mid, 1), (1, b). A NaN reads as 0. */
static float line(float m, float mid, float a, float b)
{
    if (!(m > 0.0f)) return a;
    if (m > 1.0f) m = 1.0f;
    return m < mid ? a + (1.0f - a) * (m / mid) : 1.0f + (b - 1.0f) * ((m - mid) / (1.0f - mid));
}

void sc__pcm_start(sc_pcm_voice *v, const sc_pcm_hit *hit, sc_pcm_way way, float sample_rate,
                   uint16_t velocity, const float macros[SC_MACROS])
{
    const float vel = (float)velocity * (1.0f / 65535.0f);
    const float motion = macros[SC_MACRO_MOTION] > 0.0f
                             ? (macros[SC_MACRO_MOTION] < 1.0f ? macros[SC_MACRO_MOTION] : 1.0f) : 0.0f;
    memset(v, 0, sizeof *v);
    v->s = hit->sample;
    v->way = (uint8_t)way;
    v->counter = 64u;
    v->gain = hit->level * (0.25f * vel + 0.75f * vel * vel);

    const double hz = way == SC_PCM_DELTA ? DELTA_HZ : (double)hit->sample->held_hz;
    const double step = hz * (double)(hit->speed * line(macros[SC_MACRO_TONE], 0.3f, 0.75f, 1.4f)) /
                        (double)sample_rate * (double)ONE;
    v->base = step < (double)STEP_MAX ? (uint32_t)step : STEP_MAX;
    if (v->base == 0u)
        v->base = 1u;
    /* At most this many frames: a bend only makes it end sooner. */
    const double frames = (double)count_of(v) * (double)ONE / (double)v->base *
                          (double)line(macros[SC_MACRO_SHAPE], 0.25f, 1.0f, 0.4f);
    v->left = frames < 4.0e9 ? (uint32_t)frames : 4000000000u;
    if (v->left < FADE)
        v->left = FADE;
    v->bend = motion;
    v->bend_mul = 1.0f - 1.0f / (BEND_S * sample_rate * (1.0f / (float)TICK) + 1.0f);
    v->tick = TICK;
    set_step(v);
    v->value = value_at(v);
}

/* On to the value `part` has reached. False at the end of the table, whose last value stays. */
static bool advance(sc_pcm_voice *v, uint32_t steps, uint32_t count)
{
    if (v->way != SC_PCM_DELTA) {
        const bool more = steps < count - v->at;
        v->at = more ? v->at + steps : count - 1u;
        v->value = value_at(v);
        return more;
    }
    for (; steps > 0u; --steps) {
        if (v->at + 1u >= count)
            return false;
        v->at++;
        v->value = value_at(v);
    }
    return true;
}

bool sc__pcm_render(sc_pcm_voice *v, float *buf, uint32_t frames, float *last)
{
    if (!v->s || v->left == 0u) {
        *last = 0.0f;
        return false;
    }
    const uint32_t count = count_of(v);
    float out = 0.0f;
    for (uint32_t i = 0; i < frames; ++i) {
        const float was = v->value;
        float x = was;
        v->part += v->step;
        if (v->part >= ONE) {
            const uint32_t steps = v->part >> 24;
            v->part &= ONE - 1u;
            if (!advance(v, steps, count) && v->left > FADE)
                v->left = FADE; /* a bend got here early */
            /* the new value has been there for this share of the frame */
            const float share = (float)v->part * v->per_step;
            x = was + (v->value - was) * (share < 1.0f ? share : 1.0f);
        }
        out = x * v->gain;
        if (v->left < FADE)
            out *= (float)v->left * (1.0f / (float)FADE);
        buf[i] += out;
        if (--v->left == 0u) {
            v->s = NULL;
            *last = 0.0f;
            return false;
        }
        if (--v->tick == 0u) {
            v->tick = TICK;
            if (v->bend > 0.0f) {
                v->bend = v->bend > 0.002f ? v->bend * v->bend_mul : 0.0f;
                set_step(v);
            }
        }
    }
    if (frames)
        *last = out;
    return true;
}
