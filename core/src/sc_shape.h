/* sidecartridge core: PUMP and SWELL, a seat's level as a shape over the loop. See sc_shape.c. */
#ifndef SC_SHAPE_H
#define SC_SHAPE_H

#include "sc/sc.h"

#define SC_SHAPE_KICKS   512                  /* a kick on every 16th of the longest loop */
#define SC_SHAPE_WINDOWS (SC_MAX_CHORDS + 1)  /* chords, a pushed first one twice */

/* What a seat's shape depends on. Compared as bytes: zero it first. */
typedef struct sc_shape_want {
    float    depth;                        /* of the pump, 0..1 */
    uint8_t  from, to, beats, turn, curve; /* the swell, as in sc_seat; from and to 0: none */
    uint8_t  held;                         /* 0, or the id of the held chord it goes by */
    uint8_t  runs;                         /* the loop runs. If not, the level is on its way back to full */
    uint8_t  slot;
    uint32_t serial;                       /* the song */
    int32_t  anchor;                       /* where its loop begins */
} sc_shape_want;

typedef struct sc_shape_state {
    sc_shape_want is;
    float   last;      /* gain of the last frame */
    float   miss;      /* how far the old shape was from the new one where it took over */
    int64_t miss_at;
    int32_t miss_len;
    int32_t quiet;     /* frames without a sound so far, up to `still`: then a new shape starts as it is */
} sc_shape_state;

typedef struct sc_shape_rack {
    sc_shape_state seat[SC_MAX_SEATS];
    uint32_t rate;
    int32_t  still;
    /* The song's places in frames from the loop start, worked out when a song that needs them comes in. */
    uint32_t serial;
    uint8_t  slot, built;
    int32_t  loop, release;
    int32_t  kicks, windows, bars;
    int32_t  kick[SC_SHAPE_KICKS];
    int32_t  start[SC_SHAPE_WINDOWS], end[SC_SHAPE_WINDOWS]; /* start may be before 0, end past the loop */
    int32_t  bar[SC_MAX_LOOP_BARS + 1];
} sc_shape_rack;

void sc__shape_init(sc_shape_rack *r, uint32_t rate);
void sc__shape_clear(sc_shape_rack *r);           /* to rest; the song may be another one */

/* The settings of a seat in `song`; `runs` as above, the rest of the want is the caller's. */
void sc__shape_want(const sc_song *song, int seat, bool runs, sc_shape_want *out);

/* Works out the song's places if they are not. */
void sc__shape_song(sc_shape_rack *r, const sc_song *song, uint32_t serial, uint8_t slot);

/* The gain of `len` frames from absolute frame `at` on, at most SC_CHUNK, into `gain`. False: it is
 * 1 for all of them and nothing was written. Call it for every seat and span, heard or not.
 * `in`: the seat's sound in them, before its shape. */
bool sc__shape_gain(sc_shape_rack *r, const sc_song *song, int seat, const sc_shape_want *w, const float *in,
                    int64_t at, float *gain, uint32_t len);

#endif /* SC_SHAPE_H */
