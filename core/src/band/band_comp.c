/* Comp cells: pattern steps to timed hits. See band_comp.h. */
#include "band_comp.h"

#include "../sc_internal.h"
#include "band_pick.h"

#define BAR ((int32_t)SC_TICKS_PER_BAR)

enum { STREAM_VARIANT = 0x50 }; /* apart from the drummer's hash streams */

int sc_band_comp_vel_pct(uint8_t step, int k, int div, int beats_per_bar)
{
    if (sc_band_step_accent(step))
        return sc_band_vel_tier_pct[2]; /* an authored accent is the ceiling */
    int base = sc_band_vel_tier_pct[sc_band_step_artic(step) == SC_BAND_A_CHUG ? 0 : 1];
    int beats = beats_per_bar > 0 ? beats_per_bar : 1;
    int v = base + (k % (div * beats) == 0 ? 12 : k % div == 0 ? 5 : -3);
    return v < 20 ? 20 : v > 97 ? 97 : v;
}

bool sc_band_comp_arps(int pattern)
{
    if (pattern < 0 || pattern >= SC_BAND_COMP_COUNT)
        return false;
    const sc_band_comp_pattern *p = &sc_band_comp_patterns[pattern];
    for (int i = 0; i < p->steps * (1 + p->variants); ++i)
        if (sc_band_step_target(sc_band_comp_steps[p->offset + i]) == SC_BAND_T_ARP)
            return true;
    return false;
}

void sc_band_comp_variants(uint8_t pattern, uint32_t seed, uint8_t seat, int32_t total_ticks,
                           uint8_t out[SC_MAX_LOOP_BARS])
{
    int n = pattern < SC_BAND_COMP_COUNT ? sc_band_comp_patterns[pattern].variants : 0;
    int bars = (total_ticks + BAR - 1) / BAR;
    if (bars > SC_MAX_LOOP_BARS)
        bars = SC_MAX_LOOP_BARS;
    for (int bar = 0; bar < SC_MAX_LOOP_BARS; ++bar)
        out[bar] = (uint8_t)sc_band_pick_bar(seed, seat, STREAM_VARIANT, bar, bars, n);
}

/* ---- Grid positions ---------------------------------------------------------- */

typedef struct grid {
    const sc_band_comp_pattern *p;
    const uint8_t *variant;
    const sc_band_comp_edits *edits; /* or NULL */
    int32_t dur;        /* ticks per step */
    int32_t slot_start; /* the grid starts here and at every bar line after it */
    int32_t end;        /* sounding end of the chord */
} grid;

static int32_t bar_start(int32_t t) { return t / BAR * BAR; }

static int32_t segment_start(const grid *g, int32_t t)
{
    int32_t b = bar_start(t);
    return b > g->slot_start ? b : g->slot_start;
}

/* How far the steps after the first move onto the triplets of the bar. */
static int32_t shift(const grid *g, int32_t seg)
{
    return g->p->div == 3 ? sc_band_on_triplet(seg) - seg : 0;
}

/* First grid position at or after `t` (t >= slot_start). */
static int32_t snap(const grid *g, int32_t t)
{
    int32_t seg = segment_start(g, t), next_bar = bar_start(t) + BAR;
    if (t == seg)
        return seg;
    int32_t first = seg + g->dur + shift(g, seg);
    int32_t at = t <= first ? first : first + (t - first + g->dur - 1) / g->dur * g->dur;
    return at < next_bar ? at : next_bar;
}

static int step_index(const grid *g, int32_t t)
{
    int32_t seg = segment_start(g, t);
    return t == seg ? 0 : (t - seg - shift(g, seg)) / g->dur;
}

/* Step byte at grid position `t`. */
static uint8_t step_at(const grid *g, int32_t t)
{
    const sc_band_comp_pattern *p = g->p;
    const uint8_t *steps = &sc_band_comp_steps[p->offset];
    int bar = (t / BAR) % SC_MAX_LOOP_BARS, at = step_index(g, t);
    for (int i = 0; g->edits && i < SC_BAND_COMP_EDITS; ++i)
        if (g->edits->bar[bar][i].at == at + 1)
            return g->edits->bar[bar][i].step;
    if (p->variants) /* the variants stand in for the main grid */
        steps += p->steps * (1 + g->variant[bar] % p->variants);
    return steps[sc__pattern_bar(t, p->bars) * p->div * 4 + at];
}

