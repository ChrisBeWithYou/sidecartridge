/* sidecartridge core: a seat's filter and its chip's own dirt. See sc_tone.c. */
#ifndef SC_TONE_H
#define SC_TONE_H

#include "sc/sc.h"

#define SC_TONE_CELL  32   /* the filter moves in straight lines from one of these to the next */
#define SC_TONE_LANES 3    /* the seat, its side, what its drums send to the room */

/* What a seat wants in this span. */
typedef struct sc_tone_want {
    float   amount;        /* 0 = off, 1 = all the way */
    int32_t loop, anchor;  /* frames; frame of a loop start modulo the loop */
    int32_t cycles;        /* openings per loop, 0 = still */
    uint8_t engine, role;
} sc_tone_want;

typedef struct sc_tone_set { /* what an amount comes to */
    float c1, c2, c3;      /* the filter */
    float drive, even, gap; /* the shaper */
    float gain;
    float steps;           /* 8-bit: levels per unit */
    float soft;            /* one-pole after the steps, 1 = none; like `steps`, held for the cell */
} sc_tone_set;

typedef struct sc_tone_lane { float s1, s2, z; } sc_tone_lane;

typedef struct sc_tone {
    sc_tone_set  from, to;          /* at both ends of the cell */
    float        amount, amount_to;
    float        wet, wet_to;       /* 0..1: only between them while it is switched on or off */
    int32_t      at, len;           /* where in the cell; len 0 = none yet */
    int32_t      loop, anchor, cycles;
    int32_t      quiet;             /* frames of true silence in */
    uint8_t      on, fresh;         /* fresh: nothing sounds, take the next settings at once */
    uint8_t      engine, role;
    sc_tone_lane lane[SC_TONE_LANES];
} sc_tone;

typedef struct sc_tone_rack {
    sc_tone seat[SC_MAX_SEATS];
    int32_t hold;                   /* silence after which the filter holds nothing any more */
    float   step;                   /* of a glide */
    float   pi_over_rate, top_hz;
    float   smooth;                 /* one-pole behind the 8-bit steps */
} sc_tone_rack;

void sc__tone_init(sc_tone_rack *r, uint32_t sample_rate);
void sc__tone_clear(sc_tone_rack *r);
/* This seat holds no voice: the next settings apply at once if it is silent too. */
void sc__tone_idle(sc_tone_rack *r, int seat);

/* Of a seat with a pass of `loop` frames starting at the absolute frame `origin`. */
void sc__tone_want(const sc_song *song, int seat, int64_t loop, int64_t origin, sc_tone_want *out);
/* Lowest cutoff a role is ever given, and the cutoff of a setting `pos` frames into the loop. */
float sc__tone_floor(uint8_t role);
float sc__tone_cutoff(const sc_tone_rack *r, const sc_tone_want *w, int32_t pos);

/* The next `len` frames, in place, the first being the absolute frame `at`. lane[0] is the seat;
 * the others get the same treatment with a filter of their own, and may be NULL. Call it for
 * every span the seat is mixed in. */
void sc__tone_process(sc_tone_rack *r, int seat, const sc_tone_want *w, int64_t at,
                      float *const lane[SC_TONE_LANES], uint32_t len);

#endif /* SC_TONE_H */
