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

/* One engine for every seat, or a different one per seat; and the old chips once more in hardware mode, which
 * has an output stage per voice but no room, ensemble or filter. Neither is the dearer one by definition,
 * so both are measured. */
typedef enum {
    SC_BENCH_CHIP = 0, SC_BENCH_FM, SC_BENCH_WAVE, SC_BENCH_SID, SC_BENCH_QUAD,
    SC_BENCH_MIXED,
    SC_BENCH_CHIP_HW, SC_BENCH_FM_HW, SC_BENCH_SID_HW, SC_BENCH_QUAD_HW,
    SC_BENCH_VARIANTS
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

#endif /* SC_BENCH_H */
