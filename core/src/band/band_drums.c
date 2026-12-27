/* The drummer: groove lanes, per-bar overlays, fills and their crash, velocity
 * variation. See band_drums.h for the contract. */
#include "band_drums.h"

#include "band_pick.h"
#include "band_takes.h"
#include "sc_rng.h"

#include <string.h>

#define BAR ((int64_t)SC_TICKS_PER_BAR_44)
#define SLOT 80 /* common grid of all lanes: 48 slots per bar holds 2, 3 and 4 steps a beat */

/* Hash streams, apart from the general ones in sc_rng.h. */
enum { STREAM_VEL = 0x40, STREAM_VEL_HABIT, STREAM_OVERLAY, STREAM_FILL_KIND, STREAM_FILL,
       STREAM_FILL_WRITTEN, STREAM_TURN_WRITTEN };

/* Velocities in 1/10000 of full scale: hit percent times lane percent. */
#define LEVEL_FULL      10000
#define GHOST_FLOOR     2500  /* a ghost note stays audible */
#define LEVEL_MIN       200
#define VARY_VEL        800
#define VARY_VEL_SMALL  500   /* accents and ghosts keep their place */

/* ---- Fills: one bar each, in place of the groove -------------------------- */

typedef struct fill_lane {
    uint8_t voice, div;
    char    pat[17]; /* a accent, n normal, g ghost, . rest */
} fill_lane;

#define FILL_LANES 6

static const fill_lane k_fills[SC_BAND_FILL_COUNT][FILL_LANES] = {
    [SC_BAND_FILL_ROCK_TOM] = { /* snare, then down the toms */
        { SC_BAND_DV_KICK,      4, "n..............." },
        { SC_BAND_DV_SNARE,     4, "a.n.a.n........." },
        { SC_BAND_DV_TOM_HI,    4, "........a.n....." },
        { SC_BAND_DV_TOM_MID,   4, "............a..." },
        { SC_BAND_DV_TOM_LOW,   4, "..............a." },
        { SC_BAND_DV_TOM_FLOOR, 4, "...............a" } },
    [SC_BAND_FILL_FUNK_SNARE] = { /* 16th snare turnaround */
        { SC_BAND_DV_KICK,      4, "n.......n......." },
        { SC_BAND_DV_SNARE,     4, "g.gng.gna.gngnaa" } },
    [SC_BAND_FILL_JAZZ_TOM] = { /* light triplets, the ride keeps going */
        { SC_BAND_DV_RIDE,      3, "n..n..n..n.." },
        { SC_BAND_DV_SNARE,     3, "......g.n.an" },
        { SC_BAND_DV_TOM_MID,   3, ".........n.." },
        { SC_BAND_DV_TOM_LOW,   3, "...........n" } },
};

/* Fills on demand (sc_band_drums_live_fill). All are read from their end, so each has a hit
 * on its last step or triplet: a press on the last 16th of a bar still gets one. */
static const fill_lane k_rock_bar[FILL_LANES] = { /* threes on the snare, then a run down */
    { SC_BAND_DV_KICK,      4, "n...n...n...n..." },
    { SC_BAND_DV_SNARE,     4, "a..a..a.nnnn...." },
    { SC_BAND_DV_TOM_HI,    4, "............aa.." },
    { SC_BAND_DV_TOM_FLOOR, 4, "..............aa" } };
static const fill_lane k_funk_bar[FILL_LANES] = { /* syncopated, with the kick in the gaps */
    { SC_BAND_DV_KICK,      4, "n..n......n....." },
    { SC_BAND_DV_SNARE,     4, "g..ag.a.gga.anna" } };
static const fill_lane k_jazz_bar[FILL_LANES] = {
    { SC_BAND_DV_RIDE,      3, "n..n..n..n.." },
    { SC_BAND_DV_SNARE,     3, "..g.nn..n..." },
    { SC_BAND_DV_TOM_HI,    3, "......nn...." },
    { SC_BAND_DV_TOM_LOW,   3, ".........nna" } };

static const fill_lane k_rock_half[2][FILL_LANES] = {
    { { SC_BAND_DV_SNARE,     4, "a.nn...." },
      { SC_BAND_DV_TOM_HI,    4, "....a..." },
      { SC_BAND_DV_TOM_MID,   4, ".....n.." },
      { SC_BAND_DV_TOM_FLOOR, 4, "......aa" } },
    { { SC_BAND_DV_KICK,      4, ".nn.nn.." }, /* two hands, then two kicks */
      { SC_BAND_DV_SNARE,     4, "a..a..aa" },
      { SC_BAND_DV_TOM_FLOOR, 4, "a..a..a." } } };
static const fill_lane k_funk_half[2][FILL_LANES] = {
    { { SC_BAND_DV_KICK,      4, "n...n..." },
      { SC_BAND_DV_SNARE,     4, "g.gngnaa" } },
    { { SC_BAND_DV_KICK,      4, "..n..n.." },
      { SC_BAND_DV_SNARE,     4, "a..na.na" } } };
static const fill_lane k_jazz_half[2][FILL_LANES] = {
    { { SC_BAND_DV_RIDE,      3, "n..n.." },
      { SC_BAND_DV_SNARE,     3, "..nn.a" },
      { SC_BAND_DV_TOM_LOW,   3, "....n." } },
    { { SC_BAND_DV_RIDE,      3, "n..n.." },
      { SC_BAND_DV_SNARE,     3, "nnn..." },
      { SC_BAND_DV_TOM_MID,   3, "...nn." },
      { SC_BAND_DV_KICK,      3, ".....a" } } };

