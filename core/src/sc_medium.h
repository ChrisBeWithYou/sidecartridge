/* sidecartridge core: what the two recording mediums, tape and record, have in common.
 * See sc_medium.c, sc_tape.c and sc_vinyl.c. */
#ifndef SC_MEDIUM_H
#define SC_MEDIUM_H

#include "sc/sc.h"

#define SC_MEDIUM_CELL  64      /* settings are worked out this often, on the grid of the loop */
#define SC_MEDIUM_SET   16      /* numbers an amount comes to, at most */
#define SC_NOISE_LEN    2048u

/* Lanes: the mix as middle and side, and for a stem the same two of what is written out. The first
 * is always there; the others are NULL when nobody hears them. */
enum { SC_LANE_MID = 0, SC_LANE_SIDE, SC_LANE_STEM, SC_LANE_STEM_SIDE, SC_MEDIUM_LANES };

/* What is wanted for a span, and the span. */
typedef struct sc_medium_job {
    float   *lane[SC_MEDIUM_LANES];  /* processed in place */
    int64_t  at;                     /* absolute frame of the first one */
    uint32_t len;
    int32_t  loop, anchor;           /* frames; frame of a loop start modulo the loop */
    uint32_t seed;                   /* of the noises: sc__medium_seed() */
    float    amount;                 /* 0 = off .. 1 */
    uint8_t  engine;
    uint8_t  turning;                /* the band plays: the medium makes its noise */
    uint8_t  stem_noise;             /* the stem carries the noise */
} sc_medium_job;

typedef struct sc_medium {
    float   from[SC_MEDIUM_SET], to[SC_MEDIUM_SET]; /* at both ends of the cell */
    float   goal[SC_MEDIUM_SET];     /* where they are going */
    int32_t ramp;                    /* cells until they are there */
    int32_t pos, at, len;            /* the cell: its start in the loop, where in it; len 0 = none */
    int32_t loop, anchor;
    float   wet, wet_to;             /* below 1 only while it is switched on or off */
    float   noise, noise_to;         /* 1 while it turns, then falls to 0 */
    float   noise_fall;              /* per frame */
    int32_t quiet, hold;             /* frames of true silence in; after `hold` nothing is left */
    float   amount;                  /* `goal` was made from these; amount -1 = from nothing */
    uint8_t engine;
    uint8_t on;
    uint8_t rest;                    /* holds nothing: the next settings apply at once */
} sc_medium;

/* The effect behind it. `fx` is its own state. */
typedef struct sc_medium_ops {
    /* The numbers for an amount; at 0 they must do next to nothing. */
    void (*make)(const void *fx, float amount, uint8_t engine, float set[SC_MEDIUM_SET]);
    void (*rest)(void *fx);                       /* forget everything */
    void (*loop)(void *fx, int32_t loop);         /* another loop length */
    /* A cell begins. `fresh`: nothing sounds, be where its start says; else go on from there. */
    void (*cell)(void *fx, const sc_medium *m, uint32_t seed, bool fresh);
    void (*cut)(void *fx, float x);               /* it ends early, at x of its length */
    bool (*home)(const void *fx);                 /* may it be faded out */
    /* n frames from m->at on with one set, in place; the caller mixes it with the dry signal. */
    void (*run)(void *fx, const sc_medium *m, const float set[SC_MEDIUM_SET], int32_t at,
                const sc_medium_job *job, float *const lane[SC_MEDIUM_LANES], int32_t n);
} sc_medium_ops;

void sc__medium_init(sc_medium *m, uint32_t sample_rate);
void sc__medium_process(sc_medium *m, const sc_medium_ops *ops, void *fx, const sc_medium_job *job);
/* Everything is to be forgotten now, or: nothing sounds, so the next settings may apply at once. */
void sc__medium_clear(sc_medium *m, const sc_medium_ops *ops, void *fx);
void sc__medium_idle(sc_medium *m);

/* The chip a medium is voiced by: the first chords seat's, as for the echo and the room; without one
 * that of the first seat that is not the drums. */
uint8_t sc__medium_engine(const sc_song *song);
/* The seat whose stem carries the noise: the first of `seats` that is heard; -1 = none. */
int sc__medium_noise_seat(const sc_song *song, uint8_t seats);

/* What the noises are drawn from: the song and its take, so a new take is another copy of the record. */
uint32_t sc__medium_seed(const sc_song *song);

/* Even white noise, -1..1. A cell reads it from a place picked by its position in the loop. */
void sc__noise_make(float table[SC_NOISE_LEN]);

/* Up from 0 to 1 and back over one turn, x in 0..1: (1 - cos) / 2. Exactly 0 at the start and never
 * below. And the cosine. Plain arithmetic: the same on every platform. */
float sc__rise_turn(float x);
static inline float sc__cos_turn(float x) { return 1.0f - 2.0f * sc__rise_turn(x); }
/* Where `turns` whole turns per loop are at `pos`. */
static inline float sc__turn_at(int32_t pos, int32_t turns, int32_t loop)
{
    return (float)((int64_t)pos * turns % loop) / (float)loop;
}
/* Whole turns per loop for a rate of about `hz`, at least `least`. */
int32_t sc__turns(float hz, int32_t loop, float rate, int32_t least);

/* A two-pole low-pass: its three numbers for a cutoff, and one frame of it. */
void sc__medium_lowpass(float hz, float rate, float damp, float c[3]);
typedef struct sc_pole2 { float s1, s2; } sc_pole2;
static inline float sc__pole2(sc_pole2 *z, float c1, float c2, float c3, float x, float *band)
{
    const float v3 = x - z->s2;
    const float v1 = c1 * z->s1 + c2 * v3;
    const float v2 = z->s2 + c2 * z->s1 + c3 * v3;
    z->s1 = 2.0f * v1 - z->s1;
    z->s2 = 2.0f * v2 - z->s2;
    *band = v1;
    return v2;
}

#endif /* SC_MEDIUM_H */
