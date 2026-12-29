/* The ensemble: one seat made to sound like several, each a little late and a little off pitch.
 *
 * Three taps into a few milliseconds of what the seat has just played, their delays swaying a
 * third of a cycle apart, are added to the seat itself. The seat stays the loudest part and is
 * not delayed, so a downbeat stays on its frame. One slow sway makes it wide; the section
 * voicing has a second, fast and shallow one, which gives strings their shimmer. The gains keep
 * the power: dry^2 + 3 wet^2 = 1.
 *
 * Place. After the seat's character and before its level: it is part of the sound, so what the
 * seat sends to the echo already has it, and a stem is the seat's share of the mix as before.
 * It is not a character, since it needs more memory than one may have, the position in the
 * loop, and to work behind any of them.
 *
 * Width. In a wide mix the first tap comes from the left, the last from the right and the middle
 * one from between them: that is the side's business alone, so in mono they add up as they
 * always did (sc_stereo.h).
 *
 * Time. The sway is read off the position in the loop, never counted on its own: both sways
 * make a whole number of cycles per loop, the number nearest to the rate they should have. So
 * the same place in the loop always has the same delay, down to the last bit, and there is no
 * seam at the loop point. A loop too short for that rate sways faster, and less deep by as much,
 * so the pitch never bends further than intended.
 *
 * Memory. Taps only look back SC_ENS_REACH_US and nothing is fed back, so a pass depends on the
 * loop and on those last milliseconds alone.
 *
 * Changes. Gains glide. When the loop itself changes (tempo, length, a new start) the taps go
 * over from the old sway to the new one, both reading the same line. A seat that switches it on
 * while sounding first fills the line. Everything is worked out per frame, so nothing depends
 * on how the output is cut into blocks.
 */
#include "sc_ensemble.h"
#include "sc_internal.h"

#include <math.h>
#include <string.h>

#define FADE_MS 20

_Static_assert(SC_ENS_BLOCK == SC_CHUNK, "one span of the engine per call");

enum { V_NONE = 0, V_THIN, V_ENSEMBLE, V_CHORUS, V_COUNT };

typedef struct voicing {
    float delay_ms[SC_ENS_TAPS];
    float slow_hz, deep_ms;   /* sway to each side */
    float fast_hz, shake_ms;
    float wet;                /* gain of each tap at 100 % */
} voicing;

static const voicing k_voicing[V_COUNT] = {
    [V_THIN]     = { { 5.3f, 8.1f, 11.7f }, 0.50f, 0.9f, 5.0f, 0.00f, 0.32f }, /* two pulses beating */
    [V_ENSEMBLE] = { { 5.3f, 8.1f, 11.9f }, 0.58f, 1.3f, 5.4f, 0.07f, 0.42f }, /* pads, strings */
    [V_CHORUS]   = { { 4.3f, 7.4f, 10.3f }, 0.80f, 0.9f, 5.0f, 0.00f, 0.36f }  /* keys */
};

static const uint8_t k_section[SC_ENGINE_COUNT] = {
    [SC_ENGINE_CHIP] = V_THIN, [SC_ENGINE_FM] = V_ENSEMBLE, [SC_ENGINE_WAVE] = V_ENSEMBLE,
    [SC_ENGINE_SID] = V_ENSEMBLE, [SC_ENGINE_QUAD] = V_ENSEMBLE,
    [SC_ENGINE_SAMPLER] = V_ENSEMBLE,
    [SC_ENGINE_DISC] = V_ENSEMBLE,
    [SC_ENGINE_OPL] = V_ENSEMBLE,
    [SC_ENGINE_CART] = V_ENSEMBLE
};

uint8_t sc__ens_voicing(const sc_seat *st)
{
    const uint8_t engine = st->patch.engine;
    if (st->patch.ensemble == 0 || engine >= SC_ENGINE_COUNT)
        return V_NONE;
    switch (st->role) {
    case SC_SEAT_SECTION: return k_section[engine];
    case SC_SEAT_CHORDS:
    case SC_SEAT_ARP:
    case SC_SEAT_LEAD:    return engine == SC_ENGINE_FM ? V_CHORUS : V_NONE;
    default:              return V_NONE;
    }
}

void sc__ens_none(sc_ens_want *out)
{
    memset(out, 0, sizeof *out);
    out->dry = 1.0f;
}

void sc__ens_want(const sc_seat *st, int64_t loop, int64_t origin, sc_ens_want *out)
{
    sc__ens_none(out);
    out->voicing = sc__ens_voicing(st);
    if (out->voicing == V_NONE)
        return;
    const uint8_t amount = st->patch.ensemble < 100u ? st->patch.ensemble : 100u;
    out->wet = k_voicing[out->voicing].wet * (float)amount / 100.0f;
    out->dry = sqrtf(1.0f - (float)SC_ENS_TAPS * out->wet * out->wet);
    out->loop = (int32_t)loop;
    out->anchor = (int32_t)(((origin % loop) + loop) % loop);
}

/* ---- Lines ------------------------------------------------------------------------- */

