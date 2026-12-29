/* VINYL: the whole band off a record, one amount from a clean pressing to a much played one.
 *
 *   middle -> low cut ---------------+ rumble + surface + crackle -> low-pass -> out
 *   side   -> low cut, much higher --+ a surface and crackle of its own -> low-pass -> out
 *
 * A record keeps its lows in the middle, or the needle jumps: the side loses everything under
 * NARROW_HZ as the amount goes up, on top of what the mix takes from it already. The middle only loses
 * the lowest octave, so the kick gets lighter and a bass keeps its notes.
 *
 * The low-pass closes a little with the amount and swings once per turn of the record between
 * clearer and duller, as does the noise between louder and softer: the swish. A turn takes about
 * TURN_S seconds, made to fit the loop a whole number of times.
 *
 * Crackle. The loop is cut into slots of 5 ms. A hash of the slot says whether something is in it,
 * where in its first half, how loud, which way up and how far to one side: a tick of dust, or more
 * rarely a pop. Both shapes are shorter than half a slot, so no tick reaches out of its slot and
 * nothing has to be remembered from one to the next. Many are faint and few are loud. A take has the
 * same crackle on every pass and in every print; another take is another copy of the record.
 *
 * Rumble is three slow cosines with whole turns per loop, far down. All noise goes in ahead of the
 * low-pass, so that it belongs to the same record as the music.
 *
 * No wow. It would need a delay line and put the band late; the tape has both (sc_tape.c). So this
 * effect takes no time: every hit stays on its frame. All of it is linear in the music. */
#include "sc_vinyl.h"
#include "sc_internal.h"

#include <string.h>

#define TURN_S      1.8f     /* 33 1/3 per minute */
#define SLOT_HZ     200u
#define DUST_MS     0.7f
#define POP_MS      2.2f
#define NARROW_HZ   420.0f
#define THIN_HZ     38.0f    /* the low cut of the middle */
#define SWING_OCT   0.35f    /* of the low-pass over one turn, at the end */
#define DAMP        1.41f

enum { LP1, LP2, LP3, DULL1, DULL2, DULL3, THIN, NARROW, SURFACE, RUMBLE, DUST, DUST_LEVEL, POPS,
       POP_LEVEL, GAIN, COUNT };
_Static_assert(COUNT <= SC_MEDIUM_SET, "the set is too small");

typedef struct voicing {
    float open_hz, close_oct; /* the low-pass at the first touch, and octaves lower at the end */
    float surface, rumble;    /* the loudest they get */
    float dust, dust_level;   /* ticks per second at the end, and the loudest */
    float pops, pop_level;
    float gain;
} voicing;

/* Chips leave true silence between notes and have hard highs, so on them the surface is quieter and
 * the ticks fewer, or they would be heard as part of the drums; their low-pass stays higher. FM and
 * wavetable bands cover more. The 6581 brings a noise floor of its own kind: less surface again,
 * and it is dark to begin with. */
static const voicing k_voicing[SC_ENGINE_COUNT] = {
    [SC_ENGINE_CHIP] = { 17000.0f, 1.00f, 0.0018f, 0.0020f, 18.0f, 0.050f, 0.9f, 0.09f, 1.14f },
    [SC_ENGINE_FM]   = { 17000.0f, 1.18f, 0.0026f, 0.0028f, 24.0f, 0.060f, 1.2f, 0.10f, 1.10f },
    [SC_ENGINE_WAVE] = { 16000.0f, 1.19f, 0.0030f, 0.0030f, 26.0f, 0.065f, 1.3f, 0.11f, 1.09f },
    [SC_ENGINE_SID]  = { 16000.0f, 1.19f, 0.0020f, 0.0028f, 24.0f, 0.060f, 1.2f, 0.10f, 1.10f },
    [SC_ENGINE_QUAD] = { 17000.0f, 1.09f, 0.0018f, 0.0020f, 18.0f, 0.050f, 0.9f, 0.09f, 1.09f },
    [SC_ENGINE_SAMPLER] = { 16000.0f, 1.18f, 0.0026f, 0.0028f, 24.0f, 0.060f, 1.2f, 0.10f, 1.09f },
    [SC_ENGINE_DISC] = { 16000.0f, 1.18f, 0.0026f, 0.0028f, 24.0f, 0.060f, 1.2f, 0.10f, 1.09f },
    [SC_ENGINE_OPL]  = { 17000.0f, 1.18f, 0.0022f, 0.0024f, 21.0f, 0.055f, 1.0f, 0.10f, 1.10f },
    [SC_ENGINE_CART] = { 15000.0f, 1.10f, 0.0024f, 0.0028f, 22.0f, 0.055f, 1.1f, 0.10f, 1.09f }
};

static const float k_rumble_hz[SC_VINYL_RUMBLES] = { 23.0f, 31.0f, 44.0f };

/* ---- Settings --------------------------------------------------------------------------------- */

