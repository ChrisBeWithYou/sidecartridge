/* sidecartridge core: the band as if it came off a record. See sc_vinyl.c. */
#ifndef SC_VINYL_H
#define SC_VINYL_H

#include "sc_medium.h"

#define SC_VINYL_RUMBLES 3
#define SC_VINYL_TICKS   512   /* frames of both tick shapes together, enough for 192 kHz */

typedef struct sc_vinyl {
    sc_medium    m;
    int32_t      turns;                    /* of the record per loop */
    int32_t      rumbles[SC_VINYL_RUMBLES]; /* turns of each part of the rumble */
    float        lp[3];                    /* the low-pass at this angle */
    float        angle;                    /* 0..1..0 once per turn */
    float        rumble, rumble_to;
    uint32_t     seed;
    float        low[SC_MEDIUM_LANES];     /* low cuts */
    sc_pole2     high[SC_MEDIUM_LANES];
    int32_t      dust_at[2];               /* where this cell reads the noise */
    int32_t      slot, shape_len[2];       /* frames: a slot, a tick of dust, a pop */
    float        shape[SC_VINYL_TICKS];
    float        rate;
    const float *noise;
} sc_vinyl;

void sc__vinyl_init(sc_vinyl *v, const float *noise, uint32_t sample_rate);
void sc__vinyl_clear(sc_vinyl *v);
void sc__vinyl_process(sc_vinyl *v, const sc_medium_job *job);
bool sc__vinyl_ringing(const sc_vinyl *v);

#endif /* SC_VINYL_H */
