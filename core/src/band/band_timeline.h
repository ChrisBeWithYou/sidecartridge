/* sidecartridge core: chord windows in ticks, the timeline every band seat reads.
 *
 * Built once per song from the chord lengths and pushes. Windows are sorted, touch
 * each other and cover the whole loop [0, total_ticks) exactly.
 *
 * Push rule (sc__chord_windows() in sc_song.c is the single source of it): a pushed
 * chord sounds early and the previous chord ends there. The push applied is the largest
 * of a quarter, an 8th and a 16th that is no longer than the stated push and leaves the
 * previous sounding slot at least a 16th of its length; if none fits there is no push.
 * The loop is circular: a push on the first chord takes the tail of the last
 * chord. That chord then appears twice, as window 0 (its body, from tick 0) and as an
 * extra last window (its early attack).
 *
 * Slots of length zero are skipped. Slots past SC_MAX_LOOP_BARS are dropped and the
 * slot crossing the limit is cut there. */
#ifndef SC_BAND_TIMELINE_H
#define SC_BAND_TIMELINE_H

#include "sc/sc.h"

#include <stdbool.h>

#define SC_BAND_MAX_WINDOWS (SC_MAX_CHORDS + 1)

enum {
    SC_BAND_WIN_PUSHED    = 1 << 0, /* start is earlier than slot_start */
    SC_BAND_WIN_CONTINUES = 1 << 1, /* window 0 when its attack is in the wrapped window */
    SC_BAND_WIN_WRAPPED   = 1 << 2  /* early attack of chord 0 at the end of the loop */
};

typedef struct sc_band_window {
    int32_t slot_start, slot_end; /* nominal; the wrapped window's slot begins at
                                     total_ticks, i.e. in the next pass */
    int32_t start, end;           /* sounding, within [0, total_ticks] */
    uint8_t slot;                 /* index into sc_song.chords and frames */
    uint8_t flags;                /* SC_BAND_WIN_* */
} sc_band_window;

typedef struct sc_band_timeline {
    int32_t total_ticks;          /* one silent bar for an empty song (count 0) */
    int32_t count;
    bool    same;                 /* the same chord in every bar, a window a bar, no pushes: a held one
                                     (sc_band_plan_build_same). A bar that starts as an earlier one did
                                     then comes to the same, and is copied from it */
    sc_band_window win[SC_BAND_MAX_WINDOWS];
} sc_band_timeline;

void sc_band_timeline_build(sc_band_timeline *tl, const sc_song *song);

/* Window sounding at this loop tick, or -1 outside the loop. */
int sc_band_window_at(const sc_band_timeline *tl, int64_t tick);

/* The triplet of the bar nearest to a tick, the later one of two as near. A triplet part counts its
 * steps from where the chord starts, on the 16ths; when that is between the beats, its steps after the
 * first go here, so they fall in with the rest of the band. A tick on a triplet stays. */
static inline int32_t sc_band_on_triplet(int32_t tick)
{
    const int32_t third = SC_PPQ / 3;
    return (tick + third / 2) / third * third;
}

#endif /* SC_BAND_TIMELINE_H */
