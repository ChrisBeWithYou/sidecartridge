/* TAPE: the whole band off a cassette, one amount from a polish to a worn copy.
 *
 *   recorded -> press and saturate -> [line, read at a wavering speed] -> + hiss -> low-pass
 *            -> + a low hump -> out
 *
 * Saturation is x (1 + g r) / (1 + g |x|), as in sc_tone.c: peaks are rounded, what lies under the
 * level r comes up, and the level stays. What decides is not |x| alone but |x + k dx|: tape fills
 * up sooner with highs than with lows, so a hat or a pulse edge is softened more than a bass note
 * of its size. The press is the same formula with a slow envelope for |x|: it leans on loud bars
 * by a decibel or two. Both are worked out from the middle and applied to every lane.
 *
 * Wow and flutter are a delay that moves. It is a sum of a (1 - cos), each with whole turns per
 * loop: nothing at the start of the loop, so the downbeat of a print is where it always was (one
 * frame late, for the interpolation), and never early elsewhere. Later in the loop the band can be
 * late by what the wow takes, up to four milliseconds at the top step. The depth is given
 * as a share of the speed, so a short loop with quicker turns is not further out of tune. After a
 * change the delay moves to its new course no faster than SLEW: a tape that catches up.
 *
 * The low-pass closes with the amount, 12 dB per octave. The hump is a wide one around 90 Hz, where a
 * playback head is strong. Only the middle has it, since the side has no lows.
 *
 * Hiss begins above HISS_FROM. It goes in before the low-pass, so a dull tape hisses dully.
 *
 * Bounded: the delay is at most REACH_MS and there is no feedback, so the line holds nothing from
 * further back than that. */
#include "sc_tape.h"
#include "sc_internal.h"

#include <math.h>
#include <string.h>

#define REACH_MS   7
#define SLEW       0.015f   /* a quarter of a semitone */
#define PRESS_MS   120.0f
#define HISS_FROM  0.6f
#define BUMP_HZ    90.0f
#define DAMP       1.41f    /* no resonance */

enum { LP1, LP2, LP3, DRIVE, EDGE, PRESS, EVEN, WOW, FLUTTER, HUMP, HISS, GAIN, COUNT };
_Static_assert(COUNT <= SC_MEDIUM_SET, "the set is too small");

typedef struct voicing {
    float open_hz, close_oct; /* the low-pass at the first touch, and octaves lower at the end */
    float drive, edge;        /* saturation, and how much sooner highs fill up */
    float press;
    float level;              /* r above: how loud this band usually is */
    float wow, flutter;       /* parts of a thousand of the speed, each way */
    float hump;
    float hiss;
    float gain;               /* makes up for what the rest takes, at the end */
} voicing;

/* Steady pulses show every waver, and their edges are most of what they are: the 8-bit chips get
 * less wow, less drive, more softening of edges and a higher low-pass, so they keep their bite. FM
 * has the hard highs that tape is kind to. The wavetable band is wide and smooth already: it
 * takes the most wow and hiss and the lowest low-pass, but is driven gently, since its loud styles would
 * sink and its soft ones rise. The 6581 is dark and driven by itself: least drive, a full low end. */
