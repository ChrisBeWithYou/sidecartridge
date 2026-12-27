/* The bass player: pattern figures, walking line, counter-line. See band_bass.h. */
#include "band_bass.h"

#include "../band_tables.h"
#include "../sc_internal.h"

#include <string.h>

/* Probabilities as thresholds on a raw 32-bit draw: ceil(p * 2^32). */
#define P_50 2147483648u
#define P_55 2362232013u
#define P_60 2576980378u
#define P_70 3006477108u
#define P_80 3435973837u

#define BEAT   SC_PPQ
#define EIGHTH (SC_PPQ / 2)
#define MAX_LEAP 9

enum { GHOST = 0, NORMAL = 1, ACCENT = 2 };

static int iabs(int v) { return v < 0 ? -v : v; }
static int mod12(int v) { return ((v % 12) + 12) % 12; }
static bool has(uint16_t mask, int iv) { return ((mask >> iv) & 1u) != 0; }

/* ---- Register ------------------------------------------------------------- */

int sc_band_bass_clamp(int m)
{
    int lo = sc_band_bass_range.floor, hi = sc_band_bass_range.ceil;
    if (m < lo) m += 12 * ((lo - m + 11) / 12);
    if (m > hi) m -= 12 * ((m - hi + 11) / 12);
    return m;
}

int sc_band_bass_root(int pc, int max_iv)
{
    int lo = sc_band_bass_range.floor;
    int cap = sc_band_bass_range.ceil - max_iv;
    if (cap > sc_band_bass_range.root_cap)
        cap = sc_band_bass_range.root_cap;
    int m = lo + mod12(pc - lo);
    /* When neither octave fits, stay high rather than drop below the floor. */
    if (m > cap && m - 12 >= lo)
        m -= 12;
    return m;
}

int sc_band_bass_nearest(int pc, int ref)
{
    int up = mod12(pc - ref);
    return sc_band_bass_clamp(ref + (up > 6 ? up - 12 : up));
}

/* ---- Segments ------------------------------------------------------------- */

int sc_band_bass_segments(const sc_band_timeline *tl, const sc_harmony_frame *frames,
                          sc_band_bass_seg out[SC_BAND_BASS_MAX_SEGS])
{
    int n = 0;
    int32_t early = 0; /* how far chord 0 reaches back across the seam */
    if (tl->count > 1 && (tl->win[tl->count - 1].flags & SC_BAND_WIN_WRAPPED))
        early = tl->total_ticks - tl->win[tl->count - 1].start;

    for (int i = 0; i < tl->count; ++i) {
        const sc_band_window *w = &tl->win[i];
        if (w->flags & SC_BAND_WIN_WRAPPED)
            continue; /* played by the first segment */
        const sc_harmony_frame *f = &frames[w->slot];
        int32_t start = i == 0 ? w->start - early : w->start;
        for (int32_t grid = w->slot_start; grid < w->end && n < SC_BAND_BASS_MAX_SEGS;) {
            int32_t bar_end = (grid / SC_TICKS_PER_BAR + 1) * SC_TICKS_PER_BAR;
            sc_band_bass_seg *s = &out[n++];
            s->grid = grid;
            s->start = start;
            s->end = bar_end < w->end ? bar_end : w->end;
            s->iv_mask = f->stated_mask;
            s->root_pc = (uint8_t)(f->root_pc % 12);
            grid = start = bar_end;
        }
    }
    return n;
}

/* Beats a segment has room for: whole beats from the grid, where half a beat still
 * counts, so a chord shortened by the next chord's 8th push keeps its last beat. */
static int seg_beats(const sc_band_bass_seg *s)
{
    int b = (s->end - s->grid + BEAT / 2) / BEAT;
    return b < 1 ? 1 : b > SC_BAND_BASS_MAX_BEATS ? SC_BAND_BASS_MAX_BEATS : b;
}

/* Appends a note at grid offset `at` holding until offset `until`. The first note of a
 * pushed segment starts early and keeps its end. */
