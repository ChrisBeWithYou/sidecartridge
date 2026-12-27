/* The bare band. See band_bare.h for the rules. */
#include "band_bare.h"

#include "band_takes.h"
#include "sc_rng.h"

#include <string.h>

#define BAR   ((int64_t)SC_TICKS_PER_BAR_44)
#define SLOT  80
#define SLOTS 48
#define BEATS 0x001001001001ull /* the four beats of a bar */
#define OFFS  (BEATS << 6)      /* the 8ths between them */

enum { STREAM_PICKUP = 0x90 };

static int bits(uint64_t m)
{
    int n = 0;
    for (; m; m &= m - 1)
        ++n;
    return n;
}

/* ---- Drums ------------------------------------------------------------------ */

/* Slots of a voice in the sparse tier. `lock`: only kicks tied to the bass that way, or 0. */
static void slots_of(const sc_band_drum_groove *g, uint8_t voice, uint8_t lock, uint64_t out[2],
                     uint8_t *vel_pct)
{
    out[0] = out[1] = 0;
    for (int i = g->lane_offset; i < g->lane_offset + g->lane_count; ++i) {
        const sc_band_drum_lane *l = &sc_band_drum_lanes[i];
        for (int k = 0; l->voice == voice && k < l->steps; ++k) {
            const uint8_t raw = sc_band_drum_steps[l->offset + k];
            const int slot = k * (12 / l->div);
            if (sc_band_drum_lane_hit(i, k, SC_BAND_TIER_SPARSE) == SC_BAND_HIT_REST ||
                (lock && sc_band_drum_step_lock(raw) != lock) || slot >= 2 * SLOTS)
                continue;
            out[slot / SLOTS] |= 1ull << (slot % SLOTS);
            *vel_pct = l->vel_pct;
        }
    }
}

/* A bar without anchors keeps its kicks on beats 1 and 3, or else its first. */
static uint64_t strongest(uint64_t kicks)
{
    const uint64_t strong = kicks & (1ull | 1ull << 24);
    return strong ? strong : kicks & (0 - kicks);
}

/* The pulse a timekeeper is heard as: the beats, or the 8ths between them where he plays those, or
 * all he has. */
static void thin(uint64_t m[2], int bars)
{
    static const uint64_t keep[2] = { BEATS, OFFS };
    for (int k = 0; k < 2; ++k)
        if (bits(m[0] & keep[k]) + bits(m[1] & keep[k]) >= 2 * bars) {
            m[0] &= keep[k];
            m[1] &= keep[k];
            return;
        }
}

