/* Informational: how fast the demo renders, and the cost of one chip voice. */
#include "test_util.h"

#include <time.h>
#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
#include <intrin.h>
#define HAVE_TSC 1
static unsigned long long tsc(void) { return __rdtsc(); }
#elif (defined(__x86_64__) || defined(__i386__)) && (defined(__GNUC__) || defined(__clang__))
#include <x86intrin.h>
#define HAVE_TSC 1
static unsigned long long tsc(void) { return __rdtsc(); }
#else
#define HAVE_TSC 0
static unsigned long long tsc(void) { return 0; }
#endif

int main(void)
{
    const uint32_t rate = 48000u, block = 256u;
    const double seconds = 60.0;
    const size_t frames = (size_t)(seconds * rate);

    test_engine t = te_make(rate, block);
    sc_song s;
    sc_song_demo(&s);
    te_post_song(&t, &s);
    te_post(&t, SC_CMD_PLAY);
    float *buf = (float *)malloc(sizeof(float) * 2u * block);

    clock_t c0 = clock();
    for (size_t done = 0; done < frames; done += block)
        sc_engine_render(t.e, buf, block);
    double el = (double)(clock() - c0) / CLOCKS_PER_SEC;
    if (el <= 0.0) el = 1e-6;
    printf("demo song: %.0f s of audio in %.3f s CPU = %.0fx real time\n", seconds, el,
           seconds / el);
    te_free(&t);

    /* 16 sustained pulse voices, then 0 voices, to isolate per-voice cost. */
    const int nv = 16;
    const size_t vframes = 10u * rate;
    double cost[2];
    unsigned long long cyc[2];
    for (int pass = 0; pass < 2; ++pass) {
        test_engine v = te_make(rate, block);
        sc_song p;
        sc_song_demo(&p);
        for (int k = 0; k < SC_MAX_SEATS; ++k) {
            p.seats[k].patch.macros[SC_MACRO_SHAPE] = 0.0f;
            p.seats[k].muted = 0;
            p.seats[k].level = 0.03f;
        }
        p.seats[0].patch.macros[SC_MACRO_MOTION] = 1.0f;
        te_post_song(&v, &p);
        if (pass == 0)
            for (int k = 0; k < nv; ++k)
                te_post_note(&v, SC_CMD_NOTE_ON, 0, (uint8_t)(48 + k), 50000);
        clock_t a = clock();
        unsigned long long ta = tsc();
        for (size_t done = 0; done < vframes; done += block)
            sc_engine_render(v.e, buf, block);
        cyc[pass] = tsc() - ta;
        cost[pass] = (double)(clock() - a) / CLOCKS_PER_SEC;
        te_free(&v);
    }
    double per_voice_ns = (cost[0] - cost[1]) * 1e9 / ((double)vframes * nv);
    printf("chip pulse voice with vibrato: %.1f ns per sample per voice\n", per_voice_ns);
    if (HAVE_TSC) {
        double cpsv = (double)(cyc[0] - cyc[1]) / ((double)vframes * nv);
        double base = (double)cyc[1] / (double)vframes;
        printf("  %.1f reference cycles per sample per voice; %.1f cycles per sample of "
               "fixed mix overhead\n", cpsv, base);
    }
    free(buf);
    return test_finish("test_throughput");
}
