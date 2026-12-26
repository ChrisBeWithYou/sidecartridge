/* Audio output. The callback is the only caller of sc_engine_render. It never
 * allocates, locks or does I/O; everything it shares with the main thread is an
 * SDL atomic. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L /* unsetenv */
#endif
#include "audio.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define TONE_HZ   1000.0
#define TONE_AMP  0.25118864f /* -12 dBFS */
#define TWO_PI    6.283185307179586

static void copy_str(char *dst, size_t cap, const char *src)
{
    size_t n = src ? strlen(src) : 0;
    if (n >= cap) n = cap - 1;
    if (n) memcpy(dst, src, n);
    dst[n] = '\0';
}

static void atomic_max(SDL_atomic_t *a, int v)
{
    int cur = SDL_AtomicGet(a);
    while (v > cur && !SDL_AtomicCAS(a, cur, v))
        cur = SDL_AtomicGet(a);
}

/* Positive floats order the same way as their bit patterns. */
static int float_bits(float f)
{
    int i;
    memcpy(&i, &f, sizeof i);
    return i;
}

static float bits_float(int i)
{
    float f;
    memcpy(&f, &i, sizeof f);
    return f;
}

/* The clock follows the callbacks slowly, because single ones come a little early or late. */
static void clock_follow(audio_state *a, uint64_t now_us)
{
    const double rate = (double)a->have.freq / 1e6, off = (double)a->frames - (double)now_us * rate;
    const double by = a->clock_known ? off - a->clock_off : 0.0;
    int half[2];
    if (!a->clock_known || by > 3.0 * a->period_us * rate || by < -3.0 * a->period_us * rate)
        a->clock_off = off; /* the start, another device, or a gap */
    else
        a->clock_off += 0.05 * by;
    a->clock_known = 1;
    atomic_max(&a->clock_early_us, by > 0.0 && by < 3.0 * a->period_us * rate ? (int)(by / rate) : 0);
    memcpy(half, &a->clock_off, sizeof half);
    const int seq = SDL_AtomicGet(&a->clock_seq);
    SDL_AtomicSet(&a->clock_seq, seq + 1);
    SDL_AtomicSet(&a->clock_bits[0], half[0]);
    SDL_AtomicSet(&a->clock_bits[1], half[1]);
    SDL_AtomicSet(&a->clock_seq, seq + 2);
}

static int clock_read(audio_state *a, double *off)
{
    int half[2], seq;
    do {
        seq = SDL_AtomicGet(&a->clock_seq);
        half[0] = SDL_AtomicGet(&a->clock_bits[0]);
        half[1] = SDL_AtomicGet(&a->clock_bits[1]);
    } while ((seq & 1) || seq != SDL_AtomicGet(&a->clock_seq));
    memcpy(off, half, sizeof *off);
    return seq != 0;
}

int64_t audio_frame_at(audio_state *a, uint64_t t_us)
{
    double off;
    if (!clock_read(a, &off))
        return 0;
    const double f = off + (double)t_us * (double)a->have.freq / 1e6;
    return f > 1.0 ? (int64_t)(f + 0.5) : 1; /* 0 means now */
}

double audio_time_of(audio_state *a, double frame)
{
    double off;
    return clock_read(a, &off) ? (frame - off) * 1e6 / (double)a->have.freq : 0.0;
}

uint64_t audio_note_frame(audio_state *a, uint64_t t_us)
{
    const int64_t f = audio_frame_at(a, t_us + (uint64_t)a->period_us + AUDIO_AHEAD_US);
    return f > 0 ? (uint64_t)f : 0u;
}