static int put(const sc_band_bass_seg *s, int32_t at, int32_t until, int pitch, int tier,
               sc_band_bass_note *out, int n, int max)
{
    int32_t tick = at == 0 ? s->start : s->grid + at;
    int32_t end = s->grid + until;
    if (end > s->end)
        end = s->end;
    if (end <= tick || n >= max)
        return n;
    out[n].tick = tick;
    out[n].length = end - tick;
    out[n].pitch = (uint8_t)pitch;
    out[n].tier = (uint8_t)tier;
    out[n].hold = 0;
    out[n].slide = 0;
    out[n].slide_len = out[n].joins = 0;
    return n + 1;
}

/* ---- Pattern figures ------------------------------------------------------- */

int sc_band_bass_pattern(uint8_t figure, const sc_band_bass_seg *seg, int first_step,
                         sc_band_bass_note *out, int max)
{
    if (figure >= SC_BAND_BASS_COUNT)
        return 0;
    const sc_band_bass_figure *fig = &sc_band_bass_figures[figure];
    if (fig->generator != SC_BAND_GEN_PATTERN || fig->steps == 0 || fig->div == 0)
        return 0;
    const sc_band_bass_step *step = &sc_band_bass_steps[fig->offset];
    int steps = fig->steps;
    int32_t dur = BEAT / fig->div;

    int max_iv = 0;
    for (int i = 0; i < steps; ++i)
        if (step[i].flags && step[i].iv > max_iv)
            max_iv = step[i].iv;
    int root = sc_band_bass_root(seg->root_pc, max_iv);

    /* How far the steps after the first move. */
    const int32_t shift = fig->div == 3 ? sc_band_on_triplet(seg->grid) - seg->grid : 0;
    /* Steps that move earlier can move in from past the end, so they are judged where they land. Steps
     * that move later are judged where they were: the last of them may still be the bar's lead-in. */
    const int32_t early = shift < 0 ? shift : 0;
    int n = 0;
    for (int k = 0; n < max && seg->grid + k * dur + early < seg->end; ++k) {
        const sc_band_bass_step *st = &step[(first_step + k) % steps];
        if (!st->flags)
            continue;
        int32_t at = k == 0 ? 0 : k * dur + shift;
        if (k > 1 && seg->grid + at >= seg->end && (first_step + k + 1) % (fig->div * 4) == 0 &&
            !step[(first_step + k - 1) % steps].flags) {
            at -= dur;
            if (n > 0 && out[n - 1].tick + out[n - 1].length > seg->grid + at) /* it rang on */
                out[n - 1].length = seg->grid + at - out[n - 1].tick;
        }
        int32_t until = at + dur * 9 / 10;
        const uint8_t tenths = sc_band_bass_lens[fig->offset + (first_step + k) % steps];
        if (tenths) {
            until = at + dur * tenths / 10;
        } else if (st->flags & SC_BAND_B_HOLD) {
            /* To the next strike; the grid repeats, so it is at most `steps` away. */
            int j = 1;
            while (j < steps && !step[(first_step + k + j) % steps].flags)
                ++j;
            until = (k + j) * dur + shift;
        }
        if (k == 0 && shift < 0 && until > dur + shift && step[(first_step + 1) % steps].flags)
            until = dur + shift; /* the second step has come closer */
        int tier = (st->flags & SC_BAND_B_ACCENT) ? ACCENT
                 : (st->flags & SC_BAND_B_GHOST) ? GHOST : NORMAL;
        const int was = n;
        n = put(seg, at, until, root + (st->flags & SC_BAND_B_PEDAL ? 0 : st->iv), tier, out, n, max);
        const sc_band_bass_slide *sl = &sc_band_bass_slides[fig->offset + (first_step + k) % steps];
        if (n > was) {
            out[was].hold = st->flags & (SC_BAND_B_TIE | SC_BAND_B_PEDAL);
            out[was].slide = sl->from;
            out[was].slide_len = sl->len;
        }
    }
    return n;
}