/* The hit after the one at `t`, or `stop`. At most a few bars: no pattern rests that long. */
static int32_t next_hit(const grid *g, int32_t t, int32_t stop)
{
    int32_t n = snap(g, t + 1);
    while (n < stop && step_at(g, n) == 0)
        n = snap(g, n + 1);
    return n < stop ? n : stop;
}

/* Where a hit at `t` ends. */
static int32_t hit_end(const grid *g, int32_t t, uint8_t artic, int32_t min_length)
{
    int pct = artic < SC_BAND_ARTIC_COUNT ? sc_band_artic_len_pct[artic] : 100;
    if (pct == SC_BAND_LEN_TO_END)
        return g->end;
    if (pct == SC_BAND_LEN_TO_NEXT)
        return next_hit(g, t, g->end);
    int32_t len = (g->dur * pct + 50) / 100;
    if (len < min_length)
        len = min_length;
    const int32_t end = t + len < g->end ? t + len : g->end;
    return pct > 100 ? next_hit(g, t, end) : end; /* longer than a step: the next hit cuts it */
}

/* Appends the hit at grid position `t`, sounding from `sound` (<= t), reported at `tick`. */
static int put(const grid *g, int32_t t, int32_t sound, int32_t tick, uint8_t slot,
               int32_t min_length, sc_band_comp_hit *out, int n, int max)
{
    uint8_t step = step_at(g, t);
    if (sc_band_step_target(step) == SC_BAND_T_REST || n >= max)
        return n;
    sc_band_comp_hit *h = &out[n];
    h->tick = tick;
    h->length = hit_end(g, t, sc_band_step_artic(step), min_length) - sound;
    h->slot = slot;
    h->target = sc_band_step_target(step);
    h->artic = sc_band_step_artic(step);
    h->vel_pct = (uint8_t)sc_band_comp_vel_pct(step, step_index(g, t), g->p->div, 4);
    h->accent = sc_band_step_accent(step) ? 2 : h->artic == SC_BAND_A_CHUG ? 0 : 1;
    return n + 1;
}

int sc_band_comp_hits(const sc_band_timeline *tl, uint8_t pattern,
                      const uint8_t variant[SC_MAX_LOOP_BARS], int32_t min_length,
                      int64_t from, int64_t to, sc_band_comp_hit *out, int max)
{
    return sc_band_comp_hits_edited(tl, pattern, variant, NULL, min_length, from, to, out, max);
}

int sc_band_comp_hits_edited(const sc_band_timeline *tl, uint8_t pattern,
                             const uint8_t variant[SC_MAX_LOOP_BARS],
                             const sc_band_comp_edits *edits, int32_t min_length, int64_t from,
                             int64_t to, sc_band_comp_hit *out, int max)
{
    if (from < 0)               from = 0;
    if (to > tl->total_ticks)   to = tl->total_ticks;
    if (pattern >= SC_BAND_COMP_COUNT || from >= to)
        return 0;
    const sc_band_comp_pattern *p = &sc_band_comp_patterns[pattern];
    const int32_t lo = (int32_t)from, hi = (int32_t)to;

    int n = 0;
    for (int i = 0; i < tl->count; ++i) {
        const sc_band_window *w = &tl->win[i];
        if (w->end <= lo || w->start >= hi)
            continue;
        grid g = { p, variant, edits, SC_PPQ / p->div, w->slot_start, w->end };
        if (w->flags & SC_BAND_WIN_PUSHED) {
            bool strike = w->start >= lo; /* the early start lies in this span */
            if (w->flags & SC_BAND_WIN_WRAPPED) {
                /* Step 0 of the first chord, whose body is window 0 of the next pass. */
                g.slot_start = 0;
                g.end = tl->win[0].end;
                if (strike)
                    n = put(&g, 0, w->start - tl->total_ticks, w->start, w->slot, min_length,
                            out, n, max);
                continue;
            }
            if (strike)
                n = put(&g, w->slot_start, w->start, w->start, w->slot, min_length, out, n,
                        max);
        }
        int32_t t = snap(&g, lo > w->slot_start ? lo : w->slot_start);
        if (t == w->slot_start && (w->flags & (SC_BAND_WIN_PUSHED | SC_BAND_WIN_CONTINUES)))
            t = snap(&g, t + 1); /* this strike has moved to the early start */
        for (int32_t stop = hi < w->end ? hi : w->end; t < stop; t = snap(&g, t + 1))
            n = put(&g, t, t, t, w->slot, min_length, out, n, max);
    }
    return n;
}
