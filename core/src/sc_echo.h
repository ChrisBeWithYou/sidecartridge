/* sidecartridge core: the band's one shared echo. See sc_echo.c. */
#ifndef SC_ECHO_H
#define SC_ECHO_H

#include "sc/sc.h"

#define SC_ECHO_MAX_REPEATS 5
#define SC_ECHO_MAX_HALF    8    /* taps on each side of the low-pass */
#define SC_ECHO_SPAN_S      4u   /* repeats * delay is never longer than this */
#define SC_ECHO_BLOCK       256  /* most frames per call; equals SC_CHUNK */

/* What one bank of lines is set to. */
typedef struct sc_echo_cfg {
    int32_t delay;                       /* frames; 0 = not set up */
    uint8_t repeats;
    uint8_t half;                        /* taps used on each side */
    uint8_t engine;                      /* whose voicing it is */
    uint8_t hard;                        /* the one repeat of hardware mode: line 0 holds what was
                                            sent, line 1 the same times where it is to come from */
    float   level;                       /* gain of the first repeat */
    float   feedback;                    /* gain from each repeat to the next */
    float   tap[SC_ECHO_MAX_HALF + 1];   /* low-pass, centre first; sums to 1 */
} sc_echo_cfg;

/* One set of lines: line k holds the k-th repeat (0 = what was sent in). */
typedef struct sc_echo_bank {
    float      *mem;
    sc_echo_cfg cfg;
    int32_t     len;       /* frames per line */
    int32_t     pos;       /* where the next frame is written */
    int32_t     age;       /* frames written since the lines were empty, stops at len: older
                              ones read as zero, so emptying the lines costs nothing */
    int32_t     carry;     /* frames until the lines hold only zeros; 0 = empty */
    int32_t     ring;      /* frames until they hold nothing that can be heard */
    int32_t     fade_len;  /* 0, or fading out before it is reused */
    int32_t     fade_left;
    float       fit;       /* gain of a hard bank's place: 1, or on its way there after another width */
} sc_echo_bank;

typedef struct sc_echo {
    sc_echo_bank bank[2];
    uint8_t      cur;                    /* the bank being fed; the other one rings out after
                                            a change, or carries the stem of a print */
    float        in[2][SC_ECHO_BLOCK];   /* sent by the seats: the mix, the stem */
    float        in_side[2][SC_ECHO_BLOCK]; /* for a hard bank: each seat's part times its place, as
                                            it adds to the side */
    float        wet[2][SC_ECHO_BLOCK];  /* the repeats of this span */
    float        side[2][SC_ECHO_BLOCK]; /* their places: left less right, halved (sc_stereo.h) */
    float        hard[2][SC_ECHO_BLOCK]; /* the same of a hard bank, to go around the low cut */
    uint8_t      hard_out;               /* hard[] holds something */
    float        full;                   /* what the places in the lines were multiplied by
                                            (sc__hardware_full) */
    float        step;                   /* of a glide, per frame */
    float        window[SC_ECHO_BLOCK + 2 * SC_ECHO_MAX_HALF];
} sc_echo;

/* Floats of line memory for both banks at this sample rate. */
size_t  sc__echo_floats(uint32_t sample_rate);
void    sc__echo_init(sc_echo *ec, float *mem, uint32_t sample_rate, float step);
/* The low-pass of a repeat, centre first; returns the taps on each side. The room uses it too. */
int32_t sc__echo_lowpass(float tap[SC_ECHO_MAX_HALF + 1], float cutoff_hz, uint32_t sample_rate);
/* Empties every line at once. Constant time. */
void    sc__echo_clear(sc_echo *ec);

/* What the song asks for; false (out untouched) if no seat in `seats` can be heard in it. */
bool    sc__echo_config(const sc_song *song, uint8_t seats, uint32_t sample_rate,
                        sc_echo_cfg *out);
/* Longest time a note can still be heard in the echo after it ended. */
int64_t sc__echo_span(const sc_echo_cfg *cfg);

/* The song's width may be another one now. Refits what the lines of a hard bank hold to it and returns
 * what the places still to be written have to be multiplied by: 1 = same width. */
float   sc__echo_refit(sc_echo *ec, const sc_song *song);

/* For every span, in this order: refit, sync, read, (the mix fills in[], and in_side[] if sc__echo_hard()),
 * write. `stem`: the second bank runs beside the first, fed from in[1]. */
void    sc__echo_sync(sc_echo *ec, const sc_song *song, uint32_t sample_rate, bool stem);
/* The bank being fed is one of hardware mode. */
static inline bool sc__echo_hard(const sc_echo *ec) { return ec->bank[ec->cur].cfg.hard != 0; }
/* Fills wet[], and side[] and maybe hard[] if `wide`; false if there is nothing to add. */
bool    sc__echo_read(sc_echo *ec, uint32_t len, bool stem, bool wide);
void    sc__echo_write(sc_echo *ec, uint32_t len, bool fed, bool stem);
/* Frames until a span has to end for the echo's sake, INT64_MAX = none. */
int64_t sc__echo_next(const sc_echo *ec);
bool    sc__echo_ringing(const sc_echo *ec);

#endif /* SC_ECHO_H */