static int32_t reach_frames(uint32_t rate)
{
    return (int32_t)((uint64_t)rate * SC_ENS_REACH_US / 1000000u) + 3; /* and the interpolation */
}

static int32_t line_size(uint32_t rate)
{
    int32_t n = 256;
    while (n < reach_frames(rate) + SC_ENS_BLOCK)
        n *= 2;
    return n;
}

size_t sc__ens_floats(uint32_t rate)
{
    return (size_t)SC_MAX_SEATS * (size_t)line_size(rate);
}

void sc__ens_init(sc_ens_rack *r, float *mem, uint32_t rate)
{
    memset(r, 0, sizeof *r);
    r->size = line_size(rate);
    r->reach = reach_frames(rate);
    r->fade = (int32_t)(rate * FADE_MS / 1000u);
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        r->seat[i].line = mem + (size_t)i * (size_t)r->size;
        r->seat[i].carry = r->size; /* whatever was in the caller's memory */
        r->seat[i].fresh = 1;
    }
}

void sc__ens_clear(sc_ens_rack *r)
{
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        r->seat[i].on = 0; /* the line is emptied when it is needed again */
        r->seat[i].fresh = 1;
    }
}

void sc__ens_idle(sc_ens_rack *r, int seat)
{
    sc_ens *en = &r->seat[seat];
    if (!en->on || en->carry == 0)
        en->fresh = 1;
}

bool sc__ens_ringing(const sc_ens_rack *r)
{
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (r->seat[i].on && r->seat[i].carry > r->size - r->reach)
            return true;
    return false;
}

/* ---- Sway ---------------------------------------------------------------------------- */

/* Cycles per loop for a rate of about `hz`, and by how much that is too fast. */
static int32_t cycles(float hz, int32_t loop, uint32_t rate, float *deep)
{
    const double ideal = (double)hz * (double)loop / (double)rate;
    const int32_t n = ideal > 1.0 ? (int32_t)(ideal + 0.5) : 1;
    if ((double)n > ideal)
        *deep *= (float)(ideal / (double)n);
    return n;
}

static void head_make(sc_ens_head *h, const sc_ens_want *w, uint32_t rate)
{
    const voicing *v = &k_voicing[w->voicing];
    const float ms = (float)rate / 1000.0f;
    h->voicing = w->voicing;
    h->loop = w->loop;
    h->anchor = w->anchor;
    h->per_loop = 1.0f / (float)w->loop;
    h->deep = v->deep_ms * ms;
    h->shake = v->shake_ms * ms;
    h->slow = cycles(v->slow_hz, w->loop, rate, &h->deep);
    h->fast = cycles(v->fast_hz, w->loop, rate, &h->shake);
    for (int k = 0; k < SC_ENS_TAPS; ++k)
        h->delay[k] = v->delay_ms[k] * ms;
}

/* Close to a sine, period 1, x in 0..1 (a little over is fine for the quarter). Plain
 * arithmetic, so that every platform gets the same samples. */
static inline float wave(float x)
{
    const float u = 2.0f * (x >= 1.0f ? x - 1.0f : x) - 1.0f;
    const float y = 4.0f * u * (1.0f - fabsf(u));
    return y + 0.225f * (y * fabsf(y) - y);
}

/* Between the samples: four points, third order. */
static inline float tap(const float *line, uint32_t mask, uint32_t now, float delay)
{
    const int32_t whole = (int32_t)delay;
    const float f = delay - (float)whole;
    const uint32_t at = now - (uint32_t)whole;
    const float a = line[(at + 1u) & mask], b = line[at & mask];
    const float c = line[(at - 1u) & mask], d = line[(at - 2u) & mask];
    const float c1 = 0.5f * (c - a);
    const float c2 = a - 2.5f * b + 2.0f * c - 0.5f * d;
    const float c3 = 0.5f * (d - a) + 1.5f * (b - c);
    return ((c3 * f + c2) * f + c1) * f + b;
}

/* The sum of the taps for n frames that are already in the line, from `pos` on; `apart` (or
 * NULL) gets the first less the last. */
static void taps(const sc_ens_head *h, const float *line, uint32_t mask, uint32_t pos, int64_t at,
                 float *out, float *apart, int32_t n)
{
    const int32_t loop = h->loop;
    int64_t in_loop = (at - h->anchor) % loop;
    if (in_loop < 0)
        in_loop += loop;
    int32_t a = (int32_t)(in_loop * h->slow % loop), b = (int32_t)(in_loop * h->fast % loop);
    const float deep = h->deep, shake = h->shake;
    for (int32_t i = 0; i < n; ++i) {
        const float x = (float)a * h->per_loop;
        const float s = deep * wave(x), c = (deep * 0.8660254f) * wave(x + 0.25f);
        float d0 = h->delay[0] + s;
        float d1 = h->delay[1] - 0.5f * s + c;
        float d2 = h->delay[2] - 0.5f * s - c;
        if (shake > 0.0f) {
            const float y = (float)b * h->per_loop;
            const float fs = shake * wave(y), fc = (shake * 0.8660254f) * wave(y + 0.25f);
            d0 += fs;
            d1 += -0.5f * fs + fc;
            d2 += -0.5f * fs - fc;
            b += h->fast;
            if (b >= loop) b -= loop;
        }
        const uint32_t now = pos + (uint32_t)i;
        const float t0 = tap(line, mask, now, d0), t1 = tap(line, mask, now, d1);
        const float t2 = tap(line, mask, now, d2);
        out[i] = t0 + t1 + t2;
        if (apart)
            apart[i] = t0 - t2;
        a += h->slow;
        if (a >= loop) a -= loop;
    }
}

