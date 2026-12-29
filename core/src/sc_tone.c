/* TONE: one amount per seat that makes it darker and dirtier, in the manner of its chip. A
 * resonant low-pass closes, and the chip's own fault comes up with it:
 *
 *   8-bit      filter -> coarse steps -> a little smoothing     the staircase of a few-bit converter
 *   16-bit FM  overdrive and a gap around zero -> filter        a ladder converter driven hard
 *   wavetable  soft saturation -> filter                        into an analog-style filter
 *
 * The steps come after the filter: a pulse is two levels and would pass through steps
 * unchanged, but once filtered it is a slope, and that comes out as a staircase. The wavetable
 * voices have a filter each already. This one is stacked on them, with less resonance than
 * elsewhere: theirs shape the note, this one is the desk the whole seat runs through, and only
 * it can close a chord as one.
 *
 * Place. After the seat's character, so the filter also rounds off what the converter does, and
 * before the ensemble and the level: the chorus then spreads a dirty sound instead of the dirt
 * mashing a chorus, the echo and the room repeat what is heard, a stem has it, and moving a
 * fader does not change how dirty a seat is.
 *
 * The shaper only knows the size of the middle, and gives the side the gain it gives the middle:
 * the seat keeps its width while it is driven, and the middle is what it would be in mono
 * (sc_stereo.h). It is x (1 + g r) / (1 + g |x|): quieter above the level r, louder below, so more
 * drive is not more level.
 *
 * Bass keeps its root. A low-pass passes what is under it, so its floor is above every root a
 * bass plays (sc__tone_floor), and it has no resonance, which would pull the ear off the root.
 *
 * Motion. With a sweep the filter opens slowly and closes quickly, a whole number of times per
 * loop, read off the position in the loop. Only the cutoff moves. The settings are worked out
 * every SC_TONE_CELL frames of the loop, and at its end, and run in straight lines between:
 * a pure function of the position, so no pass and no block size differs from another.
 *
 * Forgetting. The filter is recursive. What it still knows of the pass before fades by at least
 * 60 dB in 10 ms at the lowest cutoff, far below the last bit of a float long before a pass or a
 * print's pre-roll is over, and after `hold` frames of silence it is set to true zero. */
#include "sc_tone.h"
#include "sc_internal.h"

#include <math.h>
#include <string.h>

#define GLIDE_MS   20
#define HOLD_MS    250
#define LEVEL_REF  0.3f    /* r above: a seat's usual loudness before its fader */
#define GAP_AT     0.01f   /* the gap around zero is about this wide */
#define SMOOTH_HZ  7000.0f
#define LIFT       0.85f   /* how far a sweep opens what the amount closes */
#define RISE       0.75f   /* part of a sweep that opens */

typedef struct voicing {
    float open_hz;         /* cutoff at the first touch */
    float close_oct;       /* octaves lower at the end */
    float damp, damp_end;  /* 1.41 = no resonance */
    float drive, gap;      /* at the end */
    float steps, steps_end; /* levels per unit, 0 = no steps */
    float gain_end;        /* makes up for what the filter takes */
} voicing;

/* An engine without a line here gets the 8-bit one. */
static const voicing k_voicing[SC_ENGINE_COUNT] = {
    [SC_ENGINE_CHIP] = { 11000.0f, 3.3f, 1.41f, 0.75f, 0.0f, 0.0f, 256.0f, 9.0f, 1.08f },
    [SC_ENGINE_FM]   = { 11000.0f, 3.9f, 1.41f, 0.95f, 3.2f, 0.018f, 0.0f, 0.0f, 1.05f },
    [SC_ENGINE_WAVE] = { 13000.0f, 3.9f, 1.41f, 1.10f, 3.8f, 0.0f, 0.0f, 0.0f, 1.12f },
    /* its own kind of filter again: it closes further, sings more and clips softly */
    [SC_ENGINE_SID]  = { 9000.0f, 4.2f, 1.41f, 0.60f, 2.4f, 0.0f, 0.0f, 0.0f, 0.90f },
    /* sixteen levels already: fewer steps to lose, and they are lost sooner */
    [SC_ENGINE_QUAD] = { 10000.0f, 3.3f, 1.41f, 0.75f, 0.0f, 0.0f, 128.0f, 7.0f, 1.08f },
    /* recordings have a top of their own to lose: plain and warm, with a little drive */
    [SC_ENGINE_SAMPLER] = { 11000.0f, 3.6f, 1.41f, 1.10f, 2.3f, 0.0f, 0.0f, 0.0f, 1.12f },
    [SC_ENGINE_DISC] = { 14000.0f, 3.6f, 1.41f, 1.10f, 1.0f, 0.0f, 0.0f, 0.0f, 1.16f },
    /* coarse already: a small amplifier turned up, with a few steps of its converter left */
    [SC_ENGINE_OPL]  = { 11000.0f, 3.7f, 1.41f, 0.95f, 2.6f, 0.012f, 0.0f, 0.0f, 1.06f },
    /* dull to begin with, so it starts lower and goes less far; soft all the way */
    [SC_ENGINE_CART] = { 9000.0f, 3.0f, 1.41f, 1.10f, 1.3f, 0.0f, 0.0f, 0.0f, 1.14f }
};

