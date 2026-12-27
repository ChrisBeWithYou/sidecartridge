/* Dynamics of the pitched seats. See band_dynamics.h. */
#include "band_dynamics.h"

#include "../sc_internal.h"
#include "band_comp.h"

#include <string.h>

#define BAR  ((int64_t)SC_TICKS_PER_BAR)
#define FULL 56000 /* a written accent without all this (sc_feel.c) */

/* Hash streams, apart from those of the other band modules. */
enum { STREAM_HABIT = 0xA0, STREAM_NOTE, STREAM_VOICE };

/* Percent by 16th of the bar; the triplets that fall on none have two of their own. */
typedef struct places { uint8_t at[16], mid, late; } places;

typedef struct manner {
    places  comp, bass;
    uint8_t ghost;       /* percent of a written ghost note */
    uint8_t phrase;      /* depth of the phrase, percent */
    uint8_t change;      /* and of what a chord change brings */
    uint8_t habit, note, voice; /* variation, + and - percent */
} manner;

static const manner k_manner[SC_ACCENT_COUNT] = {
    /* on one and three, the band pushing into the bar line */
    [SC_ACCENT_STEADY] = {
        { { 112, 72, 88, 78,  97, 72, 90, 80, 106, 72, 88, 80,  99, 74, 94, 92 }, 76, 86 },
        { { 114, 70, 84, 78,  95, 70, 86, 78, 106, 70, 85, 80,  95, 74, 92, 92 }, 74, 84 },
        72, 100, 100, 3, 4, 4 },
    /* the one, the rest in the cracks: 16ths before a beat over the ones after it */
    [SC_ACCENT_POCKET] = {
        { { 112, 62, 88, 80,  92, 60, 96, 82, 104, 62, 90, 86,  90, 64, 100, 92 }, 74, 88 },
        { { 122, 60, 84, 76,  88, 62, 92, 78, 102, 62, 92, 86,  88, 66, 96, 94 }, 70, 84 },
        62, 100, 100, 4, 5, 5 },
    /* the off-beat is where a swung chord speaks; the walking bass leans on two and four */
    [SC_ACCENT_SWING] = {
        { {  94, 68, 104, 78, 102, 70, 108, 80,  92, 68, 104, 78, 104, 72, 112, 84 }, 74, 106 },
        { {  98, 62, 76, 68, 112, 62, 76, 68,  92, 62, 76, 68, 112, 66, 82, 74 }, 64, 78 },
        64, 120, 100, 5, 6, 6 },
    /* the chop over the beat, the bass on it */
    [SC_ACCENT_OFFBEAT] = {
        { {  92, 70, 105, 82,  94, 70, 102, 80,  90, 70, 106, 84,  94, 72, 103, 88 }, 76, 92 },
        { { 106, 68, 90, 80,  92, 68, 94, 80, 102, 68, 90, 84,  90, 72, 98, 92 }, 74, 86 },
        66, 80, 80, 3, 4, 4 },
    /* three, three and two */
    [SC_ACCENT_CLAVE] = {
        { { 108, 68, 82, 106,  84, 70, 110, 80,  92, 68, 100, 82, 106, 72, 96, 88 }, 76, 90 },
        { { 108, 66, 80, 102,  80, 68, 108, 78,  94, 66, 86, 80, 110, 70, 94, 86 }, 74, 86 },
        64, 100, 100, 4, 5, 5 },
    /* the line of the phrase before the beat */
    [SC_ACCENT_SINGING] = {
        { { 110, 78, 88, 82,  93, 78, 87, 81, 103, 78, 88, 82,  92, 78, 88, 86 }, 82, 86 },
        { { 112, 76, 86, 80,  92, 76, 85, 80, 104, 76, 86, 80,  91, 76, 87, 86 }, 80, 84 },
        66, 220, 110, 4, 5, 5 },
    /* accents set by hand on the steps of a machine: the same ones in every bar */
    [SC_ACCENT_MACHINE] = {
        { { 108, 78, 92, 98,  90, 78, 104, 84, 100, 78, 92, 98,  90, 80, 104, 88 }, 84, 92 },
        { { 110, 78, 90, 96,  92, 78, 102, 84, 102, 78, 90, 96,  92, 80, 102, 88 }, 84, 92 },
        70, 50, 50, 0, 0, 0 },
};

/* Percent times ten where each bar of a phrase of so many bars begins and ends. */
static const uint16_t k_phrase[5][4][2] = {
    { { 1000, 1000 } },
    { { 1000, 1000 } },
    { { 960, 1005 }, { 1005, 1095 } },
    { { 960, 1005 }, { 1005, 1020 }, { 1000, 1100 } },
    { { 945, 1000 }, { 1000, 1050 }, { 960, 1015 }, { 1015, 1120 } }
};