/* ---- One seat -------------------------------------------------------------------------- */

static float glide(float v, float target, float step)
{
    if (v < target) { v += step; return v > target ? target : v; }
    v -= step;
    return v < target ? target : v;
}

/* n frames during which no crossfade begins or ends. */
static void run(sc_ens_rack *r, sc_ens *en, const sc_ens_want *w, int64_t at, float *buf,
                float *side, int32_t n)
{
    int32_t last = -1; /* the last frame that is not zero */
    for (int32_t i = 0; i < n; ++i)
        if (buf[i] != 0.0f)
            last = i;
    const bool steady = en->dry == w->dry && en->wet == w->wet && !en->warm && !en->fade_left;
    if (last < 0 && en->carry == 0 && steady)
        return; /* nothing in, nothing in the line: nothing out */

    const uint32_t mask = (uint32_t)r->size - 1u, pos = (uint32_t)en->pos;
    for (int32_t i = 0; i < n; ++i)
        en->line[(pos + (uint32_t)i) & mask] = buf[i];
    en->pos = (int32_t)((pos + (uint32_t)n) & mask);
    en->carry = last >= 0 ? r->size - (n - 1 - last) : en->carry > n ? en->carry - n : 0;

    float *sum = r->sum[0], *apart = side ? r->apart[0] : NULL;
    taps(&en->head, en->line, mask, pos, at, sum, apart, n);
    if (en->fade_left) {
        const float *old = r->sum[1], step = 1.0f / (float)r->fade;
        taps(&en->old, en->line, mask, pos, at, r->sum[1], side ? r->apart[1] : NULL, n);
        for (int32_t i = 0; i < n; ++i) {
            const float left = (float)(en->fade_left - 1 - i) * step;
            sum[i] += (old[i] - sum[i]) * left;
            if (apart)
                apart[i] += (r->apart[1][i] - apart[i]) * left;
        }
        en->fade_left -= n;
    }
    if (steady) {
        const float dry = en->dry, wet = en->wet;
        for (int32_t i = 0; i < n; ++i)
            buf[i] = buf[i] * dry + sum[i] * wet;
        for (int32_t i = 0; side && i < n; ++i)
            side[i] = side[i] * dry + apart[i] * wet;
        return;
    }
    const float step = 1.0f / (float)r->fade;
    for (int32_t i = 0; i < n; ++i) {
        if (en->warm > 0) {
            --en->warm;
        } else {
            en->dry = glide(en->dry, w->dry, step);
            en->wet = glide(en->wet, w->wet, step);
        }
        buf[i] = buf[i] * en->dry + sum[i] * en->wet;
        if (side)
            side[i] = side[i] * en->dry + apart[i] * en->wet;
    }
}

void sc__ens_process(sc_ens_rack *r, int seat, const sc_ens_want *w, uint32_t rate, int64_t at,
                     float *buf, float *side, uint32_t len)
{
    sc_ens *en = &r->seat[seat];
    const bool fresh = en->fresh != 0;
    en->fresh = 0;
    if (!en->on) {
        if (w->voicing == V_NONE)
            return;
        if (en->carry) {
            memset(en->line, 0, (size_t)r->size * sizeof(float));
            en->carry = 0;
        }
        head_make(&en->head, w, rate);
        en->on = 1;
        en->fade_left = 0;
        en->warm = fresh ? 0 : r->reach;
        en->dry = fresh ? w->dry : 1.0f;
        en->wet = fresh ? w->wet : 0.0f;
    } else if (fresh) { /* and the line is empty */
        en->dry = w->dry;
        en->wet = w->wet;
        en->warm = 0;
    }

    int32_t left = (int32_t)len;
    while (left > 0) {
        const sc_ens_head *h = &en->head;
        if (w->voicing != V_NONE && en->fade_left == 0 &&
            (h->voicing != w->voicing || h->loop != w->loop || h->anchor != w->anchor)) {
            if (en->carry > 0) {
                en->old = en->head;
                en->fade_left = r->fade;
            }
            head_make(&en->head, w, rate);
        }
        const int32_t n = en->fade_left > 0 && en->fade_left < left ? en->fade_left : left;
        run(r, en, w, at, buf, side, n);
        at += n;
        buf += n;
        if (side)
            side += n;
        left -= n;
    }
    if (w->voicing == V_NONE && en->wet == 0.0f && en->dry == 1.0f)
        en->on = 0;
}
