/* sidecartridge core: the bare band, the breakdown below the sparse tier.
 *
 * Made by rule from the sparse tier, so no groove or figure needs a bare version:
 *   drums   the kicks that anchor the groove, one timekeeper thinned to its pulse, and one
 *           pickup before the loop starts over
 *   bass    the root of each chord, struck again on the anchors the sparse line plays too, held
 *   chords  each chord struck once and held (band_plan.c); a second chords seat and the arp rest
 *
 * Takes move the pickup and nothing else. Worked out once per song; per step only lookups. */
#ifndef SC_BAND_BARE_H
#define SC_BAND_BARE_H

#include "band_bass.h"
#include "band_drums.h"

typedef struct sc_band_bare_drums {
    uint64_t kick[2], time[2]; /* bit per 48th of a bar, for each bar of the groove */
    int32_t  pickup;           /* loop tick, or -1 */
    uint8_t  bars;             /* of the groove; 0 = no drummer */
    uint8_t  time_voice;       /* sc_band_drum_voice, SC_BAND_NONE without a timekeeper */
    uint8_t  pickup_voice;
    uint8_t  kick_pct, time_pct;
} sc_band_bare_drums;

/* The drummer's density must be the sparse one. */
void sc_band_bare_drums_build(sc_band_bare_drums *b, const sc_band_drummer *d);
/* Notes in [from, to), like sc_band_drums_notes(). */
int sc_band_bare_drums_notes(const sc_band_bare_drums *b, const sc_band_drummer *d, int64_t from,
                             int64_t to, sc_note *out, int max);

/* Replaces a sparse bass line with its bare one. `drums`: the anchors, NULL or without bars for a
 * band without a drummer, whose anchors are beats 1 and 3. Fewer notes than the sparse line has
 * where that is possible: down to one per chord. */
void sc_band_bare_bass(sc_band_bass_plan *line, const sc_band_timeline *tl,
                       const sc_harmony_frame *frames, const sc_band_bare_drums *drums);

#endif /* SC_BAND_BARE_H */