/* ---- Walking line ----------------------------------------------------------- */

typedef struct walk_pool {
    uint16_t mask; /* intervals above the root */
    uint8_t  root_pc;
} walk_pool;

static bool in_pool(const walk_pool *p, int note)
{
    return has(p->mask, mod12(note - p->root_pc));
}

/* The last beat: a step into the next segment's landing, or the next chord's fifth. */
static int walk_approach(int first, int land_pc, int next_root_pc, int beats, uint32_t roll)
{
    int land = sc_band_bass_nearest(land_pc, first);
    int side = first >= land ? 1 : -1; /* come from the side the line is on */
    int a = roll < P_55 ? land + side
          : roll < P_80 ? sc_band_bass_nearest(next_root_pc + 7, land)
          : land + 2 * side;
    if (mod12(a) == land_pc) /* would repeat across the bar line */
        a = land + side;
    a = sc_band_bass_clamp(a);
    if (a == first && beats == 2)
        a = sc_band_bass_clamp(land + (first > land ? -1 : 1));
    return a;
}

/* Beat b of the middle: the pool note nearest the straight line from the first note to
 * the approach, preferring steps. Distances are scaled by 2 * (beats - 1), which keeps
 * the interpolated target and the 1.5 semitone leap penalty exact. Ties go low. */
static int walk_middle(const walk_pool *pool, int first, int appr, int last, int b, int beats)
{
    int den = beats - 1, best = -1, best_d = 0;
    for (int m = sc_band_bass_range.floor; m <= sc_band_bass_range.ceil; ++m) {
        if (!in_pool(pool, m) || m == last || iabs(m - last) > MAX_LEAP)
            continue;
        if (b == beats - 2 && m == appr)
            continue;
        int d = 2 * iabs(den * (m - first) - (appr - first) * b);
        if (iabs(m - last) > 4)
            d += 3 * den;
        if (best < 0 || d < best_d) {
            best = m;
            best_d = d;
        }
    }
    return best >= 0 ? best : sc_band_bass_clamp(last + (appr >= last ? 2 : -2));
}

/* An octave fold can leave an awkward leap: refold it, or swap in a pool note. */
static void walk_repair(const walk_pool *pool, int *note, int count)
{
    int lo = sc_band_bass_range.floor, hi = sc_band_bass_range.ceil;
    for (int i = 1; i < count; ++i) {
        int prev = note[i - 1], gap = note[i] - prev;
        bool more = i + 1 < count;
        if (iabs(gap) <= MAX_LEAP || iabs(gap) == 12)
            continue;
        int alt = note[i] + (gap > 0 ? -12 : 12);
        if (alt >= lo && alt <= hi && alt != prev && (!more || alt != note[i + 1])) {
            note[i] = alt;
            continue;
        }
        for (int m = lo; m <= hi; ++m) {
            if (!in_pool(pool, m) || m == prev || iabs(m - prev) > MAX_LEAP)
                continue;
            if (more && (m == note[i + 1] || iabs(note[i + 1] - m) > MAX_LEAP))
                continue;
            note[i] = m;
            break;
        }
    }
}

/* The middle of a bar of the same chord is settled by its first note and its approach. */
#define WALKED 12
typedef struct walked { int first, appr, note[SC_BAND_BASS_MAX_BEATS]; } walked;

