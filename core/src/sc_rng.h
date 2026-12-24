/* sidecartridge core: stateless randomness.
 *
 * Every per-note random choice is a pure function of (take seed, seat, tick, voice
 * index, stream), so a loop repeat, a re-render and a replay from any point all draw
 * the same values. There is no generator state to seed or advance.
 */
#ifndef SC_RNG_H
#define SC_RNG_H

#include <stdint.h>

/* 64-bit finaliser (SplitMix64 mix): full avalanche, integer only. */
static inline uint64_t sc_mix64(uint64_t z)
{
    z ^= z >> 30;
    z *= 0xBF58476D1CE4E5B9ULL;
    z ^= z >> 27;
    z *= 0x94D049BB133111EBULL;
    z ^= z >> 31;
    return z;
}

/* Random 32-bit value for one note. `stream` separates independent choices made
 * for the same note (timing, velocity, ...). */
static inline uint32_t sc_note_hash(uint32_t take_seed, uint8_t seat, int64_t tick,
                                    uint8_t voice_index, uint8_t stream)
{
    uint64_t k = ((uint64_t)take_seed << 32) ^ ((uint64_t)seat << 24) ^
                 ((uint64_t)voice_index << 16) ^ ((uint64_t)stream << 8);
    uint64_t h = sc_mix64(k ^ 0x9E3779B97F4A7C15ULL);
    h = sc_mix64(h ^ (uint64_t)tick);
    return (uint32_t)(h >> 32);
}

/* Uniform integer in [-range, range], exact (no float). */
static inline int32_t sc_hash_spread(uint32_t h, uint32_t range)
{
    uint64_t span = 2ull * range + 1ull;
    return (int32_t)(((uint64_t)h * span) >> 32) - (int32_t)range;
}

/* Hash streams. */
enum { SC_STREAM_TIMING = 1, SC_STREAM_VELOCITY = 2 };

#endif /* SC_RNG_H */