static const fill_lane k_rock_beat[2][FILL_LANES] = {
    { { SC_BAND_DV_SNARE,     4, "an.." },
      { SC_BAND_DV_TOM_HI,    4, "..a." },
      { SC_BAND_DV_TOM_FLOOR, 4, "...a" } },
    { { SC_BAND_DV_KICK,      4, ".n.." },
      { SC_BAND_DV_SNARE,     4, "a.aa" },
      { SC_BAND_DV_TOM_FLOOR, 4, "a..." } } };
static const fill_lane k_funk_beat[2][FILL_LANES] = {
    { { SC_BAND_DV_KICK,      4, "n..." },
      { SC_BAND_DV_SNARE,     4, "gnaa" } },
    { { SC_BAND_DV_KICK,      4, ".n.." },
      { SC_BAND_DV_SNARE,     4, "a.na" } } };
static const fill_lane k_jazz_beat[2][FILL_LANES] = {
    { { SC_BAND_DV_RIDE,      3, "n.." },
      { SC_BAND_DV_SNARE,     3, "n.a" },
      { SC_BAND_DV_TOM_MID,   3, ".n." } },
    { { SC_BAND_DV_RIDE,      3, "n.." },
      { SC_BAND_DV_SNARE,     3, "nn." },
      { SC_BAND_DV_TOM_LOW,   3, "..a" } } };

/* By kind (sc_band_fill - 1), length (one, two and four beats) and choice. */
#define FILL_SIZES   3
#define FILL_CHOICES 2
static const fill_lane *const k_live_fills[SC_BAND_FILL_COUNT - 1][FILL_SIZES][FILL_CHOICES] = {
    { { k_rock_beat[0], k_rock_beat[1] }, { k_rock_half[0], k_rock_half[1] },
      { k_fills[SC_BAND_FILL_ROCK_TOM], k_rock_bar } },
    { { k_funk_beat[0], k_funk_beat[1] }, { k_funk_half[0], k_funk_half[1] },
      { k_fills[SC_BAND_FILL_FUNK_SNARE], k_funk_bar } },
    { { k_jazz_beat[0], k_jazz_beat[1] }, { k_jazz_half[0], k_jazz_half[1] },
      { k_fills[SC_BAND_FILL_JAZZ_TOM], k_jazz_bar } }
};

static uint8_t fill_hit(char c)
{
    return c == 'a' ? SC_BAND_HIT_ACCENT : c == 'n' ? SC_BAND_HIT_NORMAL
         : c == 'g' ? SC_BAND_HIT_GHOST : SC_BAND_HIT_REST;
}

/* ---- Position ------------------------------------------------------------- */

static const sc_band_drum_groove *groove_of(const sc_band_drummer *d)
{
    return d->groove < SC_BAND_DRUM_COUNT ? &sc_band_drum_grooves[d->groove] : NULL;
}

bool sc_band_drum_lane_plays(int lane, int tier)
{
    for (int k = 0; k < sc_band_drum_lanes[lane].steps; ++k)
        if (sc_band_drum_lane_hit(lane, k, tier) != SC_BAND_HIT_REST)
            return true;
    return false;
}

bool sc_band_drum_voice_plays(const sc_band_drum_groove *g, int tier, uint8_t voice)
{
    for (int i = g->lane_offset; i < g->lane_offset + g->lane_count; ++i)
        if (sc_band_drum_lanes[i].voice == voice && sc_band_drum_lane_plays(i, tier))
            return true;
    return false;
}

uint8_t sc_band_drum_voice_stroke(const sc_band_drum_groove *g, int tier, uint8_t voice, int slot)
{
    for (int i = g->lane_offset; i < g->lane_offset + g->lane_count; ++i) {
        const sc_band_drum_lane *l = &sc_band_drum_lanes[i];
        const int step = 12 / l->div; /* slots */
        if (l->voice != voice || slot % step != 0)
            continue;
        const uint8_t hit = sc_band_drum_lane_stroke(i, slot / step % l->steps, tier);
        if (hit != SC_BAND_HIT_REST)
            return hit;
    }
    return SC_BAND_HIT_REST;
}

uint8_t sc_band_drum_voice_hit(const sc_band_drum_groove *g, int tier, uint8_t voice, int slot)
{
    return sc_band_drum_step_hit(sc_band_drum_voice_stroke(g, tier, voice, slot));
}

static int64_t loop_ticks(const sc_band_drummer *d)
{
    int64_t cap = SC_MAX_LOOP_BARS * BAR;
    return d->loop_ticks < 0 ? 0 : d->loop_ticks > cap ? cap : d->loop_ticks;
}

/* Bars in the loop, a last partial bar included. */
static int loop_bars(const sc_band_drummer *d)
{
    return (int)((loop_ticks(d) + BAR - 1) / BAR);
}

bool sc_band_drums_swings(int groove)
{
    return groove >= 0 && groove < SC_BAND_DRUM_COUNT &&
           !(sc_band_drum_grooves[groove].flags & SC_BAND_DRUM_PRE_SWUNG);
}