static const voicing *voicing_of(uint8_t engine)
{
    return &k_voicing[k_voicing[engine].open_hz > 0.0f ? engine : SC_ENGINE_CHIP];
}

/* A bass goes up to about 200 Hz; a kit without its snap is no kit. */
static const float k_floor[SC_SEAT_ROLE_COUNT] = {
    [SC_SEAT_CHORDS] = 700.0f, [SC_SEAT_BASS] = 500.0f,    [SC_SEAT_ARP] = 800.0f,
    [SC_SEAT_LEAD] = 900.0f,   [SC_SEAT_SECTION] = 600.0f, [SC_SEAT_DRUMS] = 2500.0f
};

float sc__tone_floor(uint8_t role)
{
    return k_floor[role < SC_SEAT_ROLE_COUNT ? role : SC_SEAT_CHORDS];
}

void sc__tone_init(sc_tone_rack *r, uint32_t rate)
{
    memset(r, 0, sizeof *r);
    r->hold = (int32_t)(rate * HOLD_MS / 1000u);
    r->step = 1000.0f / (GLIDE_MS * (float)rate);
    r->pi_over_rate = 3.14159265f / (float)rate;
    r->top_hz = 0.42f * (float)rate;
    const float w = 6.2831853f * SMOOTH_HZ / (float)rate;
    r->smooth = w / (w + 1.0f);
    sc__tone_clear(r);
}

void sc__tone_clear(sc_tone_rack *r)
{
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        r->seat[i].on = 0;
        r->seat[i].fresh = 1;
    }
}

void sc__tone_idle(sc_tone_rack *r, int seat)
{
    sc_tone *t = &r->seat[seat];
    if (!t->on || t->quiet >= r->hold)
        t->fresh = 1;
}

void sc__tone_want(const sc_song *song, int seat, int64_t loop, int64_t origin, sc_tone_want *out)
{
    const sc_seat *st = &song->seats[seat];
    memset(out, 0, sizeof *out);
    out->amount = sc__seat_tone(song, seat);
    out->engine = st->patch.engine < SC_ENGINE_COUNT ? st->patch.engine : (uint8_t)SC_ENGINE_CHIP;
    out->role = st->role < SC_SEAT_ROLE_COUNT ? st->role : (uint8_t)SC_SEAT_CHORDS;
    if (out->amount <= 0.0f)
        return;
    out->loop = (int32_t)loop;
    out->anchor = (int32_t)(((origin % loop) + loop) % loop);
    if (st->sweep) {
        const int64_t each = (int64_t)st->sweep * SC_TICKS_PER_BAR;
        const int64_t n = (sc__song_total_ticks(song) + each / 2) / each;
        out->cycles = n > 0 ? (int32_t)n : 1;
    }
}

/* ---- Settings -------------------------------------------------------------------------- */

/* 0 closed .. 1 open, over one cycle. */
static float opening(float x)
{
    const float u = x < RISE ? x * (1.0f / RISE) : (1.0f - x) * (1.0f / (1.0f - RISE));
    return u * u * (3.0f - 2.0f * u);
}

static float cutoff(const sc_tone_rack *r, const sc_tone_want *w, float amount, int32_t pos)
{
    const voicing *v = voicing_of(w->engine);
    if (w->cycles) {
        const int32_t in = (int32_t)((int64_t)pos * w->cycles % w->loop);
        amount *= 1.0f - LIFT * opening((float)in / (float)w->loop);
    }
    float hz = v->open_hz * sc__exp2(-v->close_oct * amount);
    if (hz < k_floor[w->role]) hz = k_floor[w->role];
    return hz > r->top_hz ? r->top_hz : hz;
}