static const voicing k_voicing[SC_ENGINE_COUNT] = {
    [SC_ENGINE_CHIP] = { 17000.0f, 1.39f, 1.0f, 2.0f, 0.7f, 0.110f, 4.0f, 0.8f, 0.30f, 0.0018f, 1.0f },
    [SC_ENGINE_FM]   = { 16000.0f, 1.46f, 1.4f, 1.5f, 0.9f, 0.095f, 5.0f, 1.0f, 0.25f, 0.0024f, 1.0f },
    [SC_ENGINE_WAVE] = { 15000.0f, 1.58f, 1.05f, 1.0f, 0.65f, 0.115f, 6.0f, 1.2f, 0.20f, 0.0028f, 1.01f },
    [SC_ENGINE_SID]  = { 15000.0f, 1.45f, 0.8f, 1.4f, 1.0f, 0.112f, 4.5f, 1.0f, 0.30f, 0.0024f, 1.0f },
    [SC_ENGINE_QUAD] = { 17000.0f, 1.50f, 0.8f, 1.6f, 0.5f, 0.115f, 4.0f, 0.8f, 0.30f, 0.0018f, 1.0f },
    [SC_ENGINE_SAMPLER] = { 15000.0f, 1.50f, 1.1f, 1.1f, 0.8f, 0.105f, 5.0f, 1.0f, 0.25f, 0.0024f, 1.0f },
    [SC_ENGINE_DISC] = { 15000.0f, 1.50f, 1.1f, 1.1f, 0.8f, 0.105f, 5.0f, 1.0f, 0.25f, 0.0024f, 1.0f },
    [SC_ENGINE_OPL]  = { 16000.0f, 1.46f, 1.2f, 1.5f, 0.8f, 0.100f, 4.5f, 0.9f, 0.28f, 0.0022f, 1.0f },
    [SC_ENGINE_CART] = { 14000.0f, 1.40f, 1.1f, 1.1f, 0.8f, 0.105f, 5.0f, 1.0f, 0.25f, 0.0022f, 1.0f }
};

/* The wavers: how often about, and their share of the wow (the first two) or the flutter. */
static const struct { float hz, share; } k_waver[SC_TAPE_WAVERS] = {
    { 0.55f, 0.65f }, { 1.1f, 0.35f }, { 6.3f, 0.6f }, { 9.7f, 0.4f }
};

/* ---- Settings --------------------------------------------------------------------------------- */

static uint32_t line_size(uint32_t rate)
{
    uint32_t n = 256;
    while (n < rate * REACH_MS / 1000u + SC_MEDIUM_CELL + 4u)
        n *= 2;
    return n;
}

size_t sc__tape_floats(uint32_t rate)
{
    return (size_t)SC_MEDIUM_LANES * line_size(rate);
}

void sc__tape_init(sc_tape *t, float *mem, const float *noise, uint32_t rate)
{
    memset(t, 0, sizeof *t);
    sc__medium_init(&t->m, rate);
    for (int l = 0; l < SC_MEDIUM_LANES; ++l)
        t->line[l] = mem + (size_t)l * line_size(rate);
    t->mask = line_size(rate) - 1u;
    t->rate = (float)rate;
    t->d = t->d_to = 1.0f;
    t->d_max = (float)(rate * REACH_MS / 1000u);
    t->env_fall = 1.0f - 1000.0f / (PRESS_MS * (float)rate);
    t->noise = noise;
    sc__medium_lowpass(BUMP_HZ, t->rate, DAMP, t->bump);
}

static void make(const void *fx, float amount, uint8_t engine, float s[SC_MEDIUM_SET])
{
    const sc_tape *t = fx;
    const voicing *v = &k_voicing[engine];
    memset(s, 0, SC_MEDIUM_SET * sizeof(float));
    sc__medium_lowpass(v->open_hz * sc__exp2(-v->close_oct * amount), t->rate, DAMP, s);
    s[DRIVE] = v->drive * amount;
    s[EDGE] = v->edge;
    s[PRESS] = v->press * amount;
    s[EVEN] = (1.0f + s[DRIVE] * v->level) * (1.0f + s[PRESS] * v->level);
    s[WOW] = 0.001f * v->wow * amount * (0.25f + 0.75f * amount); /* the low steps stay in tune */
    s[FLUTTER] = 0.001f * v->flutter * amount;
    s[HUMP] = v->hump * amount;
    s[HISS] = amount > HISS_FROM ? v->hiss * (amount - HISS_FROM) / (1.0f - HISS_FROM) : 0.0f;
    s[GAIN] = 1.0f + (v->gain - 1.0f) * amount;
}

