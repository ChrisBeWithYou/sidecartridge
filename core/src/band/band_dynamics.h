/* sidecartridge core: dynamics, how hard a pitched seat strikes each note.
 *
 * The tables say what is an accent, what is a ghost note and what is neither: three strengths. A player
 * has many more, and they are not random. The strength of a note is what is written, times
 *
 *   place   where it falls in the bar, by the seat's manner (sc_accent_shape), chords and bass apart.
 *           A written accent is never taken back, a ghost note is one: well under the rest
 *   change  the first notes of a new chord come up, one that arrives early most of all, and so does
 *           what leads into the next chord
 *   phrase  over four bars, with a smaller one over two inside it, up into the turnaround
 *   voice   in a chord the top note sings, the lowest carries it and those between stay under them
 *   hand    a habit, the same in every bar, and a little of its own for every note (hashes)
 *
 * and brought back to the loudness the part would have had flat (`make_up`, worked out once with the
 * plan), so the levels of the band and the density tiers keep their meaning.
 *
 * For chords, second part, section and bass. The drummer has strengths of his own. A seat with
 * accent_shape 0 is played as written. Touches velocity only, reads ticks as written (not swung yet).
 * Pure functions, integer only. */
#ifndef SC_BAND_DYNAMICS_H
#define SC_BAND_DYNAMICS_H

#include "band_bass.h"
#include "band_timeline.h"
#include "band_tables.h"
#include "sc/sc.h"

typedef struct sc_band_dynamics {
    uint32_t seed;
    int32_t  total;       /* loop ticks */
    uint32_t changes;     /* slots whose chord is another than the one before; the first of the loop always */
    uint16_t make_up;     /* per mille */
    uint16_t voice[SC_MAX_CHORD_NOTES + 1][3]; /* per mille: lowest, between, top, by notes in the chord */
    uint8_t  shape;       /* sc_accent_shape, SC_ACCENT_FLAT: off */
    uint8_t  depth;       /* percent */
    uint8_t  seat;
    uint8_t  held;        /* a part of held chords: the place in the bar says nothing */
    uint8_t  bass;
} sc_band_dynamics;

/* For a chords, arp, section or bass seat with a pattern. Then one of those below, for the make-up. */
void sc_band_dynamics_build(sc_band_dynamics *d, const sc_song *song, const sc_band_timeline *tl, int seat);
void sc_band_dynamics_comp(sc_band_dynamics *d, uint8_t pattern, uint8_t vel_pct);
void sc_band_dynamics_bass(sc_band_dynamics *d, uint8_t figure, uint8_t vel_pct);
void sc_band_dynamics_line(sc_band_dynamics *d, const sc_band_bass_plan *line, uint8_t vel_pct); /* a bare one */
void sc_band_dynamics_held(sc_band_dynamics *d);

/* Whether the seat has any: then sc_band_dynamics_apply() sets the velocities for good, in the place of
 * sc_feel_dynamics(), which leaves them alone (sc_feel_lengths()). */
static inline bool sc_band_dynamics_on(const sc_band_dynamics *d) { return d->shape != SC_ACCENT_FLAT; }
void sc_band_dynamics_apply(const sc_band_dynamics *d, const sc_band_timeline *tl, sc_note *notes, int count);

/* The phrase at a loop tick, percent times ten. For tests. */
int sc_band_dynamics_phrase(const sc_band_dynamics *d, int64_t tick);

#endif /* SC_BAND_DYNAMICS_H */