float sc__tone_cutoff(const sc_tone_rack *r, const sc_tone_want *w, int32_t pos)
{
    return cutoff(r, w, w->amount, pos);
}

static void set_make(const sc_tone_rack *r, const sc_tone_want *w, float amount, int32_t pos,
                     sc_tone_set *s)
{
    const voicing *v = voicing_of(w->engine);
    const float g = sc__tan(cutoff(r, w, amount, pos) * r->pi_over_rate);
    const float damp = w->role == SC_SEAT_BASS ? v->damp : v->damp + (v->damp_end - v->damp) * amount;
    s->c1 = 1.0f / (1.0f + g * (g + damp));
    s->c2 = g * s->c1;
    s->c3 = g * s->c2;
    s->drive = v->drive * amount * amount; /* the filter leads, the dirt comes in behind it */
    s->even = 1.0f + s->drive * LEVEL_REF;
    s->gap = v->gap * amount * amount;
    s->gain = 1.0f + (v->gain_end - 1.0f) * amount;
    s->steps = v->steps > 0.0f ? v->steps * sc__exp2(-5.0f * amount) : 0.0f;
    if (s->steps > 0.0f && s->steps < v->steps_end)
        s->steps = v->steps_end;
    s->soft = 1.0f - (1.0f - r->smooth) * (amount < 0.5f ? 2.0f * amount : 1.0f);
}

static float between(float a, float b, float x) { return a + (b - a) * x; }

static void set_between(const sc_tone_set *a, const sc_tone_set *b, float x, sc_tone_set *s)
{
    s->c1 = between(a->c1, b->c1, x);
    s->c2 = between(a->c2, b->c2, x);
    s->c3 = between(a->c3, b->c3, x);
    s->drive = between(a->drive, b->drive, x);
    s->even = between(a->even, b->even, x);
    s->gap = between(a->gap, b->gap, x);
    s->gain = between(a->gain, b->gain, x);
    s->steps = between(a->steps, b->steps, x);
    s->soft = between(a->soft, b->soft, x);
}

static float glide(float v, float target, float step)
{
    if (v < target) { v += step; return v > target ? target : v; }
    v -= step;
    return v < target ? target : v;
}

/* Starts the cell at `pos` frames into the loop. It ends on the grid, or with the loop. */
static void cell_begin(const sc_tone_rack *r, sc_tone *t, const sc_tone_want *w, bool wanted, int32_t pos)
{
    int32_t n = SC_TONE_CELL - pos % SC_TONE_CELL;
    if (n > t->loop - pos)
        n = t->loop - pos;
    const float step = r->step * (float)n;
    t->from = t->to;
    t->amount = t->amount_to;
    t->wet = t->wet_to;
    if (wanted)
        t->amount_to = glide(t->amount, w->amount, step);
    t->wet_to = glide(t->wet, wanted ? 1.0f : 0.0f, step);
    t->at = 0;
    t->len = n;
    if (wanted && (t->amount_to != t->amount || w->cycles || w->cycles != t->cycles))
        set_make(r, w, t->amount_to, pos + n < t->loop ? pos + n : 0, &t->to);
    if (wanted)
        t->cycles = w->cycles;
}

/* ---- Sound --------------------------------------------------------------------------------- */

/* The gain of the shaper for each frame, from the middle. */
static void shape(const sc_tone_set *a, const sc_tone_set *d, int32_t at, const float *x, float *h,
                  int32_t n)
{
    if (a->gap == 0.0f && d->gap == 0.0f) {
        for (int32_t i = 0; i < n; ++i) {
            const float k = (float)(at + i), size = fabsf(x[i]);
            h[i] = (a->even + d->even * k) / (1.0f + (a->drive + d->drive * k) * size);
        }
        return;
    }
    for (int32_t i = 0; i < n; ++i) {
        const float k = (float)(at + i), size = fabsf(x[i]);
        h[i] = (a->even + d->even * k) / (1.0f + (a->drive + d->drive * k) * size) +
               (a->gap + d->gap * k) / (size + GAP_AT);
    }
}

