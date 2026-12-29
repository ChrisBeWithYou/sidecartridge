/* sidecartridge core: comp cells, the rhythm of the chords seat.
 *
 * A comp pattern from the band tables plus the chord timeline gives hits: when, how long,
 * how loud and which target of the voicing. Notes come from sc_band_comp_target().
 * Everything is a pure function of its arguments: integer only, no state, no allocation.
 *
 * Grid: a pattern starts on the chord's nominal slot start and again at every bar line
 * inside a held chord. A two-bar pattern takes its bar from the loop, so its second bar
 * plays under one-bar chords too. Pushed chords follow the bass player's rule: the grid
 * stays on the nominal slot, and a hit on its first step moves to the early start and is
 * held to where it would have ended. In a chord that starts between the beats a triplet pattern
 * plays its first step there and the others on the triplets of the bar (sc_band_on_triplet); one that
 * would come to the end of the chord is left out. */
#ifndef SC_BAND_COMP_H
#define SC_BAND_COMP_H

#include "band_tables.h"
#include "band_timeline.h"

typedef struct sc_band_comp_hit {
    int32_t tick;     /* loop tick, not swung */
    int32_t length;   /* a hit pushed across the seam reaches past the loop end */
    uint8_t slot;     /* chord slot */
    uint8_t target;   /* sc_band_target */
    uint8_t artic;    /* sc_band_artic */
    uint8_t vel_pct;  /* 20..100 */
    uint8_t accent;   /* 2 authored accent, 1 normal, 0 ghost */
} sc_band_comp_hit;

/* Steps of the pattern changed for one take (band_takes.h), per loop bar. All zero: none. */
#define SC_BAND_COMP_EDITS 3
typedef struct sc_band_comp_edit {
    uint8_t at;   /* 0 = unused, else grid step + 1 */
    uint8_t step; /* the step byte played there; 0 rests */
} sc_band_comp_edit;
typedef struct sc_band_comp_edits {
    sc_band_comp_edit bar[SC_MAX_LOOP_BARS][SC_BAND_COMP_EDITS];
} sc_band_comp_edits;

/* A step window can hold one grid hit and one early hit (patterns have at most four steps
 * a beat). */
#define SC_BAND_COMP_MAX_PER_STEP 2

/* Velocity in percent for step byte `step` at grid step `k`: the tier (accent, normal,
 * ghost for a chug) plus a metric bump for bar downbeats, beats and off-beats. */
int sc_band_comp_vel_pct(uint8_t step, int k, int div, int beats_per_bar);

/* Variant played in every bar of the loop, 0 for patterns without variants. Neighbouring
 * bars differ, also across the loop wrap (see sc_band_pick_bar for two variants). */
void sc_band_comp_variants(uint8_t pattern, uint32_t seed, uint8_t seat, int32_t total_ticks,
                           uint8_t out[SC_MAX_LOOP_BARS]);

/* Hits whose tick lies in [from, to), in time order. `min_length` is the shortest length
 * in ticks, still cut at the chord's end. Returns the count, at most `max`. */
int sc_band_comp_hits(const sc_band_timeline *tl, uint8_t pattern,
                      const uint8_t variant[SC_MAX_LOOP_BARS], int32_t min_length,
                      int64_t from, int64_t to, sc_band_comp_hit *out, int max);

/* The same with a take's edits (NULL: none). */
int sc_band_comp_hits_edited(const sc_band_timeline *tl, uint8_t pattern,
                             const uint8_t variant[SC_MAX_LOOP_BARS],
                             const sc_band_comp_edits *edits, int32_t min_length, int64_t from,
                             int64_t to, sc_band_comp_hit *out, int max);

/* True if a step of the pattern is a chord for the fast chip arpeggio (SC_BAND_T_ARP): its chords come
 * from one voice, also where the band holds or strikes one by itself. False for a pattern that is not there. */
bool sc_band_comp_arps(int pattern);

#endif /* SC_BAND_COMP_H */