/* A falling, ringing tick that ends at zero. */
static int32_t shape_make(float *x, float ms, float hz, float rate)
{
    const int32_t n = (int32_t)(ms * rate / 1000.0f);
    for (int32_t i = 0; i < n; ++i) {
        const float left = 1.0f - (float)i / (float)n, turn = hz * (float)i / rate;
        x[i] = left * left * left * sc__cos_turn(turn - (float)(int32_t)turn);
    }
    return n;
}

void sc__vinyl_init(sc_vinyl *v, const float *noise, uint32_t rate)
{
    memset(v, 0, sizeof *v);
    sc__medium_init(&v->m, rate);
    v->rate = (float)rate;
    v->noise = noise;
    v->slot = (int32_t)(rate / SLOT_HZ);
    const float for_shapes = rate < 176400u ? (float)rate : 176400.0f;
    v->shape_len[0] = shape_make(v->shape, DUST_MS, 3800.0f, for_shapes);
    v->shape_len[1] = shape_make(v->shape + v->shape_len[0], POP_MS, 1100.0f, for_shapes);
}

/* A one-pole's share for a cutoff. */
static float pole(float hz, float rate)
{
    const float w = 6.2831853f * hz / rate;
    return w / (1.0f + w);
}

static void make(const void *fx, float amount, uint8_t engine, float s[SC_MEDIUM_SET])
{
    const sc_vinyl *v = fx;
    const voicing *k = &k_voicing[engine];
    const float hz = k->open_hz * sc__exp2(-k->close_oct * amount);
    memset(s, 0, SC_MEDIUM_SET * sizeof(float));
    sc__medium_lowpass(hz, v->rate, DAMP, s + LP1);
    sc__medium_lowpass(hz * sc__exp2(-SWING_OCT * amount), v->rate, DAMP, s + DULL1);
    s[THIN] = pole(THIN_HZ * amount, v->rate);
    s[NARROW] = pole(NARROW_HZ * amount, v->rate);
    s[SURFACE] = k->surface * amount * amount;
    s[RUMBLE] = k->rumble * amount * amount;
    /* chance per slot; even the first step has a tick now and then */
    s[DUST] = k->dust * amount * (0.15f + 0.85f * amount) / (float)SLOT_HZ;
    s[DUST_LEVEL] = k->dust_level * (amount > 0.0f ? 0.2f + 0.8f * amount : 0.0f);
    s[POPS] = k->pops * amount * amount / (float)SLOT_HZ;
    s[POP_LEVEL] = k->pop_level * (0.2f + 0.8f * amount);
    s[GAIN] = 1.0f + (k->gain - 1.0f) * amount;
}

static void on_rest(void *fx)
{
    sc_vinyl *v = fx;
    memset(v->low, 0, sizeof v->low);
    memset(v->high, 0, sizeof v->high);
}

static void on_loop(void *fx, int32_t loop)
{
    sc_vinyl *v = fx;
    int32_t least = 1;
    v->turns = sc__turns(1.0f / TURN_S, loop, v->rate, 1);
    for (int k = 0; k < SC_VINYL_RUMBLES; ++k) {
        v->rumbles[k] = sc__turns(k_rumble_hz[k], loop, v->rate, least);
        least = v->rumbles[k] + 1;
    }
}

static float rumble_at(const sc_vinyl *v, int32_t pos, int32_t loop)
{
    float y = 0.0f;
    for (int k = 0; k < SC_VINYL_RUMBLES; ++k)
        y += sc__cos_turn(sc__turn_at(pos, v->rumbles[k], loop));
    return y * (1.0f / SC_VINYL_RUMBLES);
}

static void on_cell(void *fx, const sc_medium *m, uint32_t seed, bool fresh)
{
    sc_vinyl *v = fx;
    const int32_t end = m->pos + m->len < m->loop ? m->pos + m->len : 0;
    (void)fresh; /* nothing here has to catch up */
    v->rumble = rumble_at(v, m->pos, m->loop);
    v->rumble_to = rumble_at(v, end, m->loop);
    v->angle = sc__rise_turn(sc__turn_at(m->pos, v->turns, m->loop));
    v->seed = seed;
    const uint64_t h = sc_mix64(((uint64_t)seed << 32 | 0xD157u) ^
                                (uint64_t)(m->pos / SC_MEDIUM_CELL) * 0x9E3779B97F4A7C15ULL);
    v->dust_at[0] = (int32_t)(h & (SC_NOISE_LEN - 1u));
    v->dust_at[1] = (int32_t)(h >> 32 & (SC_NOISE_LEN - 1u));
}

static void on_cut(void *fx, float x)
{
    (void)fx;
    (void)x;
}

static bool at_home(const void *fx)
{
    (void)fx;
    return true;
}

/* ---- Sound --------------------------------------------------------------------------------------- */

static float part(uint64_t h, int shift) /* ten bits of it, 0..1 */
{
    return (float)(h >> shift & 1023u) / 1024.0f;
}