/* One frame of the filter. */
static inline float filter(sc_tone_lane *z, float c1, float c2, float c3, float x)
{
    const float v3 = x - z->s2;
    const float v1 = c1 * z->s1 + c2 * v3;
    const float v2 = z->s2 + c2 * z->s1 + c3 * v3;
    z->s1 = 2.0f * v1 - z->s1;
    z->s2 = 2.0f * v2 - z->s2;
    return v2;
}

/* Filters a lane into y0, and another one into y1 unless it is NULL: both in one loop, since
 * each has to wait for its own last frame and can use the time. `h` is the shaper's gain. */
static void low_pass(const sc_tone_set *a, const sc_tone_set *d, int32_t at, const float *h,
                     sc_tone_lane *z0, const float *x0, float *y0, sc_tone_lane *z1, const float *x1,
                     float *y1, int32_t n)
{
    sc_tone_lane p = *z0;
    if (!x1) {
        for (int32_t i = 0; i < n; ++i) {
            const float k = (float)(at + i);
            y0[i] = filter(&p, a->c1 + d->c1 * k, a->c2 + d->c2 * k, a->c3 + d->c3 * k, x0[i] * h[i]) *
                    (a->gain + d->gain * k);
        }
        *z0 = p;
        return;
    }
    sc_tone_lane q = *z1;
    for (int32_t i = 0; i < n; ++i) {
        const float k = (float)(at + i);
        const float c1 = a->c1 + d->c1 * k, c2 = a->c2 + d->c2 * k, c3 = a->c3 + d->c3 * k;
        const float gain = a->gain + d->gain * k;
        y0[i] = filter(&p, c1, c2, c3, x0[i] * h[i]) * gain;
        y1[i] = filter(&q, c1, c2, c3, x1[i] * h[i]) * gain;
    }
    *z0 = p;
    *z1 = q;
}

/* Rounds to coarse steps, then takes the edge off them. */
static void staircase(sc_tone_lane *z, float up, float soft, float *y, int32_t n)
{
    const float down = 1.0f / up;
    float last = z->z;
    for (int32_t i = 0; i < n; ++i) {
        const float q = y[i] * up;
        const float s = (float)(int32_t)(q >= 0.0f ? q + 0.5f : q - 0.5f) * down;
        last += soft * (s - last);
        y[i] = last;
    }
    z->z = last;
}

/* The side takes the steps of the middle: what a step did to the middle, sample by sample, is
 * done to the side, so the two keep their proportion and the seat its place. Where the middle
 * falls to nothing the side does too. `mid` is the middle before its steps. */
static void staircase_after(sc_tone_lane *z, float up, float soft, const float *mid, float *y, int32_t n)
{
    const float down = 1.0f / up;
    float last = z->z;
    for (int32_t i = 0; i < n; ++i) {
        const float q = mid[i] * up;
        const float s = (float)(int32_t)(q >= 0.0f ? q + 0.5f : q - 0.5f) * down;
        const float g = s != 0.0f ? s / mid[i] : 0.0f; /* never above 2: a step is taken from half of it on */
        last += soft * (y[i] * g - last);
        y[i] = last;
    }
    z->z = last;
}

/* `n` frames of the cell from `at` on. */
static void run(sc_tone *t, float *const lane[SC_TONE_LANES], int32_t n)
{
    const sc_tone_set a = t->from;
    const float over = 1.0f / (float)t->len;
    const sc_tone_set d = {
        (t->to.c1 - a.c1) * over, (t->to.c2 - a.c2) * over, (t->to.c3 - a.c3) * over,
        (t->to.drive - a.drive) * over, (t->to.even - a.even) * over, (t->to.gap - a.gap) * over,
        (t->to.gain - a.gain) * over, 0.0f, 0.0f
    };
    const float wet_step = (t->wet_to - t->wet) * over;
    const int32_t at = t->at;
    float h[SC_TONE_CELL], y[SC_TONE_LANES][SC_TONE_CELL];
    if (a.drive != 0.0f || t->to.drive != 0.0f)
        shape(&a, &d, at, lane[0], h, n);
    else
        for (int32_t i = 0; i < n; ++i)
            h[i] = 1.0f;

    low_pass(&a, &d, at, h, &t->lane[0], lane[0], y[0], &t->lane[1], lane[1], y[1], n);
    if (lane[2])
        low_pass(&a, &d, at, h, &t->lane[2], lane[2], y[2], NULL, NULL, NULL, n);
    if (a.steps > 0.0f && lane[1])
        memcpy(h, y[0], (size_t)n * sizeof(float)); /* the drive is done with h; the side needs the middle */
    for (int l = 0; l < SC_TONE_LANES; ++l) {
        if (!lane[l]) {
            memset(&t->lane[l], 0, sizeof t->lane[l]);
            continue;
        }
        if (a.steps > 0.0f && l == 1) /* y[0] already has its steps: the copy above is from before */
            staircase_after(&t->lane[l], a.steps, a.soft, h, y[l], n);
        else if (a.steps > 0.0f)
            staircase(&t->lane[l], a.steps, a.soft, y[l], n);
        if (t->wet == 1.0f && t->wet_to == 1.0f)
            memcpy(lane[l], y[l], (size_t)n * sizeof(float));
        else
            for (int32_t i = 0; i < n; ++i)
                lane[l][i] += (y[l][i] - lane[l][i]) * (t->wet + wet_step * (float)(at + i));
    }
}