bool sc_band_drums_own(const sc_band_drummer *d)
{
    return (d->flags & SC_BAND_DRUMS_OWN_FILLS) && d->groove < SC_BAND_DRUM_COUNT &&
           sc_band_groove_fills[d->groove].count > 0;
}

/* Number k of the groove's list. */
static const sc_band_fill_def *own_fill(const sc_band_drummer *d, int k)
{
    return &sc_band_fill_defs[sc_band_fill_ids[sc_band_groove_fills[d->groove].offset + k]];
}

/* The fills of the list for this use and length (0: any), in its order. `want`: only the low (0) or the
 * high ones (2), if there are any. */
static int own_list(const sc_band_drummer *d, uint8_t use, int beats, int want,
                    uint8_t out[SC_BAND_GROOVE_FILLS_MAX])
{
    const int count = sc_band_groove_fills[d->groove].count;
    for (int narrow = want != 1; narrow >= 0; --narrow) {
        int n = 0;
        for (int k = 0; k < count && n < SC_BAND_GROOVE_FILLS_MAX; ++k) {
            const sc_band_fill_def *f = own_fill(d, k);
            if ((f->use & use) && (beats == 0 || f->beats == beats) && (!narrow || (f->low != 0) == (want == 0)))
                out[n++] = (uint8_t)k;
        }
        if (n > 0)
            return n;
    }
    return 0;
}

static int own_every(const sc_band_drummer *d)
{
    return sc_band_drum_infos[d->groove].fill_every[sc_band_drummer_tier(d)];
}

uint8_t sc_band_drums_own_pick(const sc_band_drummer *d, int bar, bool turn)
{
    uint8_t list[SC_BAND_GROOVE_FILLS_MAX];
    const int tier = sc_band_drummer_tier(d);
    if (turn ? sc_band_drum_infos[d->groove].turn_beats[tier] == 0 : !sc_band_drums_is_fill(d, bar))
        return 0;
    const int n = own_list(d, turn ? SC_BAND_FILL_TURN : SC_BAND_FILL_AUTO, turn ? 1 : 0,
                           tier == SC_BAND_TIER_SPARSE ? 0 : 1, list);
    if (n == 0)
        return 0;
    const uint32_t start = sc_band_is_home_take(d->seed) ? 0u
        : sc_note_hash(d->seed, d->seat, 0, 0, turn ? STREAM_TURN_WRITTEN : STREAM_FILL_WRITTEN) >> 16;
    const uint32_t k = turn ? 0u : (uint32_t)((bar + 1) / own_every(d) - 1);
    return (uint8_t)(1 + list[(start + k) % (uint32_t)n]);
}

/* The own fill that ends this bar, NULL for none. */
static const sc_band_fill_def *own_at(const sc_band_drummer *d, const sc_band_drum_edits *edits, int bar)
{
    if (!sc_band_drums_own(d))
        return NULL;
    const uint8_t k = edits ? edits->turn[bar] : sc_band_drums_own_pick(d, bar, false);
    return k ? own_fill(d, k - 1) : NULL;
}

bool sc_band_drums_is_fill(const sc_band_drummer *d, int bar)
{
    const sc_band_drum_groove *g = groove_of(d);
    if (sc_band_drums_own(d)) {
        const int every = own_every(d);
        return every > 0 && bar >= 0 && bar < SC_MAX_LOOP_BARS && (bar + 1) % every == 0 &&
               (bar + 1) * BAR <= loop_ticks(d);
    }
    /* Two-bar grooves carry their own phrase and take no fills. */
    if (!g || g->fill == SC_BAND_FILL_NONE || g->bars != 1 || bar < 0)
        return false;
    int every = g->fill_every_bars ? g->fill_every_bars : SC_BAND_DRUM_FILL_EVERY;
    return bar < SC_MAX_LOOP_BARS && (bar + 1) % every == 0 && (bar + 1) * BAR <= loop_ticks(d);
}

bool sc_band_drums_in_fill(const sc_band_drummer *d, const sc_band_drum_edits *edits, int64_t tick)
{
    if (tick < 0 || tick >= loop_ticks(d) || sc_band_drums_own(d))
        return false;
    const int bar = (int)(tick / BAR);
    return sc_band_drums_is_fill(d, bar) ||
           (edits && edits->turn[bar] && tick % BAR >= BAR - SC_PPQ);
}

bool sc_band_drums_turns(int groove)
{
    return groove >= 0 && groove < SC_BAND_DRUM_COUNT &&
           sc_band_drum_grooves[groove].fill != SC_BAND_FILL_NONE &&
           sc_band_drum_grooves[groove].bars == 1;
}

/* A fill ends on a crash at the next downbeat. An own one says if it does. */
static bool crash_at_bar(const sc_band_drummer *d, const sc_band_drum_edits *edits, int bar)
{
    if (bar == 0 && (!(d->flags & SC_BAND_DRUMS_CRASH_WRAP) || loop_ticks(d) % BAR != 0))
        return false;
    const int before = bar > 0 ? bar - 1 : loop_bars(d) - 1;
    if (!sc_band_drums_is_fill(d, before))
        return false;
    const sc_band_fill_def *own = own_at(d, edits, before);
    return !own || own->crash;
}

/* ---- Overlays ------------------------------------------------------------- */