float sc__tape_delay(const sc_tape *t, const float s[SC_MEDIUM_SET], int32_t pos, int32_t loop)
{
    float d = 1.0f;
    for (int k = 0; k < SC_TAPE_WAVERS; ++k) {
        const float speed = s[k < 2 ? WOW : FLUTTER] * k_waver[k].share;
        if (speed > 0.0f)
            d += speed * (float)loop / (3.14159265f * (float)t->turns[k]) *
                 sc__rise_turn(sc__turn_at(pos, t->turns[k], loop));
    }
    return d < t->d_max ? d : t->d_max;
}

static void on_rest(void *fx)
{
    sc_tape *t = fx;
    memset(t->low, 0, sizeof t->low);
    memset(t->hump, 0, sizeof t->hump);
    memset(t->used, 0, sizeof t->used); /* a line is emptied when it is needed again */
    t->env = t->last = 0.0f;
    t->d = t->d_to = 1.0f;
}

static void on_loop(void *fx, int32_t loop)
{
    sc_tape *t = fx;
    int32_t least = 1;
    for (int k = 0; k < SC_TAPE_WAVERS; ++k) {
        t->turns[k] = sc__turns(k_waver[k].hz, loop, t->rate, least);
        least = t->turns[k] + 1;
    }
}

static void on_cell(void *fx, const sc_medium *m, uint32_t seed, bool fresh)
{
    sc_tape *t = fx;
    const int32_t end = m->pos + m->len < m->loop ? m->pos + m->len : 0;
    const float to = sc__tape_delay(t, m->to, end, m->loop), most = SLEW * (float)m->len;
    t->d = fresh ? sc__tape_delay(t, m->from, m->pos, m->loop) : t->d_to;
    t->d_to = fresh || fabsf(to - t->d) <= most ? to : to > t->d ? t->d + most : t->d - most;
    const uint64_t h = sc_mix64(((uint64_t)seed << 32 | 0x7A9Eu) ^
                                (uint64_t)(m->pos / SC_MEDIUM_CELL) * 0x9E3779B97F4A7C15ULL);
    t->hiss_at[0] = (int32_t)(h & (SC_NOISE_LEN - 1u));
    t->hiss_at[1] = (int32_t)(h >> 32 & (SC_NOISE_LEN - 1u));
}

static void on_cut(void *fx, float x)
{
    sc_tape *t = fx;
    t->d_to = t->d + (t->d_to - t->d) * x;
}

static bool at_home(const void *fx)
{
    return ((const sc_tape *)fx)->d_to == 1.0f;
}

/* ---- Sound --------------------------------------------------------------------------------------- */

/* The gain for each frame, from the middle. */
static void press(sc_tape *t, const float *s, const float *x, float *h, int32_t n)
{
    const float drive = s[DRIVE], edge = s[EDGE], hold = s[PRESS], even = s[EVEN], fall = t->env_fall;
    float env = t->env, last = t->last;
    for (int32_t i = 0; i < n; ++i) {
        const float a = fabsf(x[i]), size = fabsf(x[i] + edge * (x[i] - last));
        last = x[i];
        env *= fall;
        if (a > env)
            env = a;
        h[i] = even / ((1.0f + drive * size) * (1.0f + hold * env));
    }
    t->env = env;
    t->last = last;
}

