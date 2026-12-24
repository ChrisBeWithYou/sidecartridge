/* sidecartridge core: small explicit-state generator for plan-time draws.
 *
 * The caller seeds it when a plan is built, so the same seed always gives the same
 * plan. Per-note choices made during playback use the stateless hash in sc_rng.h. */
#ifndef SC_BAND_RNG_H
#define SC_BAND_RNG_H

#include <stdint.h>

typedef struct sc_band_rng { uint32_t state; } sc_band_rng;

static inline void sc_band_rng_seed(sc_band_rng *r, uint32_t seed) { r->state = seed; }

/* Next raw 32-bit value (mulberry32). Compare it with an integer threshold for a
 * probability p: `next < ceil(p * 2^32)`. */
static inline uint32_t sc_band_rng_next(sc_band_rng *r)
{
    uint32_t a = r->state += 0x6D2B79F5u;
    uint32_t t = (a ^ (a >> 15)) * (a | 1u);
    t = (t + (t ^ (t >> 7)) * (t | 61u)) ^ t;
    return t ^ (t >> 14);
}

#endif /* SC_BAND_RNG_H */
