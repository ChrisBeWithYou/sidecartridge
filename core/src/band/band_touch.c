/* Touch: habits, drift, limits, strum and the pulse of the hats. See band_touch.h. */
#include "band_touch.h"

#include "../sc_internal.h"
#include "band_feel.h"

#include <string.h>

#define BAR  ((int64_t)SC_TICKS_PER_BAR)
#define SLOT 80             /* the band's common grid */
#define KNOT (2 * SC_PPQ)   /* between two knots of the drift */

/* Hash streams, apart from those of the other band modules. */
enum { STREAM_HABIT = 0x80, STREAM_DRIFT, STREAM_REST, STREAM_DRAG };

/* Shares of the variation, percent: they add up to its peak. */
#define HABIT_PCT 45
#define DRIFT_PCT 35
#define REST_PCT  20

#define DRAG_MOST_US 60000 /* the look-ahead holds 80 ms */
#define DRAG_MOST    6750000000ll /* over bpm_milli: 45 % of a 16th, short of the next swung one */

const sc_band_limb_limits sc_band_limbs[SC_BAND_LIMB_COUNT] = {
    [SC_BAND_LIMB_KICK]     = { 1500,  -3000,  3000 },
    [SC_BAND_LIMB_BACKBEAT] = { 2000,  -5000, 20000 },
    [SC_BAND_LIMB_GHOST]    = { 4000, -12000, 12000 },
    [SC_BAND_LIMB_CYMBAL]   = { 3000, -12000, 12000 },
    [SC_BAND_LIMB_TOM]      = { 3000, -12000, 12000 },
    [SC_BAND_LIMB_CLAVE]    = { 1000,  -2000,  2000 },
    [SC_BAND_LIMB_BASS]     = { 4000,  -8000,  8000 },
    [SC_BAND_LIMB_CHORDS]   = { 4000,  -8000, 25000 },
    [SC_BAND_LIMB_SECTION]  = { 3000,      0, 20000 },
};

static int32_t clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

int sc_band_touch_engine_pct(uint8_t engine)
{
    return engine == SC_ENGINE_FM ? 70 : engine == SC_ENGINE_WAVE ? 60 : 30;
}

/* The finest steps a voice of this groove plays on. */
static uint8_t lane_grid(const sc_band_drum_groove *g, int tier, uint8_t voice)
{
    uint8_t grid = 0;
    for (int i = 0; i < g->lane_count; ++i) {
        const sc_band_drum_lane *l = &sc_band_drum_lanes[g->lane_offset + i];
        for (int k = 0; l->voice == voice && k < l->steps; ++k) {
            if (sc_band_drum_lane_hit(g->lane_offset + i, k, tier) == SC_BAND_HIT_REST)
                continue;
            const int at = k % l->div * (SC_PPQ / l->div);
            const uint8_t here = l->div == 3 ? 3 : at == 0 ? 1 : at == SC_PPQ / 2 ? 2 : 4;
            grid = here > grid ? here : grid;
        }
    }
    return grid;
}