int sc_band_drums_overlay(const sc_band_drummer *d, int bar)
{
    const sc_band_drum_groove *g = groove_of(d);
    int bars = loop_bars(d);
    if (!g || g->overlay_count == 0 || bar < 0 || bar >= bars)
        return 0;
    int n = g->overlay_count;
    if (d->overlay_pin)
        return d->overlay_pin <= n ? d->overlay_pin - 1 : 0;
    return sc_band_pick_bar(d->seed, d->seat, STREAM_OVERLAY, bar, bars, n);
}

/* ---- Notes ---------------------------------------------------------------- */

static uint16_t hit_velocity(const sc_band_drummer *d, int64_t tick, uint8_t voice, uint8_t hit,
                             uint8_t lane_pct)
{
    int32_t v = sc_band_drum_hit_pct[hit] * lane_pct;
    uint32_t human = d->human_pct > 100 ? 100u : d->human_pct;
    if (human) {
        uint32_t range = hit == SC_BAND_HIT_ACCENT || hit == SC_BAND_HIT_GHOST ? VARY_VEL_SMALL
                                                                               : VARY_VEL;
        /* mostly the same in every bar, as the hands are */
        const uint32_t habit = range * human * 6u / 1000u, rest = range * human * 4u / 1000u;
        v += sc_hash_spread(sc_note_hash(d->seed, d->seat, tick % BAR, voice, STREAM_VEL_HABIT),
                            habit) +
             sc_hash_spread(sc_note_hash(d->seed, d->seat, tick, voice, STREAM_VEL), rest);
    }
    if (hit == SC_BAND_HIT_GHOST && v < GHOST_FLOOR)
        v = GHOST_FLOOR;
    if (v < LEVEL_MIN)  v = LEVEL_MIN;
    if (v > LEVEL_FULL) v = LEVEL_FULL;
    return (uint16_t)((uint32_t)v * 65535u / LEVEL_FULL);
}

int32_t sc_band_drums_open_hat_ticks(const sc_band_drum_groove *g, int tier, int64_t pattern_tick)
{
    int32_t best = (int32_t)BAR;
    for (int i = 0; i < g->lane_count; ++i) {
        const sc_band_drum_lane *l = &sc_band_drum_lanes[g->lane_offset + i];
        if (l->voice != SC_BAND_DV_HH_CLOSED && l->voice != SC_BAND_DV_HH_OPEN &&
            l->voice != SC_BAND_DV_HH_PEDAL)
            continue;
        int32_t step = SC_PPQ / l->div;
        int32_t at = (int32_t)(pattern_tick / step);
        for (int k = 1; k <= l->steps; ++k) {
            int32_t dist = (at + k) * step - (int32_t)pattern_tick;
            if (dist >= best)
                break;
            if (sc_band_drum_lane_hit(g->lane_offset + i, (at + k) % l->steps, tier) !=
                SC_BAND_HIT_REST) {
                best = dist;
                break;
            }
        }
    }
    return best;
}

typedef struct writer {
    const sc_band_drummer *d;
    const sc_band_drum_edit *edit; /* this bar's edits, or NULL */
    sc_note *out;
    int count, max;
    int tier;
} writer;

static int32_t nominal_length(uint8_t voice)
{
    return voice == SC_BAND_DV_CRASH ? SC_TICKS_PER_BAR_44
         : voice == SC_BAND_DV_RIDE ? SC_PPQ : SC_TICKS_PER_16;
}

void sc_band_drums_note(const sc_band_drummer *d, int64_t tick, uint8_t voice, uint8_t hit,
                        uint8_t lane_pct, sc_note *n)
{
    memset(n, 0, sizeof *n);
    n->tick = tick;
    n->offset_frames = 0;
    n->length_ticks = nominal_length(voice);
    n->velocity = hit_velocity(d, tick, voice, hit, lane_pct);
    n->pitch = voice;
    n->seat = d->seat;
    n->voice_index = 0;
    n->voice_count = 1;
    n->accent = hit == SC_BAND_HIT_ACCENT ? 2 : hit == SC_BAND_HIT_NORMAL ? 1 : 0;
    n->flags = (uint8_t)((hit == SC_BAND_HIT_GHOST ? SC_NOTE_GHOST : 0) |
                         (tick == 0 ? SC_NOTE_ANCHOR : 0));
}

static void put(writer *w, int64_t tick, uint8_t voice, uint8_t hit, uint8_t lane_pct,
                int32_t length)
{
    if (w->count >= w->max)
        return;
    sc_note *n = &w->out[w->count++];
    sc_band_drums_note(w->d, tick, voice, hit, lane_pct, n);
    n->length_ticks = length;
}

/* Makes the last note a roll on steps of `step` ticks. */
static void roll(writer *w, int before, uint8_t r, int step)
{
    if (r == SC_BAND_ROLL_NONE || w->count == before)
        return;
    sc_note *n = &w->out[w->count - 1];
    n->length_ticks = step * sc_band_roll_steps(r);
    n->roll = r;
}

/* A roll is a machine's: one stroke of one limb, however many hits it has. So nothing here or in the
 * touch counts its hits as strokes, and the limbs keep their rules where it begins. */