/* What a chord change brings, percent. */
#define NEW_CHORD   5
#define EARLY_CHORD 12 /* a push */
#define LEAD_IN     6  /* the last half beat before the next */

static int blend(int pct, int depth) { return 100 + (pct - 100) * depth / 100; }

static uint32_t root(uint64_t x)
{
    uint64_t r = 0;
    for (uint64_t bit = 1ull << 31; bit; bit >>= 1)
        if ((r | bit) * (r | bit) <= x)
            r |= bit;
    return (uint32_t)r;
}

/* The notes of a chord against each other, at the power of as many equal ones. */
static void build_voices(sc_band_dynamics *d, int balance)
{
    const uint64_t between = (uint64_t)(1000 - 5 * balance), low = (uint64_t)(1000 - 3 * balance);
    for (int i = 0; i < 3; ++i)
        d->voice[0][i] = d->voice[1][i] = 1000;
    for (int n = 2; n <= SC_MAX_CHORD_NOTES; ++n) {
        const uint64_t power = low * low + (uint64_t)(n - 2) * between * between + 1000000u;
        const uint64_t top = root((uint64_t)n * 1000000000000ull / power);
        d->voice[n][0] = (uint16_t)(low * top / 1000u);
        d->voice[n][1] = (uint16_t)(between * top / 1000u);
        d->voice[n][2] = (uint16_t)top;
    }
}

void sc_band_dynamics_build(sc_band_dynamics *d, const sc_song *song, const sc_band_timeline *tl, int seat)
{
    const sc_seat *st = &song->seats[seat];
    memset(d, 0, sizeof *d);
    if (st->feel.accent_shape == SC_ACCENT_FLAT || st->feel.accent_shape >= SC_ACCENT_COUNT)
        return;
    d->shape = st->feel.accent_shape;
    d->depth = st->feel.accent_depth > 100 ? 100 : st->feel.accent_depth;
    d->seed = st->take_seed;
    d->seat = (uint8_t)seat;
    d->total = tl->total_ticks;
    d->bass = st->role == SC_SEAT_BASS;
    d->make_up = 1000;
    /* One voice that runs through a whole chord has one strength for all of it. */
    build_voices(d, sc_seat_voice(st) == SC_VOICE_ARP_CHORD ? 0 : st->feel.balance > 100 ? 100 : st->feel.balance);
    for (int i = 0; i < tl->count; ++i) {
        const int slot = tl->win[i].slot, before = tl->win[(i + tl->count - 1) % tl->count].slot;
        if (i == 0 || (slot != before && memcmp(song->chords[slot].h, song->chords[before].h, sizeof song->chords[slot].h)))
            d->changes |= 1u << slot;
    }
}

/* ---- One note ----------------------------------------------------------------------- */

int sc_band_dynamics_phrase(const sc_band_dynamics *d, int64_t tick)
{
    const int bars = (int)((d->total + BAR - 1) / BAR), bar = (int)(tick / BAR), first = bar / 4 * 4;
    const int len = bars - first < 4 ? bars - first : 4;
    if (len <= bar - first) /* past the loop */
        return 1000;
    const int from = k_phrase[len][bar - first][0], to = k_phrase[len][bar - first][1];
    const int here = from + (int)((to - from) * (tick % BAR) / BAR);
    return 1000 + (here - 1000) * k_manner[d->shape].phrase / 100 * d->depth / 100;
}

/* Percent of the place in the bar, a written accent and a ghost note included. */
static int place_pct(const sc_band_dynamics *d, int64_t tick, uint8_t accent)
{
    const manner *m = &k_manner[d->shape];
    const places *p = d->bass ? &m->bass : &m->comp;
    const int in = (int)(tick % BAR), at = in % SC_PPQ;
    int pct = at == SC_PPQ / 3 ? p->mid : at == 2 * SC_PPQ / 3 ? p->late
            : p->at[(in + SC_TICKS_PER_16 / 2) / SC_TICKS_PER_16 % 16];
    if (accent == 2 && pct < 100)
        pct = 100;
    if (accent == 0)
        pct = m->ghost;
    return blend(pct, d->depth);
}

/* Per mille: what is his own about a place in the bar, the same in every one. */
static int habit(const sc_band_dynamics *d, int64_t in_bar)
{
    return 1000 + sc_hash_spread(sc_note_hash(d->seed, d->seat, in_bar, 0, STREAM_HABIT), k_manner[d->shape].habit * 10u);
}