/* `same`: as in sc_band_timeline. */
static int walk(const sc_band_bass_seg *seg, int count, sc_band_rng *rng, sc_band_bass_note *out, int max,
                bool same)
{
    walked known[WALKED];
    int knows = 0;
    uint8_t land_iv[SC_BAND_BASS_MAX_SEGS] = { 0 };
    bool changed[SC_BAND_BASS_MAX_SEGS] = { false };
    if (count > SC_BAND_BASS_MAX_SEGS)
        count = SC_BAND_BASS_MAX_SEGS;

    /* Pass 1: the degree every segment lands on, so each approach can aim at the real
     * landing. A new chord lands on its root; a repeated one may open on the fifth or
     * the third. */
    for (int i = 0; i < count; ++i) {
        uint16_t mask = seg[i].iv_mask;
        changed[i] = i == 0 || seg[i].root_pc != seg[i - 1].root_pc ||
                     mask != seg[i - 1].iv_mask;
        if (changed[i])
            continue;
        uint32_t r = sc_band_rng_next(rng);
        if (r >= P_80)
            land_iv[i] = has(mask, 4) ? 4 : has(mask, 3) ? 3 : 0;
        else if (r >= P_50)
            land_iv[i] = has(mask, 7) ? 7 : 0;
    }

    int n = 0, prev = -1;
    for (int i = 0; i < count; ++i) {
        const sc_band_bass_seg *s = &seg[i];
        int nx = (i + 1) % count;
        int beats = seg_beats(s);
        int note[SC_BAND_BASS_MAX_BEATS];
        int land_pc = (s->root_pc + land_iv[i]) % 12;
        note[0] = prev < 0 ? sc_band_bass_root(land_pc, 0) : sc_band_bass_nearest(land_pc, prev);

        if (beats >= 2) {
            int appr = walk_approach(note[0], (seg[nx].root_pc + land_iv[nx]) % 12,
                                     seg[nx].root_pc, beats, sc_band_rng_next(rng));
            /* Chord tones plus the second, and the sixth over major and dominant
             * colours (never over a flat fifth). */
            walk_pool pool = { (uint16_t)(s->iv_mask | 1u << 2), s->root_pc };
            if ((has(s->iv_mask, 4) || has(s->iv_mask, 10)) && !has(s->iv_mask, 6))
                pool.mask = (uint16_t)(pool.mask | 1u << 9);
            const bool whole = same && beats == SC_BAND_BASS_MAX_BEATS;
            int k = 0;
            while (k < knows && (known[k].first != note[0] || known[k].appr != appr))
                ++k;
            if (whole && k < knows) {
                memcpy(note, known[k].note, sizeof note);
            } else {
                const int first = note[0];
                for (int b = 1; b <= beats - 2; ++b)
                    note[b] = walk_middle(&pool, note[0], appr, note[b - 1], b, beats);
                note[beats - 1] = appr;
                walk_repair(&pool, note, beats);
                if (whole && knows < WALKED) {
                    known[knows].first = first;
                    known[knows].appr = appr;
                    memcpy(known[knows++].note, note, sizeof note);
                }
            }
        }
        for (int b = 0; b < beats; ++b)
            n = put(s, b * BEAT, b * BEAT + BEAT * 9 / 10, note[b],
                    b == 0 && changed[i] ? ACCENT : NORMAL, out, n, max);
        prev = note[beats - 1];
    }
    return n;
}

int sc_band_bass_walk(const sc_band_bass_seg *seg, int count, sc_band_rng *rng,
                      sc_band_bass_note *out, int max)
{
    return walk(seg, count, rng, out, max, false);
}

/* ---- Counter-line ------------------------------------------------------------ */

static int put_8th(const sc_band_bass_seg *s, int slot, int pitch, int tier,
                   sc_band_bass_note *out, int n, int max)
{
    return put(s, slot * EIGHTH, slot * EIGHTH + BEAT * 45 / 100, pitch, tier, out, n, max);
}

