/* Informational: how fast the demo renders, the cost of one voice of each engine, and
 * the cost of the band on the audio thread. */
#include "test_util.h"
#include "sc_internal.h"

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

/* Cost of the band on the audio thread: the plan, built when a song is adopted, and the
 * notes of one 16th step. Every seat plays: two chords seats, two bass lines, two pads, a
 * drummer; a chord in each of 32 bars. The demo with a style is the usual case. */
static void band_cost(void)
{
    static sc_band_plan plan;
    for (int full = 0; full < 2; ++full) {
        sc_song s;
        sc_song_demo(&s);
        sc_song_apply_style(&s, 4, 0, 1, false);
        if (full) {
            s.chord_count = SC_MAX_CHORDS;
            for (int i = 0; i < SC_MAX_CHORDS; ++i) {
                s.chords[i] = s.chords[i % 4];
                s.chords[i].length_16ths = 16;
                s.chords[i].push = SC_PUSH_8TH;
            }
            s.seats[2] = s.seats[SC_SEAT_CHORDS];
            s.seats[3] = s.seats[SC_SEAT_BASS];
            s.seats[3].take_seed ^= 1u;
            for (int p = 4; p < 6; ++p) {
                s.seats[p].enabled = 1;
                s.seats[p].feel.pattern = 1;
            }
            for (int p = 0; p < SC_MAX_SEATS; ++p)
                s.seats[p].richness = 4;
            sc_song_compile(&s);
        }
        const int builds = 5000;
        clock_t a = clock();
        for (int i = 0; i < builds; ++i)
            sc_band_plan_build(&plan, &s);
        double build_us = (double)(clock() - a) / CLOCKS_PER_SEC * 1e6 / builds;

        sc_note notes[24];
        long steps = 0, count = 0;
        int most = 0;
        a = clock();
        for (int rep = 0; rep < (full ? 200 : 1600); ++rep)
            for (int64_t t = 0; t < plan.tl.total_ticks; t += SC_TICKS_PER_16, ++steps) {
                int n = 0;
                for (int p = 0; p < SC_MAX_SEATS; ++p)
                    if (s.seats[p].enabled && plan.seat[p].play != SC_BAND_PLAY_PLACEHOLDER)
                        n += sc_band_seat_notes(&plan, &s, p, t, t + SC_TICKS_PER_16, 48000u,
                                                notes, 24);
                count += n;
                if (n > most) most = n;
            }
        double step_us = (double)(clock() - a) / CLOCKS_PER_SEC * 1e6 / (double)steps;
        printf("band, %s: plan build %.1f us, one step %.3f us (%.1f notes, at most %d)\n",
               full ? "every seat, 32 bars" : "one style, 4 bars", build_us, step_us,
               (double)count / (double)steps, most);
        CHECK(count > 0);
    }
    printf("band plan: %u bytes of %u in the engine\n", (unsigned)sizeof(sc_band_plan),
           (unsigned)sizeof(sc_engine));
}

/* 32 held voices of one role on each engine, less the same render without notes. A full pool
 * is the worst case. */
