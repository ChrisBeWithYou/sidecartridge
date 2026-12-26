/* Audio output: SDL2 device, engine callback, test tone, timing measurement. */
#ifndef SC_AUDIO_H
#define SC_AUDIO_H

#include "app.h"
#include "hear_fx.h"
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
    hear_fx   *hear;               /* set before the device starts, or NULL */

    /* shared with the callback */
    SDL_atomic_t test_mode;
    SDL_atomic_t mute;          /* 1 = measure as normal but send zeros (quiet self-test) */
    SDL_atomic_t fade;          /* 0 none, 1 fading out, 2 silent */
    SDL_atomic_t cb_total_us, cb_count, cb_max_us, cb_worst_us, overruns, late;
    SDL_atomic_t peak_bits[2];

    /* Debug capture of what goes to the device (see audio_capture_start). */
    SDL_atomic_t cap_on, cap_pos; /* cap_pos in frames */
    float       *cap;
    uint32_t     cap_max;         /* frames */

    /* The engine's clock against clock_us(), written at the start of every callback: it is at frame
     * clock_off + us * rate (a double in two halves). clock_seq is odd while it is being written. */
    SDL_atomic_t clock_seq, clock_bits[2];
    SDL_atomic_t clock_early_us; /* most a callback came before its time since the last look */

    /* callback-private */
    uint64_t frames;
    double   clock_off;
    int      clock_known;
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

/* The frame the engine is at, at this time. Any thread; 0 before the first callback. */
int64_t  audio_frame_at(audio_state *a, uint64_t t_us);
/* The other way round. */
double   audio_time_of(audio_state *a, double frame);
/* The frame for a note played at this time: one buffer and a little later, so that it is always still to
 * come and the delay is always the same. */
uint64_t audio_note_frame(audio_state *a, uint64_t t_us);
#define AUDIO_AHEAD_US 2000 /* a little: callbacks do not come exactly on time */

/* Timing since the previous call. */
void audio_snapshot_take(audio_state *a, audio_snapshot *s);
/* Output peak per channel since the previous call, measured after the test tone. */
void audio_peaks_take(audio_state *a, float peak[2]);

/* Debug: keeps a copy of what the callback sends to the device, from now on, for at most
 * `seconds`. The callback only copies into memory taken here. Main thread only. */
void audio_capture_start(audio_state *a, unsigned seconds);
/* Stops the copy and gives what was kept: frames, and the stereo samples through *out (owned
 * by the audio state, good until the next start). 0 when nothing was being kept. */
uint32_t audio_capture_stop(audio_state *a, const float **out);

#endif /* SC_AUDIO_H */