void sc_band_touch_build(sc_band_touch *t, const sc_song *song, int seat)
{
    const sc_seat *st = &song->seats[seat];
    const int engine = sc_band_touch_engine_pct(st->patch.engine);
    memset(t, 0, sizeof *t);
    t->seed = st->take_seed;
    t->seat = (uint8_t)seat;
    t->total = (int32_t)sc__song_total_ticks(song);
    t->vary_us = st->feel.loose_ms * 10 * engine;
    t->bpm_milli = (int32_t)(sc__song_bpm(song) * 1000.0 + 0.5);
    t->slow_pct = clamp(10000000 / t->bpm_milli, 70, 130);
    const int32_t most = (int32_t)(1800000000ll / t->bpm_milli); /* 12 % of a 16th */
    t->lean_us = clamp(st->feel.timing_ms * 1000, -most, most);
    t->swung = song->swing_pct > 50;
    t->limb = st->role == SC_SEAT_BASS ? SC_BAND_LIMB_BASS
            : st->role == SC_SEAT_SECTION ? SC_BAND_LIMB_SECTION : SC_BAND_LIMB_CHORDS;

    t->hi_us = sc_band_limbs[t->limb].hi;
    if (st->role != SC_SEAT_DRUMS && st->feel.drag_hi_ms > 0) {
        const int32_t far = (int32_t)(DRAG_MOST / t->bpm_milli);
        t->hi_us = far < DRAG_MOST_US ? far : DRAG_MOST_US;
        t->drag_hi_us = clamp(st->feel.drag_hi_ms * 1000, 0, t->hi_us);
        t->drag_lo_us = clamp(st->feel.drag_lo_ms * 1000, 0, t->drag_hi_us);
        t->vary_us = st->feel.loose_ms * 1000;
    }

    /* A chip strikes its notes together. Elsewhere a strum is over well before the next 16th. */
    const int32_t room = (int32_t)(6000000000ll / t->bpm_milli); /* 40 % of a 16th */
    t->strum_us = st->patch.engine == SC_ENGINE_CHIP ? 0 : st->feel.strum_ms * 1000;
    t->strum_us = clamp(t->strum_us, 0, room);
    t->strum_dir = st->feel.strum_dir;

    const int groove = st->feel.pattern - 1;
    if (st->role != SC_SEAT_DRUMS || groove < 0 || groove >= SC_BAND_DRUM_COUNT)
        return;
    const sc_band_drum_groove *g = &sc_band_drum_grooves[groove];
    t->human_pct = (uint8_t)((st->feel.loose_ms >= 8 ? 100 : st->feel.loose_ms * 100 / 8) *
                             engine / 100);
    t->accent_pct = st->feel.accent_depth > 100 ? 100 : st->feel.accent_depth;
    if (t->bpm_milli > 150000) { /* fast hands even out: 30 % less at 200 BPM */
        const int32_t less = clamp((t->bpm_milli - 150000) * 3 / 5000, 0, 30);
        t->accent_pct = (uint8_t)(t->accent_pct * (100 - less) / 100);
    }
    const int tier = sc_band_tier_of_busy(st->feel.busy);
    t->hat_grid = lane_grid(g, tier, SC_BAND_DV_HH_CLOSED);
    t->ride_grid = lane_grid(g, tier, SC_BAND_DV_RIDE);
    t->shaker_grid = lane_grid(g, tier, SC_BAND_DV_SHAKER);
    t->ghost_us = clamp(st->feel.ghost_ms * 1000, -most, most);
    t->hat_us = clamp(st->feel.hat_ms * 1000, -most, most);
    t->clave = (sc_band_drum_infos[groove].flags & SC_BAND_INFO_CLAVE) != 0 &&
               !sc_band_drum_voice_plays(g, tier, SC_BAND_DV_CLAVE);
    t->bell = (sc_band_drum_infos[groove].flags & SC_BAND_INFO_BELL) != 0;
}

/* ---- Variation ---------------------------------------------------------------- */

static int32_t knot(const sc_band_touch *t, int32_t k)
{
    return k == 0 ? 0 : sc_hash_spread(sc_note_hash(t->seed, t->seat, k, 0, STREAM_DRIFT), 1000);
}

int32_t sc_band_touch_drift(const sc_band_touch *t, int64_t tick)
{
    if (t->total <= 0)
        return 0;
    const int32_t at = (int32_t)(tick % t->total), k = at / KNOT, from = k * KNOT;
    const int32_t knots = (t->total + KNOT - 1) / KNOT;
    const int32_t len = t->total - from < KNOT ? t->total - from : KNOT;
    const int32_t a = knot(t, k), b = knot(t, (k + 1) % knots);
    return a + (b - a) * (at - from) / len;
}

static int32_t vary(const sc_band_touch *t, int limb, int64_t tick, int32_t peak)
{
    if (peak <= 0)
        return 0;
    const int64_t place = tick % BAR / SLOT;
    const int32_t slow = limb == SC_BAND_LIMB_KICK || limb == SC_BAND_LIMB_BASS ? 100 : t->slow_pct;
    const int32_t loose = peak * slow / 100;
    return sc_hash_spread(sc_note_hash(t->seed, t->seat, place, (uint8_t)limb, STREAM_HABIT),
                          (uint32_t)(peak * HABIT_PCT / 100)) +
           loose * DRIFT_PCT / 100 * sc_band_touch_drift(t, tick) / 1000 +
           sc_hash_spread(sc_note_hash(t->seed, t->seat, tick, (uint8_t)limb, STREAM_REST),
                          (uint32_t)(loose * REST_PCT / 100));
}