void sc_band_bare_drums_build(sc_band_bare_drums *b, const sc_band_drummer *d)
{
    /* who keeps the time: cymbals before the pedal and the hands, the snare last, and the hand
     * percussion where the drummer has nothing to keep it with. A clave with a timeline comes first. */
    static const uint8_t order[] = { SC_BAND_DV_HH_CLOSED, SC_BAND_DV_RIDE, SC_BAND_DV_HH_OPEN,
                                     SC_BAND_DV_HH_PEDAL, SC_BAND_DV_XSTICK, SC_BAND_DV_TOM_FLOOR,
                                     SC_BAND_DV_TOM_LOW, SC_BAND_DV_SNARE, SC_BAND_DV_SHAKER,
                                     SC_BAND_DV_COWBELL, SC_BAND_DV_TAMBOURINE, SC_BAND_DV_CLAVE,
                                     SC_BAND_DV_CONGA_LOW, SC_BAND_DV_CLAP };
    memset(b, 0, sizeof *b);
    b->pickup = -1;
    b->time_voice = SC_BAND_NONE;
    if (d->groove >= SC_BAND_DRUM_COUNT)
        return;
    const sc_band_drum_groove *g = &sc_band_drum_grooves[d->groove];
    const uint8_t flags = sc_band_drum_infos[d->groove].flags;
    b->bars = g->bars > 1 ? 2 : 1;

    uint64_t all[2];
    slots_of(g, SC_BAND_DV_KICK, 0, all, &b->kick_pct);
    slots_of(g, SC_BAND_DV_KICK, SC_BAND_LOCK_ANCHOR, b->kick, &b->kick_pct);
    for (int k = 0; k < b->bars; ++k)
        if (!b->kick[k])
            b->kick[k] = strongest(all[k]);

    uint64_t m[2];
    int most = 0;
    for (size_t i = 0; i < sizeof order; ++i) {
        const bool line = (flags & SC_BAND_INFO_CLAVE) &&
                          (order[i] == SC_BAND_DV_XSTICK || order[i] == SC_BAND_DV_CLAVE);
        slots_of(g, order[i], 0, m, &b->time_pct);
        const int n = bits(m[0]) + bits(m[1]);
        /* the first in the list that plays; between hat and ride the one with more to do */
        if (n == 0 || !(line || b->time_voice == SC_BAND_NONE ||
                        (order[i] == SC_BAND_DV_RIDE && n > most)))
            continue;
        most = n;
        b->time_voice = order[i];
        memcpy(b->time, m, sizeof m);
    }
    if (b->time_voice != SC_BAND_NONE) {
        slots_of(g, b->time_voice, 0, m, &b->time_pct); /* for its level */
        const bool hand = b->time_voice == SC_BAND_DV_XSTICK || b->time_voice == SC_BAND_DV_CLAVE;
        const bool line = (flags & (hand ? SC_BAND_INFO_CLAVE : SC_BAND_INFO_BELL)) != 0;
        if (!line) /* a timeline is what it is: all of it */
            thin(b->time, b->bars);
    }

    /* A sparse groove with nothing to leave out keeps the first kick of each bar. */
    int sparse = 0;
    for (uint8_t v = 0; v < SC_BAND_DV_ALL; ++v) {
        uint8_t unused;
        slots_of(g, v, 0, m, &unused);
        sparse += bits(m[0]) + bits(m[1]);
    }
    if (bits(b->kick[0]) + bits(b->kick[1]) + bits(b->time[0]) + bits(b->time[1]) >= sparse)
        for (int k = 0; k < 2; ++k)
            b->kick[k] &= 0 - b->kick[k];
    /* One that has no more than that to begin with keeps one stroke of the time a bar, and no end. */
    if (bits(b->kick[0]) + bits(b->kick[1]) + bits(b->time[0]) + bits(b->time[1]) >= sparse) {
        for (int k = 0; k < 2; ++k)
            b->time[k] &= 0 - b->time[k];
        return;
    }

    if (flags & SC_BAND_INFO_PLAIN) /* every bar of his is the same */
        return;
    /* The end of the loop: one hit an 8th before it, a take may have it a 16th or a beat's third
     * before. A loop of one bar has no end to mark. */
    if (d->loop_ticks < 2 * BAR || d->loop_ticks > SC_MAX_LOOP_BARS * BAR)
        return;
    const bool threes = (g->flags & SC_BAND_DRUM_PRE_SWUNG) != 0;
    const bool moved = !sc_band_is_home_take(d->seed) &&
                       (sc_note_hash(d->seed, d->seat, 0, 0, STREAM_PICKUP) & 1u);
    b->pickup = (int32_t)(d->loop_ticks - SLOT * (threes ? (moved ? 8 : 4) : (moved ? 3 : 6)));
    b->pickup_voice = sc_band_drum_voice_plays(g, SC_BAND_TIER_SPARSE, SC_BAND_DV_SNARE)
                          ? SC_BAND_DV_SNARE
                      : b->time_voice != SC_BAND_DV_XSTICK &&
                                sc_band_drum_voice_plays(g, SC_BAND_TIER_SPARSE, SC_BAND_DV_XSTICK)
                          ? SC_BAND_DV_XSTICK
                          : SC_BAND_DV_KICK;
    const int64_t bar = b->pickup / BAR % b->bars, slot = b->pickup % BAR / SLOT;
    const uint64_t there = b->pickup_voice == SC_BAND_DV_KICK ? b->kick[bar]
                         : b->pickup_voice == b->time_voice ? b->time[bar] : 0;
    if (there >> slot & 1)
        b->pickup = -1;
}

int sc_band_bare_drums_notes(const sc_band_bare_drums *b, const sc_band_drummer *d, int64_t from,
                             int64_t to, sc_note *out, int max)
{
    int n = 0;
    if (from < 0) from = 0;
    if (to > d->loop_ticks) to = d->loop_ticks;
    if (b->bars == 0)
        return 0;
    for (int64_t tick = (from + SLOT - 1) / SLOT * SLOT; tick < to; tick += SLOT) {
        const int bar = (int)(tick / BAR % b->bars), slot = (int)(tick % BAR / SLOT);
        if ((b->kick[bar] >> slot & 1) && n < max)
            sc_band_drums_note(d, tick, SC_BAND_DV_KICK, SC_BAND_HIT_NORMAL, b->kick_pct, &out[n++]);
        if (b->time_voice != SC_BAND_NONE && (b->time[bar] >> slot & 1) && n < max)
            sc_band_drums_note(d, tick, b->time_voice, SC_BAND_HIT_NORMAL, b->time_pct, &out[n++]);
        if (tick == b->pickup && n < max)
            sc_band_drums_note(d, tick, b->pickup_voice, SC_BAND_HIT_NORMAL, 100, &out[n++]);
    }
    return n;
}