#define RAMP_LOW 40 /* percent of the written level at the soft end */
#define FLAM_PCT 45 /* the soft stroke of a flam */
int sc_band_drums_unroll(sc_note *notes, int count, uint32_t sample_rate, int max)
{
    sc_note head[SC_BAND_DRUM_MAX_PER_STEP * 3];
    bool any = false;
    for (int i = 0; i < count; ++i)
        any = any || notes[i].roll;
    if (!any || count > (int)(sizeof head / sizeof head[0]))
        return count;
    memcpy(head, notes, (size_t)count * sizeof head[0]);
    int n = 0;
    for (int i = 0; i < count; ++i) {
        const uint8_t r = head[i].roll;
        if (sc_band_is_flam(r)) {
            sc_note *hit = &notes[n++];
            *hit = head[i];
            hit->roll = SC_BAND_ROLL_NONE;
            if (hit->tick == 0 || n + count - i - 1 >= max)
                continue; /* nothing comes before the loop's start */
            notes[n] = head[i];
            notes[n].offset_frames -= sc_band_flam_frames(sample_rate);
            notes[n].velocity = (uint16_t)((uint32_t)notes[n].velocity * FLAM_PCT / 100u);
            n++;
            continue;
        }
        const int hits = sc_band_roll_hits(r), ramp = sc_band_roll_ramp(r);
        const int32_t apart = head[i].length_ticks / hits;
        for (int k = 0; k < hits && n + count - i - 1 < max; ++k) {
            sc_note *nt = &notes[n++];
            *nt = head[i];
            if (r == SC_BAND_ROLL_NONE)
                break;
            const int up = ramp == SC_BAND_RAMP_UP ? k : ramp == SC_BAND_RAMP_DOWN ? hits - 1 - k : hits - 1;
            const int pct = RAMP_LOW + (100 - RAMP_LOW) * up / (hits - 1);
            nt->tick += k * apart;
            nt->length_ticks = apart > 0 ? apart : 1;
            nt->velocity = (uint16_t)((uint32_t)nt->velocity * (uint32_t)pct / 100u);
            if (k == 0)
                nt->roll = SC_BAND_ROLL_NONE;
            else
                nt->flags = (uint8_t)(nt->flags & ~(unsigned)SC_NOTE_ANCHOR);
        }
    }
    return n;
}

/* True if the take changes this voice at `slot` of the bar. */
static bool edited(const writer *w, int slot, uint8_t voice)
{
    for (int i = 0; w->edit && i < SC_BAND_DRUM_EDITS; ++i)
        if (w->edit[i].at == slot + 1 && w->edit[i].voice == voice)
            return true;
    return false;
}

/* Lanes from the tables at `at` ticks into their pattern. `choke` is the groove whose hats
 * close an open hat. `crashed`: a crash written there is left out. `filling`: the drummer plays
 * something else, so only the hand percussion is written, and the voices in `keeps`. */
static void put_lanes(writer *w, int64_t tick, int64_t at, int first, int count,
                      const sc_band_drum_groove *choke, bool crashed, bool filling, uint16_t keeps)
{
    for (int i = first; i < first + count; ++i) {
        const sc_band_drum_lane *l = &sc_band_drum_lanes[i];
        int step = SC_PPQ / l->div;
        if (at % step != 0 || at / step >= l->steps || (filling && !SC_BAND_IS_PERC(l->voice) && !(keeps >> l->voice & 1)))
            continue;
        uint8_t hit = sc_band_drum_lane_hit(i, (int)(at / step), w->tier);
        if (hit == SC_BAND_HIT_REST || (crashed && l->voice == SC_BAND_DV_CRASH) ||
            edited(w, (int)(at % BAR / SLOT), l->voice))
            continue;
        const int before = w->count;
        put(w, tick, l->voice, hit, l->vel_pct,
            l->voice == SC_BAND_DV_HH_OPEN ? sc_band_drums_open_hat_ticks(choke, w->tier, at)
                                           : nominal_length(l->voice));
        roll(w, before, sc_band_drum_rolls[l->offset + at / step], step);
    }
}

/* The fill of one beat that ends a phrase, a little under the level of a whole one. */
#define TURN_PCT 90
static void put_turn(writer *w, int64_t tick, int64_t at, const sc_band_drum_groove *g, int choice)
{
    /* on triplets if the groove is */
    const int kind = g->flags & SC_BAND_DRUM_PRE_SWUNG ? SC_BAND_FILL_JAZZ_TOM : g->fill;
    if (kind == SC_BAND_FILL_NONE)
        return;
    const fill_lane *lanes = k_live_fills[kind - 1][0][choice % FILL_CHOICES];
    for (int i = 0; i < FILL_LANES && lanes[i].div; ++i) {
        const int step = SC_PPQ / lanes[i].div;
        uint8_t hit = at % step == 0 ? fill_hit(lanes[i].pat[at / step]) : SC_BAND_HIT_REST;
        if (at == 0 && hit == SC_BAND_HIT_GHOST)
            hit = SC_BAND_HIT_ACCENT; /* it takes the place of a backbeat */
        if (hit != SC_BAND_HIT_REST)
            put(w, tick, lanes[i].voice, hit, TURN_PCT, nominal_length(lanes[i].voice));
    }
}