static void SDLCALL audio_callback(void *userdata, Uint8 *stream, int len)
{
    audio_state *a = (audio_state *)userdata;
    Uint64 t0 = SDL_GetPerformanceCounter();
    float *out = (float *)(void *)stream;
    uint32_t frames = (uint32_t)len / (uint32_t)(sizeof(float) * SC_CHANNELS);

    if (clock_held()) { /* a script without a sound device: time stands still until it has caught up */
        memset(stream, 0, (size_t)len);
        a->last_start = 0;
        return;
    }
    clock_follow(a, clock_us());
    a->frames += frames;

    /* The engine always runs, so timing stays comparable across test modes. */
    for (uint32_t done = 0; done < frames;) {
        uint32_t n = frames - done;
        if (n > AUDIO_MAX_BLOCK) n = AUDIO_MAX_BLOCK;
        sc_engine_render(a->engine, out + (size_t)done * SC_CHANNELS, n);
        done += n;
    }

    if (a->hear) /* the effect hits, when the Print page plays them */
        hear_fx_mix(a->hear, out, frames, (uint32_t)a->have.freq);

    int mode = SDL_AtomicGet(&a->test_mode);
    if (mode == TEST_TONE) {
        double ph = a->phase, inc = a->phase_inc;
        for (uint32_t i = 0; i < frames; ++i) {
            float s = TONE_AMP * (float)sin(ph);
            out[2 * i] = s;
            out[2 * i + 1] = s;
            ph += inc;
            if (ph >= TWO_PI) ph -= TWO_PI;
        }
        a->phase = ph;
    } else if (mode == TEST_SILENCE) {
        memset(out, 0, (size_t)frames * SC_CHANNELS * sizeof(float));
    }

    float pl = 0.0f, pr = 0.0f;
    for (uint32_t i = 0; i < frames; ++i) {
        float l = fabsf(out[2 * i]), r = fabsf(out[2 * i + 1]);
        if (l > pl) pl = l;
        if (r > pr) pr = r;
    }
    atomic_max(&a->peak_bits[0], float_bits(pl));
    atomic_max(&a->peak_bits[1], float_bits(pr));

    if (SDL_AtomicGet(&a->cap_on)) {
        const uint32_t pos = (uint32_t)SDL_AtomicGet(&a->cap_pos);
        uint32_t n = a->cap_max - pos;
        if (n > frames) n = frames;
        memcpy(a->cap + (size_t)pos * SC_CHANNELS, out, (size_t)n * SC_CHANNELS * sizeof(float));
        SDL_AtomicSet(&a->cap_pos, (int)(pos + n));
    }

    /* Fade-out before close: linear ramp, then silence. */
    if (SDL_AtomicGet(&a->fade) != 0) {
        for (uint32_t i = 0; i < frames; ++i) {
            float g = a->fade_pos < a->fade_len
                          ? 1.0f - (float)a->fade_pos / (float)a->fade_len : 0.0f;
            out[2 * i] *= g;
            out[2 * i + 1] *= g;
            if (a->fade_pos < a->fade_len) ++a->fade_pos;
        }
        if (a->fade_pos >= a->fade_len)
            SDL_AtomicSet(&a->fade, 2);
    }
    if (SDL_AtomicGet(&a->mute))
        memset(out, 0, (size_t)frames * SC_CHANNELS * sizeof(float));

    Uint64 t1 = SDL_GetPerformanceCounter();
    int us = (int)((double)(t1 - t0) * a->perf_to_us);
    SDL_AtomicAdd(&a->cb_total_us, us);
    SDL_AtomicAdd(&a->cb_count, 1);
    atomic_max(&a->cb_max_us, us);
    atomic_max(&a->cb_worst_us, us);
    if ((double)us > a->period_us)
        SDL_AtomicAdd(&a->overruns, 1);
    if (a->last_start != 0) {
        double gap = (double)(t0 - a->last_start) * a->perf_to_us;
        if (gap > 2.0 * a->period_us)
            SDL_AtomicAdd(&a->late, 1);
    }
    a->last_start = t0;
    clock_rendered(frames);
}

/* SDL_InitSubSystem rather than SDL_AudioInit: older SDL2 releases refuse to open
 * a device unless the audio subsystem was started through SDL_Init*. A driver the
 * user asked for is passed the portable way, through SDL_AUDIODRIVER. */
static int init_driver(const char *driver)
{
    if (driver && *driver)
        SDL_setenv("SDL_AUDIODRIVER", driver, 1);
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "audio: cannot start driver '%s': %s\n",
                driver && *driver ? driver : "(default)", SDL_GetError());
        return -1;
    }
    return 0;
}

