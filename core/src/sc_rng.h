/* sidecartridge core: PCG32 random source (O'Neill, PCG-XSH-RR 64/32).
 * One per part, seeded from sc_song.seed, so every random choice in a take is fixed.
 */
#ifndef SC_RNG_H
#define SC_RNG_H

#include <stdint.h>

typedef struct sc_pcg32 {
    uint64_t state;
    uint64_t inc;
} sc_pcg32;

static inline uint32_t sc_pcg32_next(sc_pcg32 *r)
{
    uint64_t old = r->state;
    r->state = old * 6364136223846793005ULL + r->inc;
    uint32_t xorshifted = (uint32_t)(((old >> 18u) ^ old) >> 27u);
    uint32_t rot = (uint32_t)(old >> 59u);
    return (xorshifted >> rot) | (xorshifted << ((32u - rot) & 31u));
}

static inline void sc_pcg32_seed(sc_pcg32 *r, uint64_t seed, uint64_t stream)
{
    r->state = 0u;
    r->inc = (stream << 1u) | 1u;
    (void)sc_pcg32_next(r);
    r->state += seed;
    (void)sc_pcg32_next(r);
}

/* Uniform float in [0, 1). */
static inline float sc_pcg32_float(sc_pcg32 *r)
{
    return (float)(sc_pcg32_next(r) >> 8) * (1.0f / 16777216.0f);
}

#endif /* SC_RNG_H */