static int32_t inside(int limb, int32_t us, int32_t lean)
{
    const sc_band_limb_limits *l = &sc_band_limbs[limb];
    return clamp(us, lean < l->lo ? lean : l->lo, lean > l->hi ? lean : l->hi);
}

/* ---- Pitched seats --------------------------------------------------------------- */

/* Where the hand of the seat is at a tick: the first note of a chord struck there. */
static int32_t hand_us(const sc_band_touch *t, int64_t tick)
{
    tick %= t->total;
    if (tick == 0)
        return 0;
    if (t->drag_hi_us > 0) {
        const uint32_t h = sc_note_hash(t->seed, t->seat, tick / BAR, (uint8_t)t->limb, STREAM_DRAG);
        const int32_t bar = t->drag_lo_us + (int32_t)((uint64_t)h * (uint32_t)(t->drag_hi_us - t->drag_lo_us + 1) >> 32);
        return clamp(bar + vary(t, t->limb, tick, t->vary_us), 0, t->hi_us);
    }
    int32_t us = inside(t->limb, t->lean_us + vary(t, t->limb, tick, t->vary_us), t->lean_us);
    if (t->limb == SC_BAND_LIMB_BASS && tick % BAR == 0) {
        const int32_t most = SC_BAND_BASS_BAR_US;
        us = clamp(us, t->lean_us < -most ? t->lean_us : -most, t->lean_us > most ? t->lean_us : most);
    }
    return us;
}

void sc_band_touch_notes(const sc_band_touch *t, sc_note *notes, int count, uint32_t sample_rate)
{
    for (int i = 0; i < count; ++i) {
        sc_note *n = &notes[i];
        const int32_t hand = hand_us(t, n->tick);
        int32_t us = hand;
        if (t->strum_us > 0 && n->voice_count > 1 && n->tick % t->total != 0) {
            const int32_t left = t->hi_us - hand;
            const int32_t span = t->strum_us < left ? t->strum_us : left > 0 ? left : 0;
            const bool down = t->strum_dir == SC_STRUM_DOWN ||
                              (t->strum_dir == SC_STRUM_ALTERNATE && n->tick % SC_PPQ == 0);
            const int order = down ? n->voice_index : n->voice_count - 1 - n->voice_index;
            us += span * order / (n->voice_count - 1);
        }
        n->offset_frames = sc_band_us_frames(us, sample_rate);
        /* A note that is held to the next one lets go where the hand comes down again. */
        const int32_t over = us - hand_us(t, n->tick + n->length_ticks);
        if (over > 0 && n->length_ticks > SC_TICKS_PER_16) {
            int32_t cut = (int32_t)((int64_t)over * t->bpm_milli / 62500000) + 1;
            if (t->swung)
                cut *= 2; /* the late half of a swung pair is squeezed */
            n->length_ticks -= cut < n->length_ticks ? cut : n->length_ticks - 1;
        }
    }
}

/* ---- Drums -------------------------------------------------------------------------- */

static int limb_of(const sc_band_touch *t, const sc_note *n)
{
    switch (n->pitch) {
    case SC_BAND_DV_KICK:
    case SC_BAND_DV_CRASH:
        return SC_BAND_LIMB_KICK;
    case SC_BAND_DV_XSTICK:
        if (t->clave)
            return SC_BAND_LIMB_CLAVE;
        /* fall through */
    case SC_BAND_DV_SNARE:
    case SC_BAND_DV_CLAP:
        return n->accent == 0 ? SC_BAND_LIMB_GHOST : SC_BAND_LIMB_BACKBEAT;
    case SC_BAND_DV_HH_CLOSED:
    case SC_BAND_DV_HH_OPEN:
    case SC_BAND_DV_RIDE:
        return t->bell ? SC_BAND_LIMB_CLAVE : SC_BAND_LIMB_CYMBAL;
    case SC_BAND_DV_HH_PEDAL:
    case SC_BAND_DV_SHAKER:
    case SC_BAND_DV_TAMBOURINE:
        return SC_BAND_LIMB_CYMBAL;
    case SC_BAND_DV_CLAVE: /* the others play around these two */
    case SC_BAND_DV_COWBELL:
        return SC_BAND_LIMB_CLAVE;
    default:
        return SC_BAND_LIMB_TOM;
    }
}