static void put_fill(writer *w, int64_t tick, int64_t in_bar, uint8_t fill)
{
    for (int i = 0; i < FILL_LANES && k_fills[fill][i].div; ++i) {
        const fill_lane *l = &k_fills[fill][i];
        int step = SC_PPQ / l->div;
        if (in_bar % step != 0)
            continue;
        uint8_t hit = fill_hit(l->pat[in_bar / step]);
        if (hit != SC_BAND_HIT_REST && !edited(w, (int)(in_bar / SLOT), l->voice))
            put(w, tick, l->voice, hit, 100, nominal_length(l->voice));
    }
}

/* The hit an own fill has for a voice at `at` ticks into it. */
static uint8_t own_hit(const sc_band_fill_def *f, uint8_t voice, int64_t at)
{
    for (int i = 0; i < f->lane_count && at >= 0 && at < f->beats * SC_PPQ; ++i) {
        const sc_band_drum_lane *l = &sc_band_fill_lanes[f->lane_offset + i];
        const int step = SC_PPQ / l->div;
        if (l->voice == voice && at % step == 0 && (sc_band_fill_steps[l->offset + at / step] & 7u))
            return sc_band_fill_steps[l->offset + at / step] & 7u;
    }
    return SC_BAND_HIT_REST;
}

/* An open hat rings to the fill's next hat, or to its end. */
static int32_t own_open_hat(const sc_band_fill_def *f, int64_t at)
{
    const int64_t end = f->beats * SC_PPQ;
    int64_t t = at + SLOT;
    while (t < end && !own_hit(f, SC_BAND_DV_HH_CLOSED, t) && !own_hit(f, SC_BAND_DV_HH_OPEN, t) &&
           !own_hit(f, SC_BAND_DV_HH_PEDAL, t))
        t += SLOT;
    return (int32_t)(t - at);
}

/* An own fill at `at` ticks into it. `rolls`: only what is rolled. */
static void put_own(writer *w, int64_t tick, int64_t at, const sc_band_fill_def *f, int pct, bool rolls)
{
    for (int i = 0; i < f->lane_count; ++i) {
        const sc_band_drum_lane *l = &sc_band_fill_lanes[f->lane_offset + i];
        const int step = SC_PPQ / l->div;
        const uint8_t s = at % step == 0 ? sc_band_fill_steps[l->offset + at / step] : 0;
        const uint8_t hit = s & 7u, r = (uint8_t)(s >> 3);
        if (hit == SC_BAND_HIT_REST || (rolls && r == SC_BAND_ROLL_NONE))
            continue;
        const int before = w->count;
        put(w, tick, l->voice, hit, (uint8_t)(l->vel_pct * pct / 100),
            l->voice == SC_BAND_DV_HH_OPEN ? own_open_hat(f, at) : nominal_length(l->voice));
        roll(w, before, r, step);
        if (w->count > before)
            w->out[w->count - 1].flags |= SC_NOTE_FILL;
    }
}

/* The hits a take adds at `at` ticks into the groove, as loud as their lane plays. `perc`: only
 * those of the hand percussion. */
static void put_edits(writer *w, int64_t tick, int64_t at, const sc_band_drum_groove *g, bool perc)
{
    for (int i = 0; w->edit && i < SC_BAND_DRUM_EDITS; ++i) {
        const sc_band_drum_edit *e = &w->edit[i];
        if (e->at != at % BAR / SLOT + 1 || e->hit == SC_BAND_HIT_REST ||
            (perc && !SC_BAND_IS_PERC(e->voice)))
            continue;
        uint8_t pct = 100;
        for (int k = 0; k < g->lane_count; ++k)
            if (sc_band_drum_lanes[g->lane_offset + k].voice == e->voice &&
                sc_band_drum_lane_plays(g->lane_offset + k, w->tier))
                pct = sc_band_drum_lanes[g->lane_offset + k].vel_pct;
        const int before = w->count;
        put(w, tick, e->voice, sc_band_drum_step_hit(e->hit), pct,
            e->voice == SC_BAND_DV_HH_OPEN ? sc_band_drums_open_hat_ticks(g, w->tier, at)
                                           : nominal_length(e->voice));
        roll(w, before, (uint8_t)(e->hit >> 3), SC_PPQ / (g->div == 3 ? 3 : 4));
    }
}

/* The crash a fill lands on takes a hand. Where the notes from `first` on would then need three,
 * the hand that keeps time plays the crash in place of its own stroke. The grooves up to
 * afrobeat are left as they are: songs were made with them. A clap on top of a snare is one stroke,
 * and the hand percussion has hands of its own. */
static void free_a_hand(writer *w, int first)
{
    int hands = 0, time = -1;
    bool snare = false, clap = false;
    for (int i = first; i < w->count; ++i) {
        const int v = w->out[i].pitch;
        snare = snare || v == SC_BAND_DV_SNARE || v == SC_BAND_DV_XSTICK;
        clap = clap || v == SC_BAND_DV_CLAP;
        hands += v != SC_BAND_DV_KICK && v != SC_BAND_DV_HH_PEDAL && !SC_BAND_IS_PERC(v);
        if (v == SC_BAND_DV_HH_CLOSED || v == SC_BAND_DV_HH_OPEN || v == SC_BAND_DV_RIDE)
            time = i;
    }
    hands -= snare && clap;
    if (w->d->groove <= SC_BAND_DRUM_afrobeat || hands <= 2 || time < 0)
        return;
    for (int i = time + 1; i < w->count; ++i)
        w->out[i - 1] = w->out[i];
    w->count--;
}