static void on_run(void *fx, const sc_medium *m, const float s[SC_MEDIUM_SET], int32_t at,
                   const sc_medium_job *job, float *const lane[SC_MEDIUM_LANES], int32_t n)
{
    sc_tape *t = fx;
    const uint32_t mask = t->mask, now = t->now;
    float h[SC_MEDIUM_CELL], w[4][SC_MEDIUM_CELL];
    uint32_t from[SC_MEDIUM_CELL];
    press(t, s, lane[SC_LANE_MID], h, n);

    /* Between the samples: four points, third order. The same places for every lane. */
    const float over = 1.0f / (float)m->len, d_step = (t->d_to - t->d) * over;
    for (int32_t i = 0; i < n; ++i) {
        const float d = t->d + d_step * (float)(at + i);
        const int32_t whole = (int32_t)d;
        const float f = d - (float)whole, f2 = f * f, f3 = f2 * f;
        from[i] = now + (uint32_t)i - (uint32_t)whole;
        w[0][i] = 0.5f * (2.0f * f2 - f3 - f);
        w[1][i] = 1.5f * f3 - 2.5f * f2 + 1.0f;
        w[2][i] = 2.0f * f2 - 1.5f * f3 + 0.5f * f;
        w[3][i] = 0.5f * (f3 - f2);
    }

    const float gain = s[GAIN], fall = (m->noise_to - m->noise) * over; /* of the noise, frame by frame */
    const bool noisy = s[HISS] > 0.0f && m->noise > 0.0f;
    const float c1 = s[LP1], c2 = s[LP2], c3 = s[LP3];
    const float b1 = t->bump[0], b2 = t->bump[1], b3 = t->bump[2];
    for (int l = 0; l < SC_MEDIUM_LANES; ++l) {
        float *x = lane[l], *line = t->line[l];
        if (!x) {
            t->used[l] = 0;
            continue;
        }
        if (!t->used[l]) {
            memset(line, 0, ((size_t)mask + 1u) * sizeof(float));
            memset(&t->low[l], 0, sizeof t->low[l]);
            memset(&t->hump[l], 0, sizeof t->hump[l]);
            t->used[l] = 1;
        }
        for (int32_t i = 0; i < n; ++i)
            line[(now + (uint32_t)i) & mask] = x[i] * h[i];
        for (int32_t i = 0; i < n; ++i) {
            const uint32_t p = from[i];
            x[i] = w[0][i] * line[(p + 1u) & mask] + w[1][i] * line[p & mask] +
                   w[2][i] * line[(p - 1u) & mask] + w[3][i] * line[(p - 2u) & mask];
        }
        const int side = l & 1;
        if (noisy && (l < SC_LANE_STEM || job->stem_noise)) {
            const uint32_t place = (uint32_t)(t->hiss_at[side] + at);
            const float g = side ? 0.7f * s[HISS] : s[HISS];
            for (int32_t i = 0; i < n; ++i)
                x[i] += g * (m->noise + fall * (float)(at + i)) * t->noise[(place + (uint32_t)i) & (SC_NOISE_LEN - 1u)];
        }
        float unused;
        sc_pole2 z = t->low[l];
        if (side) {
            for (int32_t i = 0; i < n; ++i)
                x[i] = sc__pole2(&z, c1, c2, c3, x[i], &unused) * gain;
        } else {
            sc_pole2 b = t->hump[l];
            const float hump = s[HUMP];
            for (int32_t i = 0; i < n; ++i) {
                float band;
                const float y = sc__pole2(&z, c1, c2, c3, x[i], &unused);
                (void)sc__pole2(&b, b1, b2, b3, y, &band);
                x[i] = (y + hump * band) * gain;
            }
            t->hump[l] = b;
        }
        t->low[l] = z;
    }
    t->now = now + (uint32_t)n;
}

/* ---- The effect ------------------------------------------------------------------------------------ */

static const sc_medium_ops k_ops = { make, on_rest, on_loop, on_cell, on_cut, at_home, on_run };

void sc__tape_clear(sc_tape *t)
{
    sc__medium_clear(&t->m, &k_ops, t);
}

void sc__tape_process(sc_tape *t, const sc_medium_job *job)
{
    sc__medium_process(&t->m, &k_ops, t, job);
}

bool sc__tape_ringing(const sc_tape *t)
{
    return t->m.on && t->m.noise_to > 0.0f && t->m.to[HISS] > 0.0f;
}