static void voice_cost(void)
{
    static const char *const role_name[SC_SEAT_DRUMS] = { "chords", "bass", "arp", "lead",
                                                          "section" };
    const uint32_t rate = 48000u, block = 256u;
    const size_t frames = 5u * rate;
    float *buf = (float *)malloc(sizeof(float) * 2u * block);
    if (!buf) exit(2);
    printf("%d voices, ns (reference cycles) per sample per voice:\n", SC_MAX_VOICES);
    for (uint8_t role = 0; role < SC_SEAT_DRUMS; ++role) {
        double ns[SC_ENGINE_COUNT], cyc[SC_ENGINE_COUNT];
        for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
            double best_ns[2] = { 1e30, 1e30 }, best_cyc[2] = { 1e30, 1e30 };
            for (int run = 0; run < 6; ++run) { /* best of three each, with and without */
                const int with = run & 1;
                test_engine v = te_make(rate, block);
                sc_song s;
                sc_song_demo(&s);
                sc_seat_default(&s.seats[0], role);
                s.seats[0].level = 0.03f;
                s.seats[0].patch.macros[SC_MACRO_SHAPE] = 0.0f;
                s.seats[0].patch.macros[SC_MACRO_MOTION] = 1.0f;
                sc_song_set_engine(&s, engine);
                if ((engine == SC_ENGINE_SAMPLER || engine == SC_ENGINE_CART) && role == SC_SEAT_ARP) /* its own is over too soon to be timed */
                    s.seats[0].patch.voice = SC_VOICE_VIBES;
                te_post_song(&v, &s);
                for (int k = 0; with && k < SC_MAX_VOICES; ++k)
                    te_post_note(&v, SC_CMD_NOTE_ON, 0, (uint8_t)(40 + k), 50000);
                sc_engine_render(v.e, buf, block);
                clock_t a = clock();
                unsigned long long ta = tsc();
                for (size_t done = 0; done < frames; done += block)
                    sc_engine_render(v.e, buf, block);
                double c = (double)(tsc() - ta), t = (double)(clock() - a) / CLOCKS_PER_SEC * 1e9;
                if (t < best_ns[with]) best_ns[with] = t;
                if (c < best_cyc[with]) best_cyc[with] = c;
                sc_stats st;
                sc_engine_stats(v.e, &st);
                CHECK(st.voices_active == (with ? SC_MAX_VOICES : 0));
                te_free(&v);
            }
            ns[engine] = (best_ns[1] - best_ns[0]) / ((double)frames * SC_MAX_VOICES);
            cyc[engine] = (best_cyc[1] - best_cyc[0]) / ((double)frames * SC_MAX_VOICES);
        }
        printf("  %-8s", role_name[role]);
        for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine)
            printf("  %s %5.1f (%5.1f)", sc_engine_label(engine), ns[engine], cyc[engine]);
        printf("  to 8-BIT %.1f, %.1f, %.1f, %.1f, %.1f, %.1f, %.1f, %.1f\n", ns[SC_ENGINE_FM] / ns[SC_ENGINE_CHIP],
               ns[SC_ENGINE_WAVE] / ns[SC_ENGINE_CHIP], ns[SC_ENGINE_SID] / ns[SC_ENGINE_CHIP],
               ns[SC_ENGINE_QUAD] / ns[SC_ENGINE_CHIP], ns[SC_ENGINE_SAMPLER] / ns[SC_ENGINE_CHIP],
               ns[SC_ENGINE_DISC] / ns[SC_ENGINE_CHIP], ns[SC_ENGINE_OPL] / ns[SC_ENGINE_CHIP],
               ns[SC_ENGINE_CART] / ns[SC_ENGINE_CHIP]);
    }
    free(buf);
}

/* What one press costs the block it lands in: a fill is worked out on the spot. */
static void fill_cost(void)
{
    test_engine t = te_make(48000u, 256u);
    sc_song s;
    sc_song_demo(&s);
    sc_song_apply_style(&s, 5, 0, 2, false);
    te_post_song(&t, &s);
    te_post(&t, SC_CMD_PLAY);
    free(te_render(&t, 4800, 256)); /* 100 ms into a bar */
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_FILL;
    c.u.fill.energy = 2;
    const int presses = 20000;
    clock_t a = clock();
    for (int i = 0; i < presses; ++i)
        sc__live_command(t.e, &c);
    printf("fill press: %.2f us, %d hits; performance state %u bytes\n",
           (double)(clock() - a) / CLOCKS_PER_SEC * 1e6 / presses, t.e->live.count,
           (unsigned)sizeof(sc_live));
    CHECK(t.e->live.count > 0);
    te_free(&t);
}

/* The shared echo: a band that sends to it, less the same band dry, per engine's voicing. The
 * stem of a print runs a second bank beside it. */