int sc_band_drums_notes(const sc_band_drummer *d, int64_t from, int64_t to, sc_note *out,
                        int max)
{
    return sc_band_drums_notes_edited(d, NULL, from, to, out, max);
}

int sc_band_drums_notes_edited(const sc_band_drummer *d, const sc_band_drum_edits *edits,
                               int64_t from, int64_t to, sc_note *out, int max)
{
    const sc_band_drum_groove *g = groove_of(d);
    int64_t total = loop_ticks(d);
    if (from < 0)   from = 0;
    if (to > total) to = total;
    if (!g || from >= to || max <= 0)
        return 0;

    writer w = { d, NULL, out, 0, max, sc_band_drummer_tier(d) };
    int64_t tick = (from + SLOT - 1) / SLOT * SLOT;
    while (tick < to && w.count < max) {
        int bar = (int)(tick / BAR);
        int64_t bar_start = bar * BAR;
        int64_t bar_end = bar_start + BAR < to ? bar_start + BAR : to;
        const bool fill = !sc_band_drums_own(d) && sc_band_drums_is_fill(d, bar);
        int64_t cell_start = (bar % g->bars) * BAR; /* two-bar grooves follow the loop bar */
        const sc_band_drum_overlay *ov = NULL;
        const bool phrased = edits && edits->phrased;
        const uint8_t turn = edits ? edits->turn[bar] : 0;
        w.edit = edits ? edits->bar[bar] : NULL;
        const sc_band_fill_def *own = own_at(d, edits, bar);
        const int64_t own_from = own ? BAR - own->beats * SC_PPQ : BAR;
        if (!fill && g->overlay_count && w.tier >= sc_band_drum_infos[d->groove].overlays_from)
            ov = &sc_band_drum_overlays[g->overlay_offset +
                                        sc_band_drums_overlay(d, phrased ? edits->like[bar] : bar)];

        for (; tick < bar_end && w.count < max; tick += SLOT) {
            int64_t in_bar = tick - bar_start;
            bool crash = in_bar == 0 && crash_at_bar(d, edits, bar);
            const int first = w.count;
            if (crash)
                put(&w, tick, SC_BAND_DV_CRASH, SC_BAND_HIT_ACCENT, 100,
                    nominal_length(SC_BAND_DV_CRASH));
            if (in_bar >= own_from) {
                put_own(&w, tick, in_bar - own_from, own, 100, false);
                put_lanes(&w, tick, cell_start + in_bar, g->lane_offset, g->lane_count, g, true, true, own->keeps);
                put_edits(&w, tick, cell_start + in_bar, g, true);
                if (crash)
                    free_a_hand(&w, first);
                continue;
            }
            if (fill) {
                put_fill(&w, tick, in_bar, g->fill);
                put_lanes(&w, tick, cell_start + in_bar, g->lane_offset, g->lane_count, g, true, true, 0);
                put_edits(&w, tick, cell_start + in_bar, g, false);
                continue;
            }
            if (turn && !own && in_bar >= BAR - SC_PPQ) {
                put_turn(&w, tick, in_bar - (BAR - SC_PPQ), g, turn - 1);
                put_lanes(&w, tick, cell_start + in_bar, g->lane_offset, g->lane_count, g, true, true, 0);
                put_edits(&w, tick, cell_start + in_bar, g, true);
                continue;
            }
            put_lanes(&w, tick, cell_start + in_bar, g->lane_offset, g->lane_count, g,
                      crash || phrased, false, 0);
            if (ov)
                put_lanes(&w, tick, in_bar, ov->lane_offset, ov->lane_count, g, crash || phrased, false, 0);
            put_edits(&w, tick, cell_start + in_bar, g, false);
            if (crash)
                free_a_hand(&w, first);
        }
    }
    return w.count;
}

/* ---- Fills on demand -------------------------------------------------------- */

static const uint8_t k_energy_pct[SC_FILL_ENERGIES] = { 78, 100, 112 };

static int clamp_energy(int energy)
{
    return energy < 0 ? 0 : energy >= SC_FILL_ENERGIES ? SC_FILL_ENERGIES - 1 : energy;
}

/* The groove's own kind of fill. One that takes none in the loop gets triplets if it is
 * written in them, else the snare or the toms. */
static int fill_kind(const sc_band_drummer *d, int bar)
{
    const sc_band_drum_groove *g = groove_of(d);
    if (g && g->fill != SC_BAND_FILL_NONE)
        return g->fill;
    if (g && (g->flags & SC_BAND_DRUM_PRE_SWUNG))
        return SC_BAND_FILL_JAZZ_TOM;
    return sc_note_hash(d->seed, d->seat, bar, 0, STREAM_FILL_KIND) & 1u ? SC_BAND_FILL_ROCK_TOM
                                                                         : SC_BAND_FILL_FUNK_SNARE;
}

