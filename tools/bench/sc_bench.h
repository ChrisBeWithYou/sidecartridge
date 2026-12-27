/* The kitchen-sink benchmark: the heaviest band the engine can be asked to play, timed block by
 * block. Shared by the application (--bench, for a device) and by anything else that wants the
 * same numbers. Plain C on top of the public engine API; the caller brings the clock.
 *
 * RULE: every new seat, engine or effect is switched on in sc_bench_song(), at its most
 * expensive setting. A feature is only weighed against this benchmark, never against a light
 * song. */
#ifndef SC_BENCH_H
#define SC_BENCH_H

#include "sc/sc.h"

#include <stdio.h>

/* One engine for every seat, or a different one per seat; the old chips once more in hardware mode, which
 * has an output stage per voice but no room, ensemble or filter (neither is the dearer one by definition,
 * so both are measured); then the first ten with a chord held on them, a new one every beat
 * (SC_BENCH_HOLD + the band). */
typedef enum {
    SC_BENCH_CHIP = 0, SC_BENCH_FM, SC_BENCH_WAVE, SC_BENCH_SID, SC_BENCH_QUAD, SC_BENCH_SAMPLER,
    SC_BENCH_DISC, SC_BENCH_OPL, SC_BENCH_CART, SC_BENCH_MIXED,
    SC_BENCH_CHIP_HW, SC_BENCH_FM_HW, SC_BENCH_SID_HW, SC_BENCH_QUAD_HW, SC_BENCH_OPL_HW,
    SC_BENCH_HOLD,
    SC_BENCH_VARIANTS = SC_BENCH_HOLD + SC_BENCH_MIXED + 1
} sc_bench_variant;

typedef struct sc_bench_result {
    const char *name;
    uint32_t rate, block, blocks;
    double   budget_us;      /* one block of audio in microseconds */
    double   avg_us;         /* per block */
    double   p99_us;         /* 99 of 100 blocks took no longer than this */
    double   worst_us;
    uint32_t over;           /* blocks that took longer than the budget */
    uint32_t over_half;      /* longer than half of it: no room for anything else */
    uint16_t voices_max;     /* most voices sounding at once (the pool holds SC_MAX_VOICES) */
    uint16_t voices_stolen;
    uint8_t  seats;          /* seats playing */
    float    peak;
    size_t   engine_bytes;
} sc_bench_result;

/* All eight seats playing a full band at a fast tempo, every effect on every seat that takes it,
 * no voice caps. Compiled, ready to post. */
void sc_bench_song(sc_song *song, sc_bench_variant v);

/* Plays that song for `seconds` of audio in blocks of `block` frames and holds enough live notes
 * to keep the voice pool full. The first second is played but not counted. `mem` must hold
 * sc_engine_size() for (rate, block); `scratch` 2 * block floats; `times` at least
 * seconds * rate / block + 1 doubles. `now_us` is a monotonic clock in microseconds. False when
 * something does not fit. Not real-time code: call it from a plain thread. */
bool sc_bench_run(sc_bench_variant v, uint32_t rate, uint32_t block, double seconds,
                  void *mem, size_t mem_size, float *scratch, double *times, size_t times_cap,
                  double (*now_us)(void), sc_bench_result *out);

/* A band of another size, for how a cost grows: the first `seats` seats play, the loop has `bars` bars. */
typedef struct sc_bench_case {
    sc_bench_variant v;
    int      bars, seats;
    uint32_t take;     /* 0 = the first; another one is planned with variations and costs more */
} sc_bench_case;

/* The loop above without the sums. Blocks are the same in every call, so that a caller can take the
 * fastest of several runs, block by block, which leaves the machine's own interruptions out.
 * pressed[i] (may be NULL): a chord was pressed in block i. Fills in all of *out that needs no times.
 * Returns the number of blocks, 0 when something does not fit. */
uint32_t sc_bench_play(const sc_bench_case *k, uint32_t rate, uint32_t block, double seconds,
                       void *mem, size_t mem_size, float *scratch, double *times, uint8_t *pressed,
                       size_t times_cap, double (*now_us)(void), sc_bench_result *out);

/* What one block holds and where its time goes. */
#define SC_BENCH_PARTS 16
typedef struct sc_bench_block {
    float    own_us;             /* what the thread had of the processor; the rest others took. 0 = not known */
    float    us[SC_BENCH_PARTS]; /* sc_bench_part_name(); this and the numbers below only with `split` */
    uint32_t bar, beat, tick;    /* where the loop stands at the end of it */
    uint16_t starts, stolen;     /* voices started; those of them that took the voice of another note */
    uint16_t ends;               /* notes let go */
    uint16_t spans, voice_spans; /* pieces it was cut into, and voices rendered, once per piece */
    uint8_t  pressed, struck;    /* a chord was pressed; a live note let go and struck again */
    uint8_t  songs;              /* songs that came in */
} sc_bench_block;

const char *sc_bench_part_name(int part); /* NULL past the last */
const char *sc_bench_name(sc_bench_variant v);

/* sc_bench_play() with more to say about every block. own_us: the processor time of this thread, or NULL. It
 * is read outside what times[] measures. split: the clock is read between the parts of every span too, some
 * fifteen times each, so times[] is a little higher. blocks[] is as long as times[]. */
uint32_t sc_bench_look(const sc_bench_case *k, uint32_t rate, uint32_t block, double seconds, void *mem,
                       size_t mem_size, float *scratch, double *times, sc_bench_block *blocks,
                       bool split, size_t times_cap, double (*now_us)(void), double (*own_us)(void),
                       sc_bench_result *out);

/* Plays a band several times, plain and looked into, and prints the worst blocks of every run, then those that
 * are the worst with the machine's own interruptions taken out (each block by its fastest run), with what
 * is in them. False when there is no memory. */
bool sc_bench_detail(sc_bench_variant v, uint32_t rate, uint32_t block, double seconds,
                     double (*now_us)(void), double (*own_us)(void), FILE *to);

#endif /* SC_BENCH_H */
