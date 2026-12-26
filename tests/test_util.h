/* Minimal test helpers: no framework, just counters and a few engine shortcuts. */
#ifndef SC_TEST_UTIL_H
#define SC_TEST_UTIL_H

#include "sc/sc.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        ++g_checks;                                                              \
        if (!(cond)) {                                                           \
            ++g_failures;                                                        \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
        }                                                                        \
    } while (0)

#define CHECK_MSG(cond, ...)                                                     \
    do {                                                                         \
        ++g_checks;                                                              \
        if (!(cond)) {                                                           \
            ++g_failures;                                                        \
            fprintf(stderr, "%s:%d: CHECK failed: %s: ", __FILE__, __LINE__, #cond); \
            fprintf(stderr, __VA_ARGS__);                                        \
            fputc('\n', stderr);                                                 \
        }                                                                        \
    } while (0)

static inline int test_finish(const char *name)
{
    printf("%s: %d checks, %d failures\n", name, g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

/* For loops that play every style: under an emulator every fourth (tests/CMakeLists.txt). `at` moves on
 * from test to test, so that together they come to more of them. */
#ifndef TEST_STYLE_STEP
#define TEST_STYLE_STEP 1
#endif
#define FOR_PLAYED_STYLES(k, at) for (int k = (at) % TEST_STYLE_STEP; k < sc_style_count(); k += TEST_STYLE_STEP)

typedef struct test_engine {
    void      *mem;
    sc_engine *e;
    uint32_t   rate;
} test_engine;

static inline test_engine te_make(uint32_t rate, uint32_t max_block)
{
    test_engine t;
    sc_config cfg = { rate, max_block };
    size_t need = sc_engine_size(&cfg);
    t.mem = malloc(need);
    t.e = t.mem ? sc_engine_init(t.mem, need, &cfg) : NULL;
    t.rate = rate;
    if (!t.e) {
        fprintf(stderr, "engine init failed\n");
        exit(2);
    }
    return t;
}

static inline void te_free(test_engine *t)
{
    free(t->mem);
    t->mem = NULL;
    t->e = NULL;
}

static inline bool te_post_song(test_engine *t, const sc_song *s)
{
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_SONG;
    c.u.song = s;
    return sc_engine_post(t->e, &c);
}

static inline bool te_post(test_engine *t, uint8_t type)
{
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = type;
    return sc_engine_post(t->e, &c);
}

static inline bool te_post_note(test_engine *t, uint8_t type, uint8_t seat, uint8_t pitch,
                         uint16_t vel)
{
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = type;
    c.u.live.seat = seat;
    c.u.live.pitch = pitch;
    c.u.live.velocity = vel;
    return sc_engine_post(t->e, &c);
}

/* Renders `frames` stereo frames into a new buffer using the given block size. */
static inline float *te_render(test_engine *t, size_t frames, uint32_t block)
{
    float *buf = (float *)malloc(sizeof(float) * 2u * (frames ? frames : 1u));
    if (!buf) exit(2);
    size_t done = 0;
    while (done < frames) {
        uint32_t n = (uint32_t)(frames - done > block ? block : frames - done);
        sc_engine_render(t->e, buf + 2u * done, n);
        done += n;
    }
    return buf;
}

static inline float buf_peak(const float *b, size_t samples)
{
    float p = 0.0f;
    for (size_t i = 0; i < samples; ++i)
        if (fabsf(b[i]) > p) p = fabsf(b[i]);
    return p;
}

/* Of the mono sum. */
static inline float buf_peak_mono(const float *b, size_t frames)
{
    float p = 0.0f;
    for (size_t i = 0; i < frames; ++i)
        p = fmaxf(p, fabsf(0.5f * (b[2 * i] + b[2 * i + 1])));
    return p;
}

static inline bool buf_finite(const float *b, size_t samples)
{
    for (size_t i = 0; i < samples; ++i)
        if (!isfinite(b[i])) return false;
    return true;
}

#endif /* SC_TEST_UTIL_H */
