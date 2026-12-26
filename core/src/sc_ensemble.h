/* sidecartridge core: the ensemble, a seat's own thickener. See sc_ensemble.c. */
#ifndef SC_ENSEMBLE_H
#define SC_ENSEMBLE_H

#include "sc/sc.h"

#define SC_ENS_TAPS     3
#define SC_ENS_BLOCK    256    /* most frames per call; equals SC_CHUNK */
#define SC_ENS_REACH_US 14500  /* no tap ever looks further back than this */

/* What a seat wants in this span. */
typedef struct sc_ens_want {
    uint8_t  voicing;          /* 0 = none */
    float    dry, wet;         /* gains: of the seat itself, and of each tap */
    int32_t  loop;             /* frames */
    int32_t  anchor;           /* 0..loop - 1: frame of a loop start, modulo the loop */
} sc_ens_want;

/* The taps and how they move. A pure function of the voicing, the loop and the sample rate. */
typedef struct sc_ens_head {
    int32_t loop, anchor;
    int32_t slow, fast;        /* whole cycles per loop */
    float   per_loop;          /* 1 / loop */
    float   delay[SC_ENS_TAPS], deep, shake; /* frames */
    uint8_t voicing;
} sc_ens_head;

typedef struct sc_ens {
    float      *line;          /* what the seat played; a ring */
    int32_t     pos;           /* where the next frame is written */
    int32_t     carry;         /* frames until the line holds only zeros; while off, not 0 = has
                                  to be emptied before use */
    int32_t     warm;          /* frames until the line reaches back far enough to be heard */
    int32_t     fade_left;     /* going over from `old` to `head` */
    float       dry, wet;      /* smoothed */
    uint8_t     on;            /* 0: the seat passes untouched and nothing is stored */
    uint8_t     fresh;         /* nothing sounds: the next settings are taken at once */
    sc_ens_head head, old;
} sc_ens;

typedef struct sc_ens_rack {
    sc_ens  seat[SC_MAX_SEATS];
    int32_t size;              /* frames per line, a power of two */
    int32_t reach;
    int32_t fade;              /* frames of a change of settings */
    float   sum[2][SC_ENS_BLOCK];
    float   apart[2][SC_ENS_BLOCK]; /* first tap less last */
} sc_ens_rack;

/* Floats of line memory for all seats at this sample rate. */
size_t sc__ens_floats(uint32_t sample_rate);
void   sc__ens_init(sc_ens_rack *r, float *mem, uint32_t sample_rate);
/* Every seat to rest. Constant time. */
void   sc__ens_clear(sc_ens_rack *r);
/* This seat holds no voice: what it is set to next applies at once, if its line is empty too. */
void   sc__ens_idle(sc_ens_rack *r, int seat);

/* The voicing a seat gets, 0 = none: never on bass and drums, whatever the song asks for. */
uint8_t sc__ens_voicing(const sc_seat *seat);
/* No ensemble, whatever the seat asks for. */
void   sc__ens_none(sc_ens_want *out);
/* `loop` frames long, a pass starting at the absolute frame `origin`. */
void   sc__ens_want(const sc_seat *seat, int64_t loop, int64_t origin, sc_ens_want *out);

/* Processes the next `len` frames of a seat in place, the first being the absolute frame `at`.
 * Call it for every span, silent ones too. `side` is the seat's side in a wide mix, on which the
 * taps are put apart, or NULL; `buf` gets the same either way. */
void   sc__ens_process(sc_ens_rack *r, int seat, const sc_ens_want *want, uint32_t sample_rate,
                       int64_t at, float *buf, float *side, uint32_t len);
/* True while a seat still has something in reach of its taps. */
bool   sc__ens_ringing(const sc_ens_rack *r);

#endif /* SC_ENSEMBLE_H */