int sc_band_bass_counterline(const sc_band_bass_seg *seg, int count, sc_band_rng *rng,
                             sc_band_bass_note *out, int max)
{
    int n = 0;
    for (int i = 0; i < count; ++i) {
        const sc_band_bass_seg *s = &seg[i];
        int beats = seg_beats(s);
        int root = sc_band_bass_root(s->root_pc, 12);
        /* The root window may leave the octave one semitone over the ceiling. */
        bool octave_fits = root + 12 <= sc_band_bass_range.ceil + 1;
        int fifth = root + 7;
        bool flat_seven = has(s->iv_mask, 10) || (has(s->iv_mask, 3) && !has(s->iv_mask, 4));
        int colour = root + (flat_seven ? 10 : 9);
        int land = sc_band_bass_nearest(seg[(i + 1) % count].root_pc, root);
        int appr = sc_band_bass_clamp(land + (root >= land ? 1 : -1));

        /* The approach takes the last 8th. If the next chord's push covers it, the
         * approach moves to the last 8th that is left and replaces the note there. */
        int appr_slot = beats * 2 - 1;
        int last_slot = (s->end - s->grid - 1) / EIGHTH;
        if (appr_slot > last_slot)
            appr_slot = last_slot;

        n = put_8th(s, 0, root, ACCENT, out, n, max);
        if (beats >= 4) {
            n = put_8th(s, 3, sc_band_rng_next(rng) < P_60 ? fifth : colour, NORMAL, out, n, max);
            int pop = octave_fits && sc_band_rng_next(rng) < P_60 ? root + 12 : fifth;
            n = put_8th(s, 4, pop, NORMAL, out, n, max);
            if (sc_band_rng_next(rng) < P_70)
                n = put_8th(s, 5, pop, GHOST, out, n, max);
            if (appr_slot > 6)
                n = put_8th(s, 6, fifth, NORMAL, out, n, max);
            n = put_8th(s, appr_slot, appr, NORMAL, out, n, max);
        } else if (beats >= 2) {
            int pop = octave_fits && sc_band_rng_next(rng) < P_50 ? root + 12 : fifth;
            if (appr_slot > 2)
                n = put_8th(s, 2, pop, NORMAL, out, n, max);
            n = put_8th(s, appr_slot, appr, NORMAL, out, n, max);
        }
    }
    return n;
}

/* ---- Plan --------------------------------------------------------------------- */

void sc_band_bass_plan_build(sc_band_bass_plan *plan, const sc_band_timeline *tl,
                             const sc_harmony_frame *frames, uint8_t figure, uint32_t seed)
{
    sc_band_bass_seg seg[SC_BAND_BASS_MAX_SEGS];
    int segs = sc_band_bass_segments(tl, frames, seg);
    int max = SC_BAND_BASS_MAX_NOTES, n = 0;
    sc_band_rng rng;
    sc_band_rng_seed(&rng, seed);
    plan->count = 0;
    if (figure >= SC_BAND_BASS_COUNT)
        return;

    const sc_band_bass_figure *fig = &sc_band_bass_figures[figure];
    switch (fig->generator) {
    case SC_BAND_GEN_WALKING:
        n = walk(seg, segs, &rng, plan->note, max, tl->same);
        break;
    case SC_BAND_GEN_COUNTERLINE:
        n = sc_band_bass_counterline(seg, segs, &rng, plan->note, max);
        break;
    default:
        for (int i = 0; i < segs; ++i) {
            /* A two-bar figure takes its bar from the loop, not from the chord. */
            int first = sc__pattern_bar(seg[i].grid, fig->bars) * (fig->div * 4);
            n += sc_band_bass_pattern(figure, &seg[i], first, plan->note + n, max - n);
        }
        break;
    }

    /* A first note pushed across the seam belongs to the end of the loop. */
    if (n > 0 && plan->note[0].tick < 0) {
        sc_band_bass_note early = plan->note[0];
        early.tick += tl->total_ticks;
        memmove(&plan->note[0], &plan->note[1], (size_t)(n - 1) * sizeof plan->note[0]);
        plan->note[n - 1] = early;
    }
    plan->count = n;
}

