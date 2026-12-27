/* sidecartridge core: takes, how a player varies a part from one take to the next.
 *
 * The band tables hold one bar or two of every pattern. A loop of two bars or more has a form
 * over them: A A' A T, again and again (two bars: A T), where A' answers A and T turns round to
 * the top. What makes the difference is a small move written for that pattern (a hit left out, a
 * pickup added, an octave or an approach in the bass, an open hat, a ghost note); the drummer
 * turns round with a fill of one beat, or with a pickup in a loop of two bars and in a groove
 * that keeps its flow. A take draws its moves once and keeps them, so bars of one letter are the
 * same. The home take, the seeds a new song has, plays A as written; any other take has a move
 * there too and turns some voicings over. Every take is a variation of the home take, so two
 * takes stay the same part.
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

/* The letter of a bar in a loop of `bars`. */
typedef enum { SC_BAND_FORM_A = 0, SC_BAND_FORM_ANSWER, SC_BAND_FORM_TURN } sc_band_form_part;
sc_band_form_part sc_band_form(int bar, int bars);
/* The first bar of the loop with the same letter. */
int sc_band_form_like(int bar, int bars);

/* Comp variants of a take: the home take's picks with the answer, the turnaround or both picked
 * again. Read them through sc_band_form_like(). With fewer than three variants it is
 * sc_band_comp_variants(). */
void sc_band_take_variants(uint8_t pattern, uint32_t seed, uint8_t seat, int32_t total_ticks,
                           uint8_t out[SC_MAX_LOOP_BARS]);

/* The rows of the chords and bass moves are sorted by pattern: a take finds those of its own by that. */
bool sc_band_moves_in_order(void);

/* The moves of one take, laid out by the form. */
void sc_band_take_comp(sc_band_comp_edits *out, uint8_t pattern, uint32_t seed, uint8_t seat,
                       const sc_band_timeline *tl);
void sc_band_take_drums(sc_band_drum_edits *out, const sc_band_drummer *d);

/* Applies the moves of a take to a pattern figure as sc_band_bass_plan_build() left it, before
 * the line is fitted to the chords. Approach notes come from the chord scale. The generated
 * lines are left alone: the counter-line varies enough by its own draws. */
void sc_band_take_bass(sc_band_bass_plan *plan, const sc_band_timeline *tl,
                       const sc_harmony_frame *frames, uint8_t figure, uint32_t seed);

/* sc_band_bass_plan_build() and sc_band_take_bass() of a pattern figure in one, for a timeline with one
 * chord all through (sc_band_timeline.same): bars that have the same moves are laid out once. like[bar]
 * is the first bar with the same notes, itself if there is none before it. */
void sc_band_take_bass_same(sc_band_bass_plan *plan, const sc_band_timeline *tl,
                            const sc_harmony_frame *frames, uint8_t figure, uint32_t seed,
                            uint8_t like[SC_MAX_LOOP_BARS]);

/* A walking take: `plan` is the home take's line, up to a third of its chords are walked as in
 * `again`, the line of this seed. Both are fitted to the chords already. */
void sc_band_take_walk(sc_band_bass_plan *plan, const sc_band_bass_plan *again,
                       const sc_band_timeline *tl, const sc_harmony_frame *frames, uint32_t seed);

/* Chord slots whose voicing this take turns over, bit per slot: one of every pair. */
uint32_t sc_band_take_turns(uint32_t seed, uint8_t seat, int slots);

/* Turns a voicing over: one voice moves an octave (the top down, the lowest up, or the second
 * from the top down; `first` picks which is tried first). The lowest `keep` notes stay. The
 * result stays in lo..hi, within a tenth above the kept notes or as wide as it was, and has no
 * interval under a minor third below G3. False, with nothing changed, if no turn fits. */
bool sc_band_turn_voicing(sc_band_voicing *v, int keep, int lo, int hi, uint32_t first);

#endif /* SC_BAND_TAKES_H */