void audio_list(const char *driver)
{
    printf("audio drivers compiled into this SDL:");
    for (int i = 0; i < SDL_GetNumAudioDrivers(); ++i)
        printf(" %s", SDL_GetAudioDriver(i));
    printf("\n");
    if (init_driver(driver) != 0)
        return;
    printf("current audio driver: %s\n", SDL_GetCurrentAudioDriver());
    int n = SDL_GetNumAudioDevices(0);
    printf("output devices (%d):\n", n);
    for (int i = 0; i < n; ++i)
        printf("  %d: %s\n", i, SDL_GetAudioDeviceName(i, 0));
    if (n < 0)
        printf("  (this driver cannot list devices; only the default is available)\n");
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

static int ci_contains(const char *hay, const char *needle)
{
    size_t hn = strlen(hay), nn = strlen(needle);
    if (nn == 0 || nn > hn) return nn == 0;
    for (size_t i = 0; i + nn <= hn; ++i) {
        size_t k = 0;
        while (k < nn && tolower((unsigned char)hay[i + k]) == tolower((unsigned char)needle[k]))
            ++k;
        if (k == nn) return 1;
    }
    return 0;
}

/* Resolves the requested device to an SDL device name, or NULL for the default. */
static const char *resolve_device(const char *want)
{
    if (!want || !*want || !strcmp(want, "default"))
        return NULL;
    int n = SDL_GetNumAudioDevices(0);
    int all_digits = 1;
    for (const char *p = want; *p; ++p)
        if (!isdigit((unsigned char)*p)) all_digits = 0;
    if (all_digits) {
        int idx = atoi(want);
        if (idx >= 0 && idx < n)
            return SDL_GetAudioDeviceName(idx, 0);
        fprintf(stderr, "audio: no output device with index %d (have %d), using default\n", idx, n);
        return NULL;
    }
    for (int i = 0; i < n; ++i)
        if (!strcmp(SDL_GetAudioDeviceName(i, 0), want))
            return SDL_GetAudioDeviceName(i, 0);
    for (int i = 0; i < n; ++i)
        if (ci_contains(SDL_GetAudioDeviceName(i, 0), want))
            return SDL_GetAudioDeviceName(i, 0);
    fprintf(stderr, "audio: no output device matches '%s', using default\n", want);
    return NULL;
}

int audio_open(audio_state *a, const app_options *o)
{
    memset(a, 0, sizeof *a);
    a->perf_to_us = 1e6 / (double)SDL_GetPerformanceFrequency();

    /* The engine memory is sized for the largest config and allocated once,
     * before any device exists. */
    sc_config c48 = { 48000u, AUDIO_MAX_BLOCK }, c32 = { 32000u, AUDIO_MAX_BLOCK };
    size_t s48 = sc_engine_size(&c48), s32 = sc_engine_size(&c32);
    a->engine_mem_size = s48 > s32 ? s48 : s32;
    a->engine_mem = malloc(a->engine_mem_size);
    if (!a->engine_mem) {
        fprintf(stderr, "audio: out of memory for the engine (%zu bytes)\n", a->engine_mem_size);
        return -1;
    }

    if (init_driver(o->audio_driver) != 0)
        return -1;
    copy_str(a->driver, sizeof a->driver, SDL_GetCurrentAudioDriver());

    {
        int n = SDL_GetNumAudioDevices(0);
        printf("audio: driver %s lists %d output device(s)\n", a->driver, n);
        for (int i = 0; i < n; ++i)
            printf("audio:   %d: %s\n", i, SDL_GetAudioDeviceName(i, 0));
    }
    const char *dev_name = resolve_device(o->audio_device);
    char dev_copy[APP_NAME_MAX];
    copy_str(dev_copy, sizeof dev_copy, dev_name);

    SDL_AudioSpec want;
    SDL_zero(want);
    want.freq = o->sample_rate;
    want.format = AUDIO_F32SYS;
    want.channels = SC_CHANNELS;
    want.samples = (Uint16)o->buffer_frames;
    want.callback = audio_callback;
    want.userdata = a;

    /* First ask with a flexible rate to learn what the device prefers. If it is
     * not the rate we asked for, reopen with a fixed rate and let SDL convert. */
    a->dev = SDL_OpenAudioDevice(dev_name ? dev_copy : NULL, 0, &want, &a->have,
                                 SDL_AUDIO_ALLOW_FREQUENCY_CHANGE | SDL_AUDIO_ALLOW_SAMPLES_CHANGE);
    if (a->dev && a->have.freq != want.freq) {
        a->device_prefers_rate = a->have.freq;
        SDL_CloseAudioDevice(a->dev);
        a->dev = SDL_OpenAudioDevice(dev_name ? dev_copy : NULL, 0, &want, &a->have,
                                     SDL_AUDIO_ALLOW_SAMPLES_CHANGE);
    }
    if (!a->dev) {
        fprintf(stderr, "audio: cannot open output device '%s': %s\n",
                dev_name ? dev_copy : "(default)", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return -1;
    }
    copy_str(a->device_name, sizeof a->device_name, dev_name ? dev_copy : "(system default)");
    a->period_us = 1e6 * (double)a->have.samples / (double)a->have.freq;
    a->phase_inc = TWO_PI * TONE_HZ / (double)a->have.freq;
    a->fade_len = (uint32_t)a->have.freq / 50u; /* 20 ms */
    a->want_samples = o->buffer_frames;

    sc_config cfg = { (uint32_t)a->have.freq, AUDIO_MAX_BLOCK };
    a->engine = sc_engine_init(a->engine_mem, a->engine_mem_size, &cfg);
    if (!a->engine) {
        fprintf(stderr, "audio: engine init failed at %d Hz\n", a->have.freq);
        SDL_CloseAudioDevice(a->dev);
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        a->dev = 0;
        return -1;
    }

    printf("audio: driver %s, device %s\n", a->driver, a->device_name);
    printf("audio: requested %d Hz, %d frames; obtained %d Hz, %d ch, %d frames "
           "(%.2f ms per buffer)%s\n",
           want.freq, want.samples, a->have.freq, a->have.channels, a->have.samples,
           a->period_us / 1000.0, a->have.format == AUDIO_F32SYS ? "" : " [format converted]");
    if (a->device_prefers_rate)
        printf("audio: device offered %d Hz; SDL converts from %d Hz\n",
               a->device_prefers_rate, a->have.freq);
    printf("audio: engine memory %zu bytes, max block %u\n", a->engine_mem_size, AUDIO_MAX_BLOCK);
    return 0;
}

void audio_capture_start(audio_state *a, unsigned seconds)
{
    const uint32_t want = (uint32_t)a->have.freq * seconds;
    SDL_AtomicSet(&a->cap_on, 0);
    SDL_LockAudioDevice(a->dev); /* the callback is not in the middle of a copy */
    SDL_UnlockAudioDevice(a->dev);
    if (want > a->cap_max) {
        float *m = realloc(a->cap, (size_t)want * SC_CHANNELS * sizeof(float));
        if (!m) return;
        a->cap = m;
        a->cap_max = want;
    }
    SDL_AtomicSet(&a->cap_pos, 0);
    SDL_AtomicSet(&a->cap_on, 1);
}

uint32_t audio_capture_stop(audio_state *a, const float **out)
{
    if (!SDL_AtomicGet(&a->cap_on))
        return 0;
    SDL_AtomicSet(&a->cap_on, 0);
    SDL_LockAudioDevice(a->dev);
    SDL_UnlockAudioDevice(a->dev);
    *out = a->cap;
    return (uint32_t)SDL_AtomicGet(&a->cap_pos);
}

void audio_fade_out(audio_state *a)
{
    if (!a->dev) return;
    SDL_AtomicSet(&a->fade, 1);
    /* Wait for the ramp plus a couple of buffers, but never hang if the device stalls. */
    Uint32 limit = 40u + (Uint32)(3.0 * a->period_us / 1000.0);
    Uint32 start = SDL_GetTicks();
    while (SDL_AtomicGet(&a->fade) != 2 && SDL_GetTicks() - start < limit)
        SDL_Delay(2);
    SDL_Delay((Uint32)(2.0 * a->period_us / 1000.0) + 1u); /* let queued silence play */
}

/* An empty AUDIODEV would be taken as a device name, so it has to be removed. */
static void clear_audiodev(void)
{
#ifdef _WIN32
    _putenv("AUDIODEV=");
#else
    unsetenv("AUDIODEV");
#endif
}

/* On Linux, finds the ALSA card whose name starts the SDL device name and writes a
 * direct hardware address for it ("plughw:CARD=<id>,DEV=0"). SDL's own name for a card
 * can go through a software mixer that some handheld firmwares cannot provide. */
static int alsa_direct_name(const char *sdl_name, char *out, size_t cap)
{
#ifdef __linux__
    FILE *f = fopen("/proc/asound/cards", "r");
    if (!f) return 0;
    char line[256];
    int found = 0;
    while (!found && fgets(line, sizeof line, f)) {
        char *lb = strchr(line, '['), *rb = strchr(line, ']'), *dash = strstr(line, " - ");
        if (!lb || !rb || !dash || rb < lb) continue;
        char id[32];
        size_t n = (size_t)(rb - lb - 1);
        if (n >= sizeof id) n = sizeof id - 1;
        memcpy(id, lb + 1, n);
        id[n] = '\0';
        while (n && id[n - 1] == ' ') id[--n] = '\0';
        const char *card = dash + 3;
        size_t cn = strcspn(card, "\r\n");
        if (n && cn && !strncmp(sdl_name, card, cn)) {
            snprintf(out, cap, "plughw:CARD=%s,DEV=0", id);
            found = 1;
        }
    }
    fclose(f);
    return found;
#else
    (void)sdl_name; (void)out; (void)cap;
    return 0;
#endif
}

int audio_switch(audio_state *a, const char *name)
{
    if (!a->engine) return -1;
    char target[APP_NAME_MAX];
    copy_str(target, sizeof target, name);

    if (a->dev) {
        audio_fade_out(a);
        SDL_CloseAudioDevice(a->dev);
        a->dev = 0;
    }

    /* The engine keeps running at its own rate; SDL converts if the device differs. */
    SDL_AudioSpec want;
    SDL_zero(want);
    want.freq = a->have.freq;
    want.format = AUDIO_F32SYS;
    want.channels = SC_CHANNELS;
    want.samples = (Uint16)a->want_samples;
    want.callback = audio_callback;
    want.userdata = a;
    int rate = a->have.freq;

    SDL_AudioSpec have;
    SDL_zero(have);
    SDL_AudioDeviceID dev = 0;
    if (name && *name)
        dev = SDL_OpenAudioDevice(target, 0, &want, &have, SDL_AUDIO_ALLOW_SAMPLES_CHANGE);
    clear_audiodev();
    if (!dev && name && *name) {
        printf("audio: cannot open '%s' (%s)\n", target, SDL_GetError());
        /* Second try: the card's hardware address, through SDL's default-device path. */
        char direct[64];
        if (alsa_direct_name(target, direct, sizeof direct)) {
            SDL_setenv("AUDIODEV", direct, 1);
            dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, SDL_AUDIO_ALLOW_SAMPLES_CHANGE);
            if (dev) {
                printf("audio: opened '%s' directly as %s\n", target, direct);
            } else {
                printf("audio: direct open of %s failed (%s)\n", direct, SDL_GetError());
                clear_audiodev();
            }
        }
    }
    if (!dev) {
        if (name && *name)
            printf("audio: trying the system default\n");
        target[0] = '\0';
        dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, SDL_AUDIO_ALLOW_SAMPLES_CHANGE);
    }
    if (!dev) {
        printf("audio: no output device could be opened: %s\n", SDL_GetError());
        a->have.freq = rate;
        copy_str(a->device_name, sizeof a->device_name, "(none)");
        return -1;
    }
    a->dev = dev;
    a->have = have;
    a->have.freq = rate;
    copy_str(a->device_name, sizeof a->device_name, target[0] ? target : "(system default)");
    a->period_us = 1e6 * (double)a->have.samples / (double)a->have.freq;
    a->last_start = 0;
    a->fade_pos = 0;
    SDL_AtomicSet(&a->fade, 0);
    ++a->switches;
    printf("audio: switched to %s, %d Hz, %d frames (%.2f ms per buffer)\n", a->device_name,
           a->have.freq, a->have.samples, a->period_us / 1000.0);
    SDL_PauseAudioDevice(a->dev, 0);
    return 0;
}