/* Percent, by the chord that sounds at the tick. */
static int change_pct(const sc_band_dynamics *d, const sc_band_timeline *tl, int64_t tick)
{
    const int i = sc_band_window_at(tl, tick);
    if (i < 0)
        return 100;
    const sc_band_window *w = &tl->win[i], *next = &tl->win[(i + 1) % tl->count];
    int more = 0;
    if (d->held)
        return 100; /* every note of it is a new chord */
    if (tick == w->start && (d->changes >> w->slot & 1u) && !(w->flags & SC_BAND_WIN_CONTINUES))
        more = w->flags & SC_BAND_WIN_PUSHED ? EARLY_CHORD : NEW_CHORD;
    else if (tick >= w->end - SC_PPQ / 2 && next->slot != w->slot && (d->changes >> next->slot & 1u))
        more = LEAD_IN;
    return 100 + more * k_manner[d->shape].change / 100 * d->depth / 100;
}

/* From a written velocity (65535 = an accent) and a weight in millionths. What goes over the loudest
 * written note is held back to a third, so accents on accents still differ and the peaks stay put. */
static int32_t struck(uint16_t written, int64_t weight)
{
    int64_t v = (int64_t)written * FULL / 65535 * weight / 1000000;
    if (v > FULL)
        v = FULL + (v - FULL) / 3;
    return (int32_t)(v > 65535 ? 65535 : v < 1 ? 1 : v);
}

void sc_band_dynamics_apply(const sc_band_dynamics *d, const sc_band_timeline *tl, sc_note *notes, int count)
{
    const manner *m = &k_manner[d->shape];
    int64_t beat = 0; /* of all notes on one tick with one accent */
    for (int i = 0; i < count; ++i) {
        sc_note *n = &notes[i];
        if (i == 0 || n->tick != n[-1].tick || n->accent != n[-1].accent) {
            const uint32_t own = sc_note_hash(d->seed, d->seat, n->tick, 0, STREAM_NOTE);
            const int place = d->held ? 100000 : place_pct(d, n->tick, n->accent) * habit(d, n->tick % BAR);
            beat = (int64_t)place * change_pct(d, tl, n->tick) / 100 * sc_band_dynamics_phrase(d, n->tick) / 1000 *
                   (1000 + sc_hash_spread(own, m->note * 10u)) / 1000 * d->make_up / 100; /* millionths */
        }
        int64_t weight = beat;
        if (n->voice_count > 1) {
            const int count_in = n->voice_count > SC_MAX_CHORD_NOTES ? SC_MAX_CHORD_NOTES : n->voice_count;
            const int which = n->voice_index == 0 ? 0 : n->voice_index == n->voice_count - 1 ? 2 : 1;
            const uint32_t h = sc_note_hash(d->seed, d->seat, n->tick, n->voice_index, STREAM_VOICE);
            weight = weight * d->voice[count_in][which] / 1000 * (1000 + sc_hash_spread(h, m->voice * 10u)) / 1000;
        }
        n->velocity = (uint16_t)struck(n->velocity, weight);
    }
}

/* ---- Make-up --------------------------------------------------------------------------- */

/* From the pattern and the length of the loop, never from the chords: another chord changes the notes
 * around it and not how loud the rest of the loop is. */
typedef struct powers { uint64_t flat, played; } powers; /* a loop full of notes comes to 2^51 */

static void add(powers *p, int pct, uint8_t vel_pct, int64_t weight, uint32_t length)
{
    int v = pct * vel_pct;
    v = v > 10000 ? 10000 : v;
    const uint16_t written = (uint16_t)(v * 65535 / 10000);
    const uint64_t flat = (uint64_t)written * FULL / 65535, played = (uint64_t)struck(written, weight);
    p->flat += flat * flat * length;
    p->played += played * played * length;
}

static void make_up(sc_band_dynamics *d, const powers *p)
{
    if (!p->flat || !p->played)
        return;
    const uint32_t by = root(p->flat * 1000u / (p->played / 1000u + 1u)); /* per mille */
    d->make_up = (uint16_t)((uint32_t)d->make_up * (by < 700u ? 700u : by > 1400u ? 1400u : by) / 1000u);
}

/* Bars that stand for the loop: the phrases of four are all alike. */
static int bars_of(const sc_band_dynamics *d)
{
    const int bars = (int)((d->total + BAR - 1) / BAR);
    return bars % 4 == 0 ? 4 : bars < 8 ? bars : 8;
}

