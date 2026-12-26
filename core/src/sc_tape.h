/* sidecartridge core: the band as if it came off a cassette. See sc_tape.c. */
#ifndef SC_TAPE_H
#define SC_TAPE_H

#include "sc_medium.h"

#define SC_TAPE_WAVERS 4

typedef struct sc_tape {
    sc_medium    m;
    float       *line[SC_MEDIUM_LANES];  /* what was recorded, in the caller's memory */
    uint32_t     mask, now;
    uint8_t      used[SC_MEDIUM_LANES];  /* the line holds this lane and nothing older */
    int32_t      turns[SC_TAPE_WAVERS];  /* per loop */
    float        d, d_to, d_max;         /* delay at both ends of the cell, frames */
    float        env, env_fall, last;
    float        bump[3];
    sc_pole2     low[SC_MEDIUM_LANES], hump[SC_MEDIUM_LANES];
    int32_t      hiss_at[2];             /* where this cell reads the noise */
    float        rate;
    const float *noise;
} sc_tape;

size_t sc__tape_floats(uint32_t sample_rate);
void   sc__tape_init(sc_tape *t, float *mem, const float *noise, uint32_t sample_rate);
void   sc__tape_clear(sc_tape *t);
void   sc__tape_process(sc_tape *t, const sc_medium_job *job);
bool   sc__tape_ringing(const sc_tape *t);

/* Delay in frames `pos` frames into a loop, for tests: 1 at the loop's start and never less. */
float  sc__tape_delay(const sc_tape *t, const float set[SC_MEDIUM_SET], int32_t pos, int32_t loop);

#endif /* SC_TAPE_H */