/* The own fill for a press: of the shortest length that reaches back to `first`, else the next longer. */
static const sc_band_fill_def *own_pressed(const sc_band_drummer *d, int64_t first, int64_t end, int energy)
{
    uint8_t list[SC_BAND_GROOVE_FILLS_MAX];
    if (!sc_band_drums_own(d))
        return NULL;
    const uint32_t h = sc_note_hash(d->seed, d->seat, first, (uint8_t)((end - 1) / BAR), STREAM_FILL);
    for (int beats = end - first <= SC_PPQ ? 1 : end - first <= 2 * SC_PPQ ? 2 : 4; beats <= 4; beats *= 2) {
        const int n = own_list(d, SC_BAND_FILL_PRESS, beats, clamp_energy(energy), list);
        if (n > 0)
            return own_fill(d, list[h % (uint32_t)n]);
    }
    return NULL;
}

sc_band_press sc_band_drums_press(const sc_band_drummer *d, int64_t first, int64_t end, int energy)
{
    const sc_band_fill_def *f = own_pressed(d, first, end, energy);
    const sc_band_press p = { f != NULL, f ? f->keeps : 0 };
    return p;
}

/* Two 16ths: what a roll can last. */
#define ROLL_REACH (2 * SC_TICKS_PER_16)

static int live_own(const sc_band_drummer *d, const sc_band_fill_def *f, int64_t from, int64_t end,
                    int energy, sc_note *out, int max)
{
    const int64_t origin = end - f->beats * SC_PPQ;
    const int pct = energy == 0 && f->low ? 100 : k_energy_pct[energy];
    bool kicks = false; /* where it has none, that is the point of it, or the groove's play on */
    for (int i = 0; i < f->lane_count; ++i)
        kicks = kicks || sc_band_fill_lanes[f->lane_offset + i].voice == SC_BAND_DV_KICK;
    writer w = { d, NULL, out, 0, max, sc_band_drummer_tier(d) };
    from = (from + SLOT - 1) / SLOT * SLOT;
    int64_t tick = from - ROLL_REACH > origin ? from - ROLL_REACH : origin;
    for (tick = tick < 0 ? 0 : tick; tick < end; tick += SLOT) {
        const int64_t at = tick - origin;
        put_own(&w, tick, at, f, pct, tick < from);
        if (energy == 2 && kicks && tick >= from && at % SC_PPQ == 0 && !own_hit(f, SC_BAND_DV_KICK, at) &&
            !own_hit(f, SC_BAND_DV_KICK, at - SC_TICKS_PER_16) && !own_hit(f, SC_BAND_DV_KICK, at + SC_TICKS_PER_16))
            put(&w, tick, SC_BAND_DV_KICK, SC_BAND_HIT_NORMAL, 100, nominal_length(SC_BAND_DV_KICK));
    }
    return w.count;
}

int sc_band_drums_live_fill(const sc_band_drummer *d, int64_t from, int64_t first, int64_t end,
                            int energy, sc_note *out, int max)
{
    if (from < 0 || end <= from || end > loop_ticks(d))
        return 0;
    energy = clamp_energy(energy);
    const sc_band_fill_def *own = own_pressed(d, first, end, energy);
    if (own)
        return live_own(d, own, from, end, energy, out, max);
    const int bar = (int)((end - 1) / BAR);
    const int size = end - first <= SC_PPQ ? 0 : end - first <= 2 * SC_PPQ ? 1 : 2;
    const uint32_t h = sc_note_hash(d->seed, d->seat, first, (uint8_t)bar, STREAM_FILL);
    const fill_lane *lanes = k_live_fills[fill_kind(d, bar) - 1][size][h % FILL_CHOICES];
    const int64_t origin = end - ((int64_t)SC_PPQ << size); /* where the whole fill starts */

    writer w = { d, NULL, out, 0, max, sc_band_drummer_tier(d) };
    int64_t tick = (from + SLOT - 1) / SLOT * SLOT;
    if (tick < origin)
        tick = origin;
    for (; tick < end; tick += SLOT) {
        const int64_t at = tick - origin;
        bool kick = false;
        for (int i = 0; i < FILL_LANES && lanes[i].div; ++i) {
            const int step = SC_PPQ / lanes[i].div;
            if (at % step != 0)
                continue;
            const uint8_t hit = fill_hit(lanes[i].pat[at / step]);
            if (hit == SC_BAND_HIT_REST || (energy == 0 && hit == SC_BAND_HIT_GHOST))
                continue;
            kick = kick || lanes[i].voice == SC_BAND_DV_KICK;
            put(&w, tick, lanes[i].voice, hit, k_energy_pct[energy], nominal_length(lanes[i].voice));
        }
        if (energy == 2 && !kick && at % SC_PPQ == 0)
            put(&w, tick, SC_BAND_DV_KICK, SC_BAND_HIT_NORMAL, 100, nominal_length(SC_BAND_DV_KICK));
    }
    return w.count;
}

int sc_band_drums_landing(const sc_band_drummer *d, int64_t tick, bool bar_line, int energy,
                          sc_note *out)
{
    energy = clamp_energy(energy);
    writer w = { d, NULL, out, 0, 2, sc_band_drummer_tier(d) };
    if (energy == 2 || (energy == 1 && bar_line))
        put(&w, tick, SC_BAND_DV_CRASH, SC_BAND_HIT_ACCENT, 100, nominal_length(SC_BAND_DV_CRASH));
    if (energy != 1 || !bar_line)
        put(&w, tick, SC_BAND_DV_KICK, energy == 0 ? SC_BAND_HIT_NORMAL : SC_BAND_HIT_ACCENT, 100,
            nominal_length(SC_BAND_DV_KICK));
    return w.count;
}
