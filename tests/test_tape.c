/* TAPE: off touches nothing; more is duller and wavers more, in tune and never early; the promises
 * every effect makes (test_medium.h). */
#define SHOTS_ON SC_ENGINE_WAVE /* the engine whose one-shots are tried */
#include "test_medium.h"

static void set_medium(sc_song *s, uint8_t amount) { s->tape = amount; }

typedef struct deck { sc_tape t; float *mem; float noise[SC_NOISE_LEN]; } deck;

static deck *deck_make(uint32_t rate)
{
    deck *d = malloc(sizeof *d);
    if (!d || !(d->mem = malloc(sc__tape_floats(rate) * sizeof(float))))
        exit(2);
    sc__noise_make(d->noise);
    sc__tape_init(&d->t, d->mem, d->noise, rate);
    return d;
}

static void deck_free(deck *d)
{
    free(d->mem);
    free(d);
}

/* Runs a sine through it, and the settings stay for a look at them. */
static void spin(deck *d, float amount, uint8_t engine, int32_t loop, float *x, size_t n)
{
    sc_medium_job job;
    memset(&job, 0, sizeof job);
    job.lane[SC_LANE_MID] = x;
    job.len = (uint32_t)n;
    job.loop = loop;
    job.amount = amount;
    job.engine = engine;
    sc__tape_process(&d->t, &job);
}

/* The delay: one frame at the start of the loop and at its end, never less, never past the line, and
 * its slope, which is the pitch, stays small. */
static void check_waver(void)
{
    static const uint32_t rates[2] = { 32000u, 48000u };
    static const float seconds[4] = { 0.7f, 2.7f, 8.0f, 20.0f };
    float cents[6] = { 0.0f }, late[6] = { 0.0f };
    for (int r = 0; r < 2; ++r)
        for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine)
            for (int k = 0; k < 6; ++k)
                for (int l = 0; l < 4; ++l) {
                    deck *d = deck_make(rates[r]);
                    const int32_t loop = (int32_t)(seconds[l] * (float)rates[r]) + 7;
                    float x[64];
                    for (int i = 0; i < 64; ++i)
                        x[i] = 0.1f;
                    spin(d, (float)k_steps[k] / 100.0f, engine, loop, x, 64);
                    float last = sc__tape_delay(&d->t, d->t.m.to, 0, loop);
                    CHECK(last == 1.0f);
                    for (int32_t pos = 64; pos <= loop; pos += 64) {
                        const float now = sc__tape_delay(&d->t, d->t.m.to, pos, loop);
                        CHECK(now >= 1.0f && now < d->t.d_max);
                        cents[k] = fmaxf(cents[k], 1731.234f * fabsf(now - last) / 64.0f);
                        late[k] = fmaxf(late[k], 1000.0f * now / (float)rates[r]);
                        last = now;
                    }
                    CHECK(fabsf(sc__tape_delay(&d->t, d->t.m.to, loop, loop) - 1.0f) < 1.0e-6f);
                    deck_free(d);
                }
    printf("off pitch by at most:");
    for (int k = 0; k < 6; ++k) {
        printf(" %.1f", (double)cents[k]);
        CHECK(k == 0 || cents[k] > cents[k - 1]);
    }
    printf(" cents; late by at most:");
    for (int k = 0; k < 6; ++k)
        printf(" %.1f", (double)late[k]);
    printf(" ms\n");
    CHECK(cents[0] < 2.0f && cents[2] < 6.0f && cents[5] < 14.0f);
}

/* Each step takes more of the highs and leaves the lows. */
static void check_dark(void)
{
    static const double hz[2] = { 110.0, 9000.0 };
    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        double high = 1.0;
        printf("engine %u, 110 Hz and 9 kHz:", engine);
        for (int k = 0; k < 6; ++k) {
            double kept[2];
            for (int f = 0; f < 2; ++f) {
                enum { N = 32000 };
                deck *d = deck_make(RATE);
                float *x = malloc(N * sizeof(float));
                if (!x)
                    exit(2);
                double in = 0.0, out = 0.0;
                for (int i = 0; i < N; ++i) {
                    x[i] = (float)(0.1 * sin(6.283185307179586 * hz[f] * i / RATE));
                    in += (double)x[i] * (double)x[i];
                }
                spin(d, (float)k_steps[k] / 100.0f, engine, 64000, x, N);
                for (int i = 0; i < N; ++i)
                    out += (double)x[i] * (double)x[i];
                kept[f] = sqrt(out / in);
                free(x);
                deck_free(d);
            }
            printf(" %+.1f/%+.1f", 20.0 * log10(kept[0]), 20.0 * log10(kept[1]));
            CHECK(kept[1] < high && kept[0] > 0.85 && kept[0] < 1.25);
            high = kept[1];
        }
        printf(" dB\n");
        CHECK(high < 0.5);
    }
}

static void through(void *fx, const sc_medium_job *job) { sc__tape_process(fx, job); }

static void check_changes(void)
{
    const size_t n = 120000;
    float *x[2];
    for (int k = 0; k < 2; ++k) {
        deck *d = deck_make(RATE);
        d->t.m.rest = 0; /* something sounds already */
        x[k] = changing(&d->t, through, k ? 37 : 256, n);
        CHECK(!d->t.m.on);
        deck_free(d);
    }
    compare_changes(x[0], x[1], n);
}

int main(void)
{
    check_waver();
    check_dark();
    check_changes();
    check_promises();
    return test_finish("test_tape");
}