void audio_close(audio_state *a)
{
    if (a->dev) {
        SDL_CloseAudioDevice(a->dev);
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        a->dev = 0;
    }
    a->engine = NULL;
    free(a->engine_mem);
    a->engine_mem = NULL;
}

void audio_snapshot_take(audio_state *a, audio_snapshot *s)
{
    uint32_t total = (uint32_t)SDL_AtomicGet(&a->cb_total_us);
    uint32_t count = (uint32_t)SDL_AtomicGet(&a->cb_count);
    uint32_t dt = total - a->snap_total_us, dc = count - a->snap_count;
    a->snap_total_us = total;
    a->snap_count = count;
    s->cb_avg_us = dc ? (double)dt / (double)dc : 0.0;
    s->cb_max_us = (double)SDL_AtomicSet(&a->cb_max_us, 0);
    s->cb_worst_us = (double)SDL_AtomicGet(&a->cb_worst_us);
    s->callbacks = count;
    s->overruns = (uint32_t)SDL_AtomicGet(&a->overruns);
    s->late = (uint32_t)SDL_AtomicGet(&a->late);
}

void audio_peaks_take(audio_state *a, float peak[2])
{
    peak[0] = bits_float(SDL_AtomicSet(&a->peak_bits[0], 0));
    peak[1] = bits_float(SDL_AtomicSet(&a->peak_bits[1], 0));
}