static int32_t place_in(const sc_tone *t, int64_t at)
{
    const int64_t p = (at - t->anchor) % t->loop;
    return (int32_t)(p < 0 ? p + t->loop : p);
}

static bool silent(float *const lane[SC_TONE_LANES], int32_t n, int32_t *last)
{
    *last = -1;
    for (int l = 0; l < SC_TONE_LANES; ++l)
        for (int32_t i = n; lane[l] && i > *last + 1; --i)
            if (lane[l][i - 1] != 0.0f)
                *last = i - 1;
    return *last < 0;
}

void sc__tone_process(sc_tone_rack *r, int seat, const sc_tone_want *w, int64_t at,
                      float *const in[SC_TONE_LANES], uint32_t len)
{
    sc_tone *t = &r->seat[seat];
    const bool fresh = t->fresh != 0;
    float *lane[SC_TONE_LANES] = { in[0], in[1], in[2] };
    int32_t left = (int32_t)len;
    t->fresh = 0;
    while (left > 0) {
        if (t->on && t->wet == 0.0f && t->wet_to == 0.0f && t->at == 0)
            t->on = 0;
        if (!t->on || (fresh && left == (int32_t)len)) {
            if (w->amount <= 0.0f && (!t->on || fresh)) {
                t->on = 0;
                return;
            }
            memset(t, 0, sizeof *t);
            t->on = 1;
            t->engine = w->engine;
            t->role = w->role;
            t->loop = w->loop;
            t->anchor = w->anchor;
            t->cycles = w->cycles;
            t->amount_to = w->amount;
            if (fresh && left == (int32_t)len) {
                t->wet_to = 1.0f;
                t->quiet = r->hold;
            }
            set_make(r, w, w->amount, place_in(t, at), &t->to);
        }
        /* Another chip or role takes over once this one is faded out. */
        const bool wanted = w->amount > 0.0f && w->engine == t->engine && w->role == t->role;
        if (wanted && (w->loop != t->loop || w->anchor != t->anchor)) {
            if (t->len) { /* go on from where the settings are */
                const float x = (float)t->at / (float)t->len;
                sc_tone_set now;
                set_between(&t->from, &t->to, x, &now);
                t->to = now;
                t->amount_to = between(t->amount, t->amount_to, x);
                t->wet_to = between(t->wet, t->wet_to, x);
            }
            t->loop = w->loop;
            t->anchor = w->anchor;
            t->len = 0;
            if (t->quiet >= r->hold) /* nobody hears it move */
                set_make(r, w, t->amount_to, place_in(t, at), &t->to);
        }
        if (t->len == 0)
            cell_begin(r, t, w, wanted, place_in(t, at));

        int32_t n = t->len - t->at, last;
        if (n > left)
            n = left;
        if (silent(lane, n, &last)) {
            if (t->quiet < r->hold) {
                run(t, lane, n);
                t->quiet += n;
                if (t->quiet >= r->hold)
                    memset(t->lane, 0, sizeof t->lane);
            }
        } else {
            run(t, lane, n);
            t->quiet = n - 1 - last;
        }
        t->at += n;
        if (t->at == t->len)
            t->at = t->len = 0;
        at += n;
        left -= n;
        for (int l = 0; l < SC_TONE_LANES; ++l)
            if (lane[l])
                lane[l] += n;
    }
}