void sc_band_bass_tie(sc_band_bass_plan *plan, const sc_band_timeline *tl)
{
    const bool wrapped = tl->count > 0 && (tl->win[tl->count - 1].flags & SC_BAND_WIN_WRAPPED);
    const int64_t early = wrapped ? tl->win[tl->count - 1].start : INT64_MAX; /* the first chord again */
    int n = 0; /* notes kept */
    while (n < plan->count && !(plan->note[n].hold & SC_BAND_B_TIE))
        ++n; /* nothing changes before the first tied one, and most lines have none */
    if (n == plan->count)
        return;
    for (int i = n; i < plan->count; ++i) {
        const sc_band_bass_note b = plan->note[i];
        sc_band_bass_note *last = n > 0 ? &plan->note[n - 1] : NULL;
        if (last && (last->hold & SC_BAND_B_TIE)) {
            last->length = b.tick - last->tick;
            /* a glide from the same pitch is none, a scoop is a stroke; and the first chord is always
             * struck, so that it is there after the loop end */
            const bool scoops = b.slide_len && b.slide != SC_BAND_SLIDE_PREV;
            if ((b.hold & SC_BAND_B_TIE) && b.pitch == last->pitch && !scoops && !(b.tick >= early && last->tick < early))
                continue; /* rings on */
        }
        plan->note[n++] = b;
    }
    plan->count = n;
    if (n == 0 || !(plan->note[n - 1].hold & SC_BAND_B_TIE))
        return;
    sc_band_bass_note *last = &plan->note[n - 1];
    last->length = tl->total_ticks - last->tick;
    /* A first chord that is pushed is struck before the loop end and lasts into the next pass. */
    if (last->tick >= early)
        last->length += plan->note[0].tick < tl->win[0].end ? plan->note[0].tick : tl->win[0].end;
}

void sc_band_bass_join(sc_band_bass_plan *plan, int32_t total_ticks)
{
    for (int i = 0; i < plan->count; ++i) {
        sc_band_bass_note *b = &plan->note[i];
        if (!b->slide_len || b->slide != SC_BAND_SLIDE_PREV)
            continue;
        sc_band_bass_note *was = &plan->note[i > 0 ? i - 1 : plan->count - 1];
        const int32_t since = i > 0 ? b->tick - was->tick : b->tick - was->tick + total_ticks;
        const int32_t gap = since - was->length;
        b->slide = (int8_t)(was->pitch - b->pitch); /* the register is two octaves */
        if (b->slide == 0 || gap > SC_PPQ) {
            b->slide = 0;
            b->slide_len = 0;
            continue;
        }
        b->joins |= 1;
        if (gap <= SC_TICKS_PER_16) {
            was->length = since;
            was->joins |= 2;
        }
    }
}

int sc_band_bass_plan_notes(const sc_band_bass_plan *plan, int64_t from, int64_t to,
                            sc_note *out, int max)
{
    int lo = 0, hi = plan->count; /* first note at or after `from` */
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (plan->note[mid].tick < from)
            lo = mid + 1;
        else
            hi = mid;
    }
    int n = 0;
    for (; lo < plan->count && plan->note[lo].tick < to && n < max; ++lo, ++n) {
        const sc_band_bass_note *b = &plan->note[lo];
        sc_note *nt = &out[n];
        memset(nt, 0, sizeof *nt);
        nt->tick = b->tick;
        nt->length_ticks = b->length;
        nt->velocity = (uint16_t)(sc_band_vel_tier_pct[b->tier] * 65535u / 100u);
        nt->pitch = b->pitch;
        nt->voice_count = 1;
        nt->accent = b->tier;
        nt->flags = (uint8_t)((b->tick == 0 ? SC_NOTE_ANCHOR : 0) |
                              (b->tier == GHOST ? SC_NOTE_GHOST : 0) | (b->joins & 1 ? SC_NOTE_LEGATO : 0) |
                              (b->hold & SC_BAND_B_TIE || b->joins & 2 ? SC_NOTE_FULL : 0));
        if (b->slide_len) { /* never longer than the note */
            const int ticks = b->slide_len * (SC_TICKS_PER_16 / 4);
            nt->glide_semis = b->slide;
            nt->glide_ticks = (uint16_t)(ticks < b->length ? ticks : b->length);
        }
    }
    return n;
}
