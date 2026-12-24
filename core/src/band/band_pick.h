/* sidecartridge core: one pick per loop bar without repeats.
 *
 * Used for drum overlays and comp variants. Every pick is a stateless hash of the seed,
 * the seat and the bar, so any bar can be asked for on its own. */
#ifndef SC_BAND_PICK_H
#define SC_BAND_PICK_H

#include "sc_rng.h"

/* Uniform pick from 0..n-1 without the values a and b (-1: nothing to leave out).
 * n is larger than the number of values left out. */
static inline int sc_band_pick_except(uint32_t h, int n, int a, int b)
{
    int lo = a < b ? a : b, hi = a < b ? b : a;
    if (lo == hi)
        lo = -1;
    int left = n - (lo >= 0) - (hi >= 0);
    int k = (int)(((uint64_t)h * (uint32_t)left) >> 32);
    if (lo >= 0 && k >= lo) ++k;
    if (hi >= 0 && k >= hi) ++k;
    return k;
}

/* Even bars pick freely; an odd bar avoids both neighbours, so no pick depends on a chain
 * of earlier bars. In a loop with an odd bar count the last bar is even and meets bar 0
 * at the wrap: it avoids bar 0. */
static inline int sc_band_pick_even(uint32_t seed, uint8_t seat, uint8_t stream, int bar,
                                    int bars, int n)
{
    int first = -1;
    if (bar > 0 && bar == bars - 1)
        first = sc_band_pick_except(sc_note_hash(seed, seat, 0, 0, stream), n, -1, -1);
    return sc_band_pick_except(sc_note_hash(seed, seat, bar, 0, stream), n, first, -1);
}

/* Pick for `bar` of a loop of `bars`, 0..n-1. With three or more choices neighbouring
 * bars differ, the last and first bar of the loop included. With two they alternate, so
 * a loop with an odd bar count repeats once, at the wrap. */
static inline int sc_band_pick_bar(uint32_t seed, uint8_t seat, uint8_t stream, int bar,
                                   int bars, int n)
{
    if (n < 2 || bar < 0 || bar >= bars)
        return 0;
    if (n < 3)
        return (int)((seed + (uint32_t)bar) % (uint32_t)n);
    if (bar % 2 == 0)
        return sc_band_pick_even(seed, seat, stream, bar, bars, n);
    int next = bar + 1 < bars ? bar + 1 : 0;
    return sc_band_pick_except(sc_note_hash(seed, seat, bar, 0, stream), n,
                               sc_band_pick_even(seed, seat, stream, bar - 1, bars, n),
                               sc_band_pick_even(seed, seat, stream, next, bars, n));
}

#endif /* SC_BAND_PICK_H */