static void echo_cost(void)
{
    const uint32_t rate = 48000u, block = 256u;
    const size_t frames = 20u * rate;
    float *buf = (float *)malloc(sizeof(float) * 2u * block);
    if (!buf) exit(2);
    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        double best_ns[2] = { 1e30, 1e30 }, best_cyc[2] = { 1e30, 1e30 };
        for (int run = 0; run < 10; ++run) {
            const int with = run & 1;
            test_engine v = te_make(rate, block);
            sc_song s;
            sc_song_demo(&s);
            sc_song_set_engine(&s, engine);
            if (with)
                s.seats[SC_SEAT_CHORDS].echo = s.seats[SC_SEAT_ARP].echo = 40;
            te_post_song(&v, &s);
            te_post(&v, SC_CMD_PLAY);
            clock_t a = clock();
            unsigned long long ta = tsc();
            for (size_t done = 0; done < frames; done += block)
                sc_engine_render(v.e, buf, block);
            const double c = (double)(tsc() - ta);
            const double t = (double)(clock() - a) / CLOCKS_PER_SEC * 1e9;
            if (t < best_ns[with]) best_ns[with] = t;
            if (c < best_cyc[with]) best_cyc[with] = c;
            CHECK(sc__echo_ringing(&v.e->echo) == (with != 0));
            te_free(&v);
        }
        printf("echo, %s: %.1f ns, %.1f reference cycles per sample (the band dry: %.1f)\n",
               sc_engine_label(engine), (best_ns[1] - best_ns[0]) / (double)frames,
               (best_cyc[1] - best_cyc[0]) / (double)frames, best_cyc[0] / (double)frames);
    }
    printf("echo lines: %u bytes at %u Hz\n", (unsigned)(sc__echo_floats(rate) * sizeof(float)), rate);
    free(buf);
}

/* The ensemble on one held note, less the same note without; per seat that has it. */
static void ensemble_cost(void)
{
    const uint32_t rate = 48000u, block = 256u;
    const size_t frames = 20u * rate;
    float *buf = (float *)malloc(sizeof(float) * 2u * block);
    if (!buf) exit(2);
    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        double best_ns[2] = { 1e30, 1e30 }, best_cyc[2] = { 1e30, 1e30 };
        for (int run = 0; run < 10; ++run) {
            const int with = run & 1;
            test_engine v = te_make(rate, block);
            sc_song s;
            sc_song_demo(&s);
            sc_song_set_engine(&s, engine);
            sc_seat *st = &s.seats[SC_SEAT_SECTION];
            st->enabled = 1;
            st->muted = 0;
            st->level = 0.1f;
            st->patch.macros[SC_MACRO_SHAPE] = 0.0f;
            st->patch.ensemble = with ? 60 : 0;
            te_post_song(&v, &s);
            te_post_note(&v, SC_CMD_NOTE_ON, SC_SEAT_SECTION, 60, 50000);
            clock_t a = clock();
            unsigned long long ta = tsc();
            for (size_t done = 0; done < frames; done += block)
                sc_engine_render(v.e, buf, block);
            const double c = (double)(tsc() - ta);
            const double t = (double)(clock() - a) / CLOCKS_PER_SEC * 1e9;
            if (t < best_ns[with]) best_ns[with] = t;
            if (c < best_cyc[with]) best_cyc[with] = c;
            CHECK(sc__ens_ringing(&v.e->ens) == (with != 0));
            te_free(&v);
        }
        printf("ensemble, %s: %.1f ns, %.1f reference cycles per sample per seat\n",
               sc_engine_label(engine), (best_ns[1] - best_ns[0]) / (double)frames,
               (best_cyc[1] - best_cyc[0]) / (double)frames);
    }
    printf("ensemble lines: %u bytes at %u Hz\n", (unsigned)(sc__ens_floats(rate) * sizeof(float)), rate);
    free(buf);
}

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
    voice_cost();
    band_cost();
    fill_cost();
    echo_cost();
    ensemble_cost();
    return test_finish("test_throughput");
}