/* Millionths of a note of the pattern in a bar of the loop. */
static int64_t weight_at(const sc_band_dynamics *d, int bar, int64_t at, uint8_t accent)
{
    const int64_t tick = bar * BAR + at;
    return (int64_t)place_pct(d, at, accent) * habit(d, at) / 100 *
           sc_band_dynamics_phrase(d, tick < d->total ? tick : d->total - 1);
}

void sc_band_dynamics_comp(sc_band_dynamics *d, uint8_t pattern, uint8_t vel_pct)
{
    if (!sc_band_dynamics_on(d))
        return;
    const sc_band_comp_pattern *p = &sc_band_comp_patterns[pattern];
    const int in_bar = p->div * 4, step_ticks = SC_PPQ / p->div;
    powers sum = { 0, 0 };
    for (int i = 0; i < p->steps * (1 + p->variants); ++i) {
        const uint8_t step = sc_band_comp_steps[p->offset + i], artic = sc_band_step_artic(step);
        if (sc_band_step_target(step) == SC_BAND_T_REST)
            continue;
        int pct = sc_band_comp_vel_pct(step, i % in_bar, p->div, 4);
        uint8_t accent = sc_band_step_accent(step) ? 2 : artic == SC_BAND_A_CHUG ? 0 : 1;
        if ((p->flags & SC_BAND_PAT_RETARGET) && artic == SC_BAND_A_CHUCK) /* as comp_notes() has it */
            pct = sc_band_vel_tier_pct[accent = accent == 2 ? 1 : 0];
        for (int bar = i % p->steps / in_bar; bar < bars_of(d); bar += p->bars)
            add(&sum, pct, vel_pct, weight_at(d, bar, i % in_bar * step_ticks, accent), 1);
    }
    make_up(d, &sum);
}

void sc_band_dynamics_bass(sc_band_dynamics *d, uint8_t figure, uint8_t vel_pct)
{
    if (!sc_band_dynamics_on(d))
        return;
    const sc_band_bass_figure *f = &sc_band_bass_figures[figure];
    const sc_band_bass_step *step = &sc_band_bass_steps[f->offset];
    powers sum = { 0, 0 };
    if (f->generator == SC_BAND_GEN_PATTERN) {
        const int in_bar = f->div * 4, step_ticks = SC_PPQ / f->div;
        for (int i = 0, next; i < f->steps; i = next) {
            next = i + 1;
            while (next < f->steps && !step[next].flags) /* a long note is more of it */
                ++next;
            const uint8_t is = step[i].flags;
            if (!is)
                continue;
            const uint8_t tier = is & SC_BAND_B_ACCENT ? 2 : is & SC_BAND_B_GHOST ? 0 : 1;
            const bool once = (is & SC_BAND_B_TIE) && (is & SC_BAND_B_PEDAL); /* struck at the top of the loop only */
            for (int bar = i / in_bar; bar < bars_of(d); bar += f->bars)
                add(&sum, sc_band_vel_tier_pct[tier], vel_pct,
                    weight_at(d, once ? 0 : bar, i % in_bar * step_ticks, tier), (uint32_t)(next - i));
        }
    } else { /* on every beat, or on the 8ths */
        const int every = f->generator == SC_BAND_GEN_WALKING ? SC_PPQ : SC_PPQ / 2;
        for (int bar = 0; bar < bars_of(d); ++bar)
            for (int t = 0; t < SC_TICKS_PER_BAR; t += every)
                add(&sum, sc_band_vel_tier_pct[1], vel_pct, weight_at(d, bar, t, 1), 1);
    }
    make_up(d, &sum);
}

void sc_band_dynamics_line(sc_band_dynamics *d, const sc_band_bass_plan *line, uint8_t vel_pct)
{
    if (!sc_band_dynamics_on(d))
        return;
    powers sum = { 0, 0 };
    for (int i = 0; i < line->count; ++i) {
        const sc_band_bass_note *n = &line->note[i];
        add(&sum, sc_band_vel_tier_pct[n->tier], vel_pct, weight_at(d, (int)(n->tick / BAR), n->tick % BAR, n->tier),
            (uint32_t)(n->length / SC_TICKS_PER_16 + 1));
    }
    make_up(d, &sum);
}

void sc_band_dynamics_held(sc_band_dynamics *d)
{
    if (!sc_band_dynamics_on(d))
        return;
    powers sum = { 0, 0 };
    d->held = 1;
    for (int bar = 0; bar < bars_of(d); ++bar) /* where a held chord is struck, as a rule */
        add(&sum, 50, 100, (int64_t)sc_band_dynamics_phrase(d, bar * BAR) * 1000, 1);
    make_up(d, &sum);
}
