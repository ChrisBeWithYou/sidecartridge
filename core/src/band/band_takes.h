/* sidecartridge core: takes, how a player varies a part from one take to the next.
 *
 * The band tables hold one performance of every pattern. The home take, the seeds a new song
 * has, plays them as written. Any other take seed changes some bars, each by a small move
 * written for that pattern (a hit left out, a pickup added, an octave or an approach in the
 * bass, an open hat, a ghost note), and turns some voicings over. Every take is a variation
 * of the home take, so two takes stay the same part.
 *
 * All choices are hashes of the take seed, drawn when the plan is built. Bounded work,
 * integer only, no allocation. The chords, their windows and the pushes never change, and
 * the first strike of a chord is never moved. */
#ifndef SC_BAND_TAKES_H
#define SC_BAND_TAKES_H

#include "band_bass.h"
#include "band_comp.h"
#include "band_drums.h"
#include "band_timeline.h"
#include "band_voicing.h"

/* Seat defaults are SC_BAND_HOME_SEED plus a role or a seat index (sc_song.c). */
#define SC_BAND_HOME_SEED 0x5eed0000u
static inline bool sc_band_is_home_take(uint32_t seed)
{
    return (seed ^ SC_BAND_HOME_SEED) < 256u;
}

/* Comp variants of a take: the home take's picks with one bar in four picked again. With four or more variants neighbouring bars still differ; with fewer than three it is
 * sc_band_comp_variants(). */
void sc_band_take_variants(uint8_t pattern, uint32_t seed, uint8_t seat, int32_t total_ticks,
                           uint8_t out[SC_MAX_LOOP_BARS]);

/* The moves of one take; empty for the home take. */
void sc_band_take_comp(sc_band_comp_edits *out, uint8_t pattern, uint32_t seed, uint8_t seat,
                       const sc_band_timeline *tl);
void sc_band_take_drums(sc_band_drum_edits *out, const sc_band_drummer *d);

/* Applies the moves of a take to a pattern figure as sc_band_bass_plan_build() left it, before
 * the line is fitted to the chords. Approach notes come from the chord scale. The generated
 * lines are left alone: the counter-line varies enough by its own draws. */
void sc_band_take_bass(sc_band_bass_plan *plan, const sc_band_timeline *tl,
                       const sc_harmony_frame *frames, uint8_t figure, uint32_t seed);

/* A walking take: `plan` is the home take's line, up to a third of its chords are walked as in
 * `again`, the line of this seed. Both are fitted to the chords already. */
void sc_band_take_walk(sc_band_bass_plan *plan, const sc_band_bass_plan *again,
                       const sc_band_timeline *tl, const sc_harmony_frame *frames, uint32_t seed);

/* Chord slots whose voicing this take turns over, bit per slot: one of every pair. */
uint16_t sc_band_take_turns(uint32_t seed, uint8_t seat, int slots);

/* Turns a voicing over: one voice moves an octave (the top down, the lowest up, or the second
 * from the top down; `first` picks which is tried first). The lowest `keep` notes stay. The
 * result stays in lo..hi, within a tenth above the kept notes or as wide as it was, and has no
 * interval under a minor third below G3. False, with nothing changed, if no turn fits. */
bool sc_band_turn_voicing(sc_band_voicing *v, int keep, int lo, int hi, uint32_t first);

#endif /* SC_BAND_TAKES_H */
