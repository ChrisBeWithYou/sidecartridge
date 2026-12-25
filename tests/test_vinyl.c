/* VINYL: off touches nothing; more is dirtier, duller and narrower in the lows; crackle is sparse, in
 * the middle, and the same on every pass; the promises every effect makes (test_medium.h). */
#define SHOTS_ON SC_ENGINE_CHIP /* the engine whose one-shots are tried */
#include "test_medium.h"

static bool tape_too = false; /* as far up */
static void set_medium(sc_song *s, uint8_t amount)
{
    s->vinyl = amount;
    s->tape = tape_too ? amount : 0;
}

typedef struct deck { sc_vinyl v; float noise[SC_NOISE_LEN]; } deck;

static deck *deck_make(uint32_t rate)
{
    deck *d = malloc(sizeof *d);
    if (!d)
        exit(2);
    sc__noise_make(d->noise);
    sc__vinyl_init(&d->v, d->noise, rate);
    return d;
}

static void spin(deck *d, float amount, uint8_t engine, int32_t loop, float *mid, float *side, size_t n,
                 bool turning)
{
    sc_medium_job job;
    memset(&job, 0, sizeof job);
    job.lane[SC_LANE_MID] = mid;
    job.lane[SC_LANE_SIDE] = side;
    job.len = (uint32_t)n;
    job.loop = loop;
    job.seed = 0x5eedu;
    job.amount = amount;
    job.engine = engine;
    job.turning = turning;
    sc__vinyl_process(&d->v, &job);
}

/* Silence in: what comes out is the record alone. */
static void check_crackle(void)
{
    static const uint32_t rates[4] = { 32000u, 44100u, 48000u, 192000u };
    for (int r = 0; r < 4; ++r) {
        const uint8_t engine = (uint8_t)(r % SC_ENGINE_COUNT);
        const int32_t loop = (int32_t)rates[r] * 4 + 13;
        const size_t n = (size_t)loop;
        float before = 0.0f;
        size_t ticks[6];
        printf("%u Hz, ticks in 4 s and the loudest:", rates[r]);
        for (int k = 0; k < 6; ++k) {
            deck *d = deck_make(rates[r]);
            CHECK(d->v.shape_len[0] + d->v.shape_len[1] <= SC_VINYL_TICKS &&
                  2 * d->v.shape_len[1] <= d->v.slot);
            float *m = calloc(3 * n, sizeof(float)), *s = calloc(3 * n, sizeof(float));
            if (!m || !s)
                exit(2);
            spin(d, (float)k_steps[k] / 100.0f, engine, loop, m, s, 3 * n, true);
            CHECK(memcmp(m + n, m + 2 * n, n * sizeof(float)) == 0);
            CHECK(memcmp(s + n, s + 2 * n, n * sizeof(float)) == 0);
            const float peak = buf_peak(m, n);
            double pm = 0.0, ps = 0.0;
            size_t quiet_until = 0;
            ticks[k] = 0;
            for (size_t i = 0; i < n; ++i) {
                pm += (double)m[i] * (double)m[i];
                ps += (double)s[i] * (double)s[i];
                if (i >= quiet_until && fabsf(m[i]) > 0.008f) {
                    ++ticks[k];
                    quiet_until = i + (size_t)d->v.slot;
                }
            }
            printf(" %zu/%.3f", ticks[k], (double)peak);
            CHECK_MSG(peak < 0.12f && peak >= 0.5f * before, "step %d peaks at %g", k + 1, (double)peak);
            CHECK(ps < pm); /* in mono it is all there */
            before = peak;
            free(m);
            free(s);
            free(d);
        }
        printf("\n");
        CHECK(ticks[0] < ticks[5] && ticks[5] > 5 && ticks[5] < 120);
    }
}

/* What is left of a sine on the middle and on the side. */
static double kept(double hz, bool on_side, float amount, uint8_t engine)
{
    enum { N = 32000 };
    deck *d = deck_make(RATE);
    float *m = calloc(N, sizeof(float)), *s = calloc(N, sizeof(float)), *x = on_side ? s : m;
    if (!m || !s)
        exit(2);
    double in = 0.0, out = 0.0;
    for (int i = 0; i < N; ++i) {
        x[i] = (float)(0.1 * sin(6.283185307179586 * hz * i / RATE));
        in += (double)x[i] * (double)x[i];
    }
    spin(d, amount, engine, 64000, m, s, N, false);
    for (int i = 0; i < N; ++i)
        out += (double)x[i] * (double)x[i];
    free(m);
    free(s);
    free(d);
    return 20.0 * log10(sqrt(out / in));
}

static void check_sound(void)
{
    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        double high = 0.0, low = 0.0;
        printf("engine %u, side at 200 Hz and middle at 9 kHz, against 1 kHz:", engine);
        for (int k = 0; k < 6; ++k) {
            const float a = (float)k_steps[k] / 100.0f;
            const double mid = kept(1000.0, false, a, engine), side = kept(200.0, true, a, engine) - mid;
            const double top = kept(9000.0, false, a, engine) - mid, bass = kept(82.0, false, a, engine);
            printf(" %+.1f/%+.1f", side, top);
            CHECK(side < low && top < high);
            CHECK_MSG(fabs(bass) < 1.5, "engine %u: a bass note %+.1f dB", engine, bass);
            low = side;
            high = top;
        }
        printf(" dB\n");
        CHECK(low < -5.0 && high < -3.0);
    }
}

/* It takes no time: a hit comes out on the frame it went in. */
static void check_on_time(void)
{
    deck *d = deck_make(RATE);
    float m[256] = { 0.0f };
    m[100] = 0.5f;
    spin(d, 1.0f, SC_ENGINE_FM, 64000, m, NULL, 256, false);
    CHECK(m[99] == 0.0f && m[100] != 0.0f && fabsf(m[101]) > 0.05f);
    free(d);
}

static void through(void *fx, const sc_medium_job *job) { sc__vinyl_process(fx, job); }

static void check_changes(void)
{
    const size_t n = 100000;
    float *x[2];
    for (int k = 0; k < 2; ++k) {
        deck *d = deck_make(RATE);
        d->v.m.rest = 0; /* something sounds already */
        x[k] = changing(&d->v, through, k ? 37 : 256, n);
        CHECK(!d->v.m.on);
        free(d);
    }
    compare_changes(x[0], x[1], n);
}

int main(void)
{
    check_crackle();
    check_sound();
    check_on_time();
    check_changes();
    check_promises();
    tape_too = true; /* and one behind the other */
    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine)
        check_level(engine, 3);
    check_loop(SC_ENGINE_WAVE, 48000u, 100);
    check_loop(SC_ENGINE_CHIP, 44100u, 50);
    check_mono(SC_ENGINE_FM);
    return test_finish("test_vinyl");
}