static int32_t limb_us(const sc_band_touch *t, int limb, int64_t tick, int32_t lean)
{
    return inside(limb, lean + vary(t, limb, tick, sc_band_limbs[limb].vary * t->human_pct / 100),
                  lean);
}

static bool with_kick(const sc_note *notes, int count, int i)
{
    for (int k = i; k >= 0 && notes[k].tick == notes[i].tick; --k)
        if (notes[k].pitch == SC_BAND_DV_KICK)
            return true;
    for (int k = i; k < count && notes[k].tick == notes[i].tick; ++k)
        if (notes[k].pitch == SC_BAND_DV_KICK)
            return true;
    return false;
}

void sc_band_touch_drums(const sc_band_touch *t, const sc_band_drummer *d,
                         const sc_band_drum_edits *edits, bool fill, sc_note *notes, int count,
                         uint32_t sample_rate)
{
    for (int i = 0; i < count; ++i) {
        sc_note *n = &notes[i];
        n->offset_frames = 0;
        if (n->tick == 0)
            continue;
        const int limb = limb_of(t, n);
        int32_t lean = limb == SC_BAND_LIMB_BACKBEAT && n->tick % SC_PPQ == 0 ? t->lean_us
                     : limb == SC_BAND_LIMB_GHOST ? t->ghost_us
                     : limb == SC_BAND_LIMB_CYMBAL && n->pitch != SC_BAND_DV_HH_PEDAL ? t->hat_us : 0;
        if (lean != 0 && (fill || (n->flags & SC_NOTE_FILL) || sc_band_drums_in_fill(d, edits, n->tick)))
            lean = 0;
        int32_t us = limb_us(t, limb, n->tick, lean);
        if (limb == SC_BAND_LIMB_BACKBEAT && with_kick(notes, count, i)) {
            /* one stroke of two limbs: the kick keeps the time, the hand goes along */
            const int32_t kick = limb_us(t, SC_BAND_LIMB_KICK, n->tick, 0);
            us = clamp(us, kick - SC_BAND_UNISON_US, kick + SC_BAND_UNISON_US);
        }
        n->offset_frames = sc_band_us_frames(us, sample_rate);
    }
}

/* Percent of the written level. The beats come up as much as the rest goes down, so a groove
 * keeps its place in the mix. */
static int pulse(int64_t tick, uint8_t grid, bool ride)
{
    const int beat = (int)(tick / SC_PPQ % 4), at = (int)(tick % SC_PPQ);
    if (grid == 1)
        return beat & 1 ? 90 : 105;
    if (at == 0)
        return ride && grid == 3 && !(beat & 1) ? 98 : 112; /* a swung ride leans on 2 and 4 */
    if (grid == 3)
        return at == 2 * SC_PPQ / 3 ? 80 : 62;
    if (at == SC_PPQ / 2)
        return grid == 4 ? 90 : 80;
    return at == SC_PPQ / 4 ? 62 : 56;
}

void sc_band_touch_accents(const sc_band_touch *t, sc_note *notes, int count)
{
    for (int i = 0; i < count; ++i) {
        sc_note *n = &notes[i];
        const uint8_t grid = n->pitch == SC_BAND_DV_HH_CLOSED ? t->hat_grid
                           : n->pitch == SC_BAND_DV_RIDE ? t->ride_grid
                           : n->pitch == SC_BAND_DV_SHAKER ? t->shaker_grid : 0;
        if (n->accent != 1 || grid == 0 || (n->flags & SC_NOTE_FILL))
            continue;
        const int pct = 100 + (pulse(n->tick, grid, n->pitch == SC_BAND_DV_RIDE) - 100) *
                                  t->accent_pct / 100;
        const uint32_t v = (uint32_t)n->velocity * (uint32_t)pct / 100u;
        n->velocity = (uint16_t)(v > 65535u ? 65535u : v);
    }
}
