/* What holding chords costs, on the benchmark's bands: every engine with and without, then how the block of
 * a press grows with the loop and the band. Every number is of the fastest of RUNS runs block by block, so
 * the machine's own interruptions are out of it. Made for a desktop; the application's --bench has the same
 * bands for a device. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L /* clock_gettime */
#endif
#include "sc_bench.h"

#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <time.h>
#endif

#define RATE    48000u
#define BLOCK   256u
#define RUNS    7
#define SECONDS 20.0
#define CAP     4000

static void *g_mem;
static size_t g_size;

static double now_us(void)
{
#ifdef _WIN32
    LARGE_INTEGER t, f;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart * 1.0e6 / (double)f.QuadPart;
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1.0e6 + (double)t.tv_nsec * 1.0e-3;
#endif
}

static int by_size(const void *a, const void *b)
{
    const double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

typedef struct cost {
    double avg, worst;          /* all blocks */
    double press, press_worst;  /* blocks with a press: middle one and worst */
    double rest;                /* the middle one of the others */
    double budget;
} cost;

static int measure(const sc_bench_case *k, cost *c)
{
    static double best[CAP], t[CAP], in[CAP], out[CAP];
    static uint8_t pressed[CAP];
    static float x[2 * BLOCK];
    sc_bench_result r;
    uint32_t n = 0, a = 0, b = 0;
    for (int run = 0; run < RUNS; ++run) {
        n = sc_bench_play(k, RATE, BLOCK, SECONDS, g_mem, g_size, x, t, pressed, CAP, now_us, &r);
        if (n == 0)
            return 0;
        for (uint32_t i = 0; i < n; ++i)
            if (run == 0 || t[i] < best[i]) best[i] = t[i];
    }
    c->avg = c->worst = c->press = c->press_worst = 0.0;
    c->budget = r.budget_us;
    for (uint32_t i = 0; i < n; ++i) {
        c->avg += best[i] / n;
        if (best[i] > c->worst) c->worst = best[i];
        if (pressed[i]) in[a++] = best[i];
        else out[b++] = best[i];
    }
    qsort(in, a, sizeof in[0], by_size);
    qsort(out, b, sizeof out[0], by_size);
    c->rest = b ? out[b / 2] : 0.0;
    if (a) {
        c->press = in[a / 2];
        c->press_worst = in[a - 1];
    }
    return 1;
}

static void line(const char *what, const cost *c)
{
    printf("%-22s avg %6.1f us %5.2f%%  worst %6.1f us %5.2f%%", what, c->avg, 100.0 * c->avg / c->budget, c->worst,
           100.0 * c->worst / c->budget);
    if (c->press > 0.0)
        printf("  | press block %6.1f, worst %6.1f, others %6.1f: a press adds %5.1f us", c->press, c->press_worst,
               c->rest, c->press - c->rest);
    printf("\n");
    fflush(stdout);
}

int main(void)
{
    const sc_config cfg = { RATE, BLOCK };
    static const char *const band[SC_BENCH_MIXED + 1] = { "8-bit", "FM", "wavetable", "6581", "4-bit wave", "16-bit sampler", "32-bit disc", "2-op FM", "64-bit cart", "mixed" };
    char what[64];
    cost c;
    g_size = sc_engine_size(&cfg);
    g_mem = malloc(g_size);
    if (!g_mem)
        return 1;
    printf("a new chord every beat, landing at once; percent of a block of %u frames\n", BLOCK);
    for (int v = 0; v < 2 * (SC_BENCH_MIXED + 1); ++v) {
        const int w = v / 2 + (v % 2 ? SC_BENCH_HOLD : 0);
        const sc_bench_case k = { (sc_bench_variant)w, SC_MAX_CHORDS, SC_MAX_SEATS, 0 };
        if (!measure(&k, &c))
            return 1;
        snprintf(what, sizeof what, "%s%s", band[v / 2], v % 2 ? ", holding" : "");
        line(what, &c);
    }
    printf("mixed band, holding, by size\n");
    for (uint32_t take = 0; take < 2; ++take)
        for (int bars = 4; bars <= SC_MAX_CHORDS; bars *= 2)
            for (int seats = 2; seats <= SC_MAX_SEATS; seats += 2) {
                const sc_bench_case k = { (sc_bench_variant)(SC_BENCH_HOLD + SC_BENCH_MIXED), bars, seats, take };
                if (!measure(&k, &c))
                    return 1;
                snprintf(what, sizeof what, "take %u %2d bars %d seats", (unsigned)take, bars, seats);
                line(what, &c);
            }
    free(g_mem);
    return 0;
}
