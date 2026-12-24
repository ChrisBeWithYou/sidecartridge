/* Audio output: SDL2 device, engine callback, test tone, timing measurement. */
#ifndef SC_AUDIO_H
#define SC_AUDIO_H

#include "app.h"
#include "sc/sc.h"

#include <SDL.h>

typedef enum { TEST_OFF = 0, TEST_TONE, TEST_SILENCE, TEST_MODE_COUNT } test_mode;

/* Largest block handed to sc_engine_render. Bigger SDL callbacks are split. */
#define AUDIO_MAX_BLOCK 1024u

typedef struct audio_snapshot {
    double   cb_avg_us;        /* since the previous snapshot */
    double   cb_max_us;        /* worst since the previous snapshot */
    double   cb_worst_us;      /* worst since start */
    uint32_t callbacks;        /* total */
    uint32_t overruns;         /* callbacks that took longer than one buffer period */
    uint32_t late;             /* gaps between callbacks longer than two periods */
} audio_snapshot;

typedef struct audio_state {
    SDL_AudioDeviceID dev;
    SDL_AudioSpec     have;
    char      driver[64];
    char      device_name[APP_NAME_MAX];
    int       device_prefers_rate; /* rate the device offered when it differed, else 0 */
    double    period_us;           /* one callback buffer in microseconds */
    int       want_samples;        /* buffer size asked for, reused when switching */
    int       switches;            /* output changes since start */

    void     *engine_mem;
    size_t    engine_mem_size;
    sc_engine *engine;

    /* shared with the callback */
    SDL_atomic_t test_mode;
    SDL_atomic_t mute;          /* 1 = measure as normal but send zeros (quiet self-test) */
    SDL_atomic_t fade;          /* 0 none, 1 fading out, 2 silent */
    SDL_atomic_t cb_total_us, cb_count, cb_max_us, cb_worst_us, overruns, late;
    SDL_atomic_t peak_bits[2];

    /* callback-private */
    Uint64 last_start;
    double phase, phase_inc;
    uint32_t fade_pos, fade_len;
    double perf_to_us;

    /* control-thread bookkeeping for snapshots */
    uint32_t snap_total_us, snap_count;
} audio_state;

/* Prints drivers and output devices to stdout. Audio must not be initialised. */
void audio_list(const char *driver);

/* Allocates the engine, then opens the device paused (the caller posts the first
 * song and unpauses it). Returns 0 on success. */
int  audio_open(audio_state *a, const app_options *o);
void audio_close(audio_state *a);
/* Moves the output to another device (NULL = system default) without restarting the
 * engine. Fades out first. Falls back to the default device if the named one cannot
 * be opened. Returns 0 when some device is playing afterwards. Main thread only. */
int  audio_switch(audio_state *a, const char *name);
/* Ramps the output to silence over about 20 ms and waits for it, so closing the
 * device never ends with a hard cut. */
void audio_fade_out(audio_state *a);

/* Timing since the previous call. */
void audio_snapshot_take(audio_state *a, audio_snapshot *s);
/* Output peak per channel since the previous call, measured after the test tone. */
void audio_peaks_take(audio_state *a, float peak[2]);

#endif /* SC_AUDIO_H */