/* ---- Bass --------------------------------------------------------------------- */

static bool plays_at(const sc_band_bass_plan *line, int32_t tick)
{
    for (int i = 0; i < line->count; ++i)
        if (line->note[i].tick == tick)
            return true;
    return false;
}

/* The first slot after `t` where the line plays. `at` goes along the line. */
static int32_t next_played(const sc_band_bass_plan *line, int *at, int32_t t)
{
    while (*at < line->count && (line->note[*at].tick <= t || line->note[*at].tick % SLOT))
        ++*at;
    return *at < line->count ? line->note[*at].tick : INT32_MAX;
}

/* Strikes at every chord, and inside it on the slots of `anchor` where the line plays too. Returns
 * the count; writes the notes to `out` unless it is NULL. */
static int strikes(const sc_band_bass_plan *line, const sc_band_timeline *tl,
                   const sc_harmony_frame *frames, const uint64_t anchor[2], int bars,
                   sc_band_bass_note *out)
{
    int n = 0, at = 0;
    for (int i = 0; i < tl->count; ++i) {
        const sc_band_window *w = &tl->win[i];
        const sc_harmony_frame *f = &frames[w->slot];
        const bool wrapped = (w->flags & SC_BAND_WIN_WRAPPED) != 0;
        const uint8_t pitch = (uint8_t)sc_band_bass_root(f->bass_iv ? f->bass_pc : f->root_pc, 0);
        const int first = n;
        /* a pushed chord is held over its beat, so its anchors start after the slot does */
        for (int32_t t = (w->start + SLOT - 1) / SLOT * SLOT; t < w->end;
             t = tl->same ? next_played(line, &at, t) : t + SLOT) {
            const bool chord = t == w->start && !(w->flags & SC_BAND_WIN_CONTINUES);
            const bool on = !wrapped && t > w->slot_start && t > w->start &&
                            (anchor[t / BAR % bars] >> (t % BAR / SLOT) & 1) &&
                            (tl->same || plays_at(line, t));
            if ((!chord && !on) || n >= SC_BAND_BASS_MAX_NOTES)
                continue;
            if (out)
                out[n] = (sc_band_bass_note){ .tick = t, .pitch = pitch, .tier = 1 };
            ++n;
        }
        /* each to the next; the last one to the end of the chord */
        for (int k = first; out && k < n; ++k) {
            int32_t end = k + 1 < n ? out[k + 1].tick : w->end;
            if (wrapped && k + 1 == n) { /* rings on in the next pass, to its first strike there */
                end = tl->total_ticks + tl->win[0].end;
                if (out[0].tick < tl->win[0].end)
                    end = tl->total_ticks + out[0].tick;
            }
            out[k].length = end - out[k].tick;
        }
    }
    return n;
}

void sc_band_bare_bass(sc_band_bass_plan *line, const sc_band_timeline *tl,
                       const sc_harmony_frame *frames, const sc_band_bare_drums *drums)
{
    static const uint64_t plain[2] = { 1ull | 1ull << 24, 1ull | 1ull << 24 };
    static const uint64_t bar_lines[2] = { 1, 1 }, none[2] = { 0, 0 };
    const bool with = drums && drums->bars > 0 && (drums->kick[0] | drums->kick[1]);
    const uint64_t *sets[3] = { with ? drums->kick : plain, bar_lines, none };
    int pick = 0, n = 0;
    for (; pick < 3; ++pick) {
        n = strikes(line, tl, frames, sets[pick], pick == 0 && with ? drums->bars : 2, NULL);
        if (n < line->count)
            break;
    }
    if (pick == 3) /* a line of one note a chord stays one */
        pick = 2;
    sc_band_bass_plan bare; /* 6 KB of stack */
    bare.count = strikes(line, tl, frames, sets[pick], pick == 0 && with ? drums->bars : 2,
                         bare.note);
    *line = bare;
}