/* Adds the ticks of the slots that n frames from `pos` on touch. */
static void crackle(const sc_vinyl *v, const float *s, int32_t pos, int32_t loop, float *mid, float *side,
                    int32_t n)
{
    for (int32_t j = pos / v->slot; j * v->slot < pos + n; ++j) {
        const int32_t start = j * v->slot;
        if (start + v->slot > loop)
            break; /* no room for a whole one at the end of the loop */
        const uint64_t h = sc_mix64(sc_mix64((uint64_t)v->seed << 32 | 0xC7ACu) ^ (uint64_t)j);
        /* one side of the record is dirtier than the other */
        const float dirtier = 1.0f + 0.5f * sc__cos_turn(sc__turn_at(start, v->turns, loop));
        const float chance = (float)(h >> 40) / 16777216.0f / dirtier;
        int kind;
        float loud;
        const float u = part(h, 0);
        if (chance < s[POPS]) {
            kind = 1;
            loud = s[POP_LEVEL] * (0.35f + 0.65f * u * u);
        } else if (chance < s[POPS] + s[DUST]) {
            kind = 0;
            loud = s[DUST_LEVEL] * (0.12f + 0.88f * u * u * u);
        } else {
            continue;
        }
        if (h >> 39 & 1u)
            loud = -loud;
        const int32_t at = start + (int32_t)(part(h, 10) * 0.5f * (float)v->slot);
        const int32_t end = at + v->shape_len[kind];
        const float *x = v->shape + (kind ? v->shape_len[0] : 0);
        const float place = loud * (part(h, 20) - 0.5f); /* at most halfway to one side */
        for (int32_t p = at > pos ? at : pos; p < end && p < pos + n; ++p) {
            mid[p - pos] += loud * x[p - at];
            side[p - pos] += place * x[p - at];
        }
    }
}

static void on_run(void *fx, const sc_medium *m, const float s[SC_MEDIUM_SET], int32_t at,
                   const sc_medium_job *job, float *const lane[SC_MEDIUM_LANES], int32_t n)
{
    sc_vinyl *v = fx;
    const float over = 1.0f / (float)m->len, dull = v->angle;
    const float fall = (m->noise_to - m->noise) * over;
    const float c1 = s[LP1] + (s[DULL1] - s[LP1]) * dull, c2 = s[LP2] + (s[DULL2] - s[LP2]) * dull;
    const float c3 = s[LP3] + (s[DULL3] - s[LP3]) * dull, gain = s[GAIN];
    float dirt[2][SC_MEDIUM_CELL];
    const bool noisy = m->noise > 0.0f;
    if (noisy) {
        const float surface = s[SURFACE] * (1.0f - 0.5f * dull), rumble = s[RUMBLE];
        const float r0 = v->rumble, r1 = (v->rumble_to - r0) * over;
        const uint32_t p0 = (uint32_t)(v->dust_at[0] + at), p1 = (uint32_t)(v->dust_at[1] + at);
        for (int32_t i = 0; i < n; ++i) {
            dirt[0][i] = surface * v->noise[(p0 + (uint32_t)i) & (SC_NOISE_LEN - 1u)] +
                         rumble * (r0 + r1 * (float)(at + i));
            dirt[1][i] = 0.7f * surface * v->noise[(p1 + (uint32_t)i) & (SC_NOISE_LEN - 1u)];
        }
        crackle(v, s, m->pos + at, m->loop, dirt[0], dirt[1], n);
        for (int32_t i = 0; fall != 0.0f && i < n; ++i) { /* frame by frame: n is the block's business */
            const float level = m->noise + fall * (float)(at + i);
            dirt[0][i] *= level;
            dirt[1][i] *= level;
        }
    }
    for (int l = 0; l < SC_MEDIUM_LANES; ++l) {
        float *x = lane[l];
        if (!x) {
            v->low[l] = v->high[l].s1 = v->high[l].s2 = 0.0f;
            continue;
        }
        const int side = l & 1;
        const float cut = side ? s[NARROW] : s[THIN];
        const bool dirty = noisy && (l < SC_LANE_STEM || job->stem_noise);
        float low = v->low[l], unused;
        sc_pole2 z = v->high[l];
        for (int32_t i = 0; i < n; ++i) {
            low += cut * (x[i] - low);
            x[i] -= low;
        }
        for (int32_t i = 0; dirty && i < n; ++i)
            x[i] += dirt[side][i];
        for (int32_t i = 0; i < n; ++i)
            x[i] = sc__pole2(&z, c1, c2, c3, x[i], &unused) * gain;
        v->low[l] = low;
        v->high[l] = z;
    }
}

/* ---- The effect ------------------------------------------------------------------------------------ */

static const sc_medium_ops k_ops = { make, on_rest, on_loop, on_cell, on_cut, at_home, on_run };

void sc__vinyl_clear(sc_vinyl *v)
{
    sc__medium_clear(&v->m, &k_ops, v);
}

void sc__vinyl_process(sc_vinyl *v, const sc_medium_job *job)
{
    sc__medium_process(&v->m, &k_ops, v, job);
}

bool sc__vinyl_ringing(const sc_vinyl *v)
{
    return v->m.on && v->m.noise_to > 0.0f;
}
