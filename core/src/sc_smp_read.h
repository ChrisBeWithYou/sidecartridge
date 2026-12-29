/* sidecartridge core: reads the bundled recordings (samples/, tools/samplegen/FORMAT.md), a sample at a
 * time. The sampling engines play through it: sc_sampler.c, sc_disc.c and sc_cart.c. A loop comes out the same on
 * every pass, by a rule of the format. */
#ifndef SC_SMP_READ_H
#define SC_SMP_READ_H

#include "samples/sc_smp_bank.h"

#include <stddef.h>
#include <stdint.h>

_Static_assert((-1 >> 1) == -1, "the interpolation rounds down, also below zero");

typedef struct smp_reader {
    const sc_smp_zone *z;
    uint32_t block;             /* the next one to unpack */
    int32_t  h1, h2;            /* the unpacker's last two samples */
    int32_t  w[4];              /* the samples around the position: one behind it and two ahead */
    int16_t  out[SC_SMP_BLOCK_SAMPLES]; /* the block that is being read */
    uint8_t  at;                /* in it */
    uint8_t  over;              /* samples of nothing read past the end of a one-shot */
    uint8_t  looped;            /* the loop has been entered */
} smp_reader;

/* ---- Unpacking (tools/samplegen/FORMAT.md, sections 3 to 5) ---------------------------- */

static inline void smp_unpack(smp_reader *r)
{
    static const int32_t filters[4][2] = { { 0, 0 }, { 60, 0 }, { 122, -60 }, { 115, -52 } };
    const uint8_t *b = r->z->data + (size_t)r->block * SC_SMP_BLOCK_BYTES;
    const int32_t scale = (int32_t)1 << (b[0] >> 4);
    const int32_t fa = filters[(b[0] >> 2) & 3][0], fb = filters[(b[0] >> 2) & 3][1];
    int32_t h1 = r->h1, h2 = r->h2;
    for (int i = 0; i < SC_SMP_BLOCK_SAMPLES; ++i) {
        int32_t n = (i & 1) ? (b[1 + i / 2] & 15) : (b[1 + i / 2] >> 4);
        n = (n ^ 8) - 8; /* 8 to 15 are below zero */
        int32_t s = ((fa * h1 + fb * h2) >> 6) + n * scale;
        s = s > 32767 ? 32767 : s < -32768 ? -32768 : s;
        r->out[i] = (int16_t)s;
        h2 = h1;
        h1 = s;
    }
    r->h1 = h1;
    r->h2 = h2;
    r->at = 0;
    if (++r->block == r->z->blocks && r->z->loop_block != SC_SMP_NO_LOOP)
        r->block = r->z->loop_block; /* its first block does not look back */
}

static inline int32_t smp_next(smp_reader *r)
{
    if (r->at == SC_SMP_BLOCK_SAMPLES) {
        if (r->block == r->z->blocks) { /* past the end of a one-shot */
            r->over = (uint8_t)(r->over < 4 ? r->over + 1 : 4);
            return 0;
        }
        if (r->block == r->z->loop_block)
            r->looped = 1;
        smp_unpack(r);
    }
    return r->out[r->at++];
}

static inline void smp_open(smp_reader *r, const sc_smp_zone *z)
{
    r->z = z;
    r->at = SC_SMP_BLOCK_SAMPLES;
    for (int i = 1; i < 4; ++i)
        r->w[i] = smp_next(r);
}

/* The step `semis` keys away, exact enough to stay in tune with every other engine. */
static inline double smp_ratio(int semis)
{
    static const double semitone[12] = {
        1.0, 1.0594630943592953, 1.122462048309373, 1.189207115002721,
        1.2599210498948732, 1.3348398541700344, 1.4142135623730951, 1.4983070768766815,
        1.5874010519681994, 1.681792830507429, 1.7817974362806785, 1.8877486253633868
    };
    int octave = 0;
    while (semis < 0) { semis += 12; --octave; }
    while (semis > 11) { semis -= 12; ++octave; }
    double r = semitone[semis];
    for (; octave > 0; --octave) r *= 2.0;
    for (; octave < 0; ++octave) r *= 0.5;
    return r;
}

#endif /* SC_SMP_READ_H */
