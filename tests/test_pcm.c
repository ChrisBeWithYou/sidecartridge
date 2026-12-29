/* The sample player of the drum kits: every reduction, the end of a sample, block sizes, voices taken
 * over, the drums that stay synthesised, whole loops, and how much rough top the samples have.
 * `test_pcm all` tries everything. Without it, for a run under an emulator, only the whole loops are
 * fewer and shorter (g_all): they take nearly all of the time. */
#include "test_util.h"
#include "sc_internal.h"
#include "sc_pcm.h"
#include "sc_pcm_data.h"
#include "band_tables.h"

#define RATE  48000u
#define KITS  (SC_KIT_COUNT - SC_KIT_BANKED)
#define FIRST (SC_VOICE_KIT + SC_KIT_BANKED)
#define PI    3.14159265358979323846

static const uint8_t k_engines[4] = { SC_ENGINE_CHIP, SC_ENGINE_FM, SC_ENGINE_SID, SC_ENGINE_QUAD };
static const uint8_t k_drums[6] = { SC_BAND_DV_KICK, SC_BAND_DV_SNARE, SC_BAND_DV_TOM_LOW,
                                    SC_BAND_DV_TOM_MID, SC_BAND_DV_TOM_HI, SC_BAND_DV_TOM_FLOOR };
static const float k_plain[SC_MACROS] = { 0.3f, 0.25f, 0.0f, 0.0f };

static bool g_all;

typedef union { double d; void *p; uint8_t b[SC_VOICE_STATE_MAX]; } voice;

/* One hit, from silence or on a voice that was playing `before`. */
static bool hit(uint8_t engine, uint8_t kit, uint8_t drum, const float *macros, uint32_t rate,
                int before, uint32_t block, float *x, uint32_t n)
{
    const sc_engine_api *api = sc_engine_api_get(engine);
    voice v;
    bool live = true;
    memset(&v, 0, sizeof v);
    memset(x, 0, n * sizeof *x);
    api->voice_init(v.b, rate);
    if (before >= 0) {
        float old[1501] = { 0 };
        api->note_on(v.b, (uint8_t)before, SC_BAND_DV_SNARE, 60000, k_plain);
        api->render(v.b, old, 1501);
    }
    api->note_on(v.b, kit, drum, 51117, macros);
    for (uint32_t at = 0; at < n;) {
        const uint32_t k = n - at < block ? n - at : block;
        live = api->render(v.b, x + at, k);
        at += k;
    }
    return live;
}

static void test_tables(void)
{
    static const sc_pcm_sample *const all[6] = { &sc_pcm_hard_kick, &sc_pcm_hard_snare, &sc_pcm_hard_tom,
                                                 &sc_pcm_real_kick, &sc_pcm_real_snare, &sc_pcm_real_tom };
    for (int i = 0; i < 6; ++i) {
        const sc_pcm_sample *s = all[i];
        CHECK(s->held_count > 800u && s->delta_count > 2000u && s->held_hz >= 4000u);
        CHECK(abs((int)s->held[s->held_count - 1u] - 128) <= 2);
        int most = 0, counter = 64;
        for (uint32_t k = 0; k < s->held_count; ++k)
            if (abs((int)s->held[k] - 128) > most) most = abs((int)s->held[k] - 128);
        CHECK(most >= 120 && most <= 127);
        for (uint32_t k = 0; k < s->delta_count; ++k)
            counter += (s->delta[k >> 3] >> (k & 7u)) & 1u ? 2 : -2;
        CHECK_MSG(abs(counter - 64) <= 4, "sample %d ends at %d", i, counter); /* back in the middle */
    }
}

/* At one value a frame the output is the reduction itself. */
static void test_ways(void)
{
    static const float square[SC_MACROS] = { 0.3f, 0.25f, 0.0f, 0.0f };
    sc_pcm_hit h = { &sc_pcm_hard_kick, 1.0f, 1.0f };
    const uint32_t n = 1200;
    float x[1200], last;
    sc_pcm_voice v;
    for (int way = SC_PCM_HELD8; way <= SC_PCM_HELD4; ++way) {
        memset(x, 0, sizeof x);
        sc__pcm_start(&v, &h, (sc_pcm_way)way, way == SC_PCM_DELTA ? (float)SC_PCM_DELTA_HZ : 8000.0f, 65535, square);
        CHECK(sc__pcm_render(&v, x, n, &last) && last == x[n - 1]);
        bool grid = true, near8 = true, steps = true;
        int levels = 0;
        uint8_t seen[17] = { 0 };
        for (uint32_t i = 1; i < n; ++i) { /* the first value is there before the clock runs */
            const float unit = way == SC_PCM_HELD8 ? 128.0f : way == SC_PCM_DELTA ? 64.0f : 8.0f;
            const float at = x[i] * unit;
            grid = grid && fabsf(at - roundf(at)) < 0.01f;
            if (way == SC_PCM_DELTA && i > 1)
                steps = steps && fabsf(x[i] - x[i - 1]) < 2.01f / 64.0f;
            if (way != SC_PCM_DELTA) {
                float d = 1.0f; /* the clock may be a value off after a while: compare with both */
                for (uint32_t k = i - 1; k <= i + 1; ++k) {
                    const float e = fabsf(x[i] - (float)((int)h.sample->held[k] - 128) / 128.0f);
                    if (e < d) d = e;
                }
                near8 = near8 && d <= (way == SC_PCM_HELD8 ? 0.0001f : 0.126f);
            }
            if (way == SC_PCM_HELD4)
                seen[(int)roundf(at) + 8] = 1;
        }
        for (int k = 0; k < 17; ++k) levels += seen[k];
        CHECK_MSG(grid && near8 && steps, "way %d: grid %d, table %d, steps %d", way, grid, near8, steps);
        CHECK(way != SC_PCM_HELD4 || (levels >= 12 && levels <= 16));
    }
    memset(&v, 0, sizeof v); /* nothing to play */
    CHECK(!sc__pcm_render(&v, x, 10, &last) && last == 0.0f);
}

/* The value of a step, worked out from the table alone. */
static float step_value(const sc_pcm_sample *s, int way, const uint8_t *counter, uint32_t k)
{
    if (way == SC_PCM_DELTA)
        return (float)((int)counter[k] - 64) / 64.0f;
    const int x = (int)s->held[k] - 128;
    if (way == SC_PCM_HELD8)
        return (float)x / 128.0f;
    const int level = (int)floor((x + 8) / 16.0);
    return (float)(level > 7 ? 7 : level) / 8.0f;
}

/* Every frame is the mean of the staircase over that frame, each step weighed by how long it lasts, also where
 * a frame crosses several: the one-bit way has 33144 steps a second. */
static void test_staircase(void)
{
    static const uint32_t rates[4] = { RATE, 44100u, 32000u, 8000u };
    static uint8_t counter[32768];
    for (int kit = 0; kit < KITS; ++kit)
        for (int d = 0; d < 6; ++d)
            for (int way = SC_PCM_HELD8; way <= SC_PCM_HELD4; ++way)
                for (int r = 0; r < 4; ++r)
                    for (int m = 0; m < 2; ++m) {
                        const float macros[SC_MACROS] = { m ? 1.0f : 0.3f, 0.25f, m ? 1.0f : 0.0f, 0.0f };
                        const sc_pcm_hit *h = sc__pcm_hit((uint8_t)(FIRST + kit), k_drums[d]);
                        const sc_pcm_sample *s = h->sample;
                        const uint32_t count = way == SC_PCM_DELTA ? s->delta_count : s->held_count;
                        CHECK(s->delta_count <= sizeof counter);
                        int c = 64;
                        for (uint32_t k = 0; k < s->delta_count; ++k) {
                            const int to = c + ((s->delta[k >> 3] >> (k & 7u)) & 1u ? 2 : -2);
                            c = to >= 0 && to <= 127 ? to : c;
                            counter[k] = (uint8_t)c;
                        }
                        sc_pcm_voice v;
                        double worst = 0.0;
                        uint32_t several = 0;
                        sc__pcm_start(&v, h, (sc_pcm_way)way, (float)rates[r], 65535, macros);
                        while (v.left > 64u) { /* before the fade at the end */
                            uint32_t k = v.at, at = v.part, rest = v.step;
                            const uint32_t step = v.step, one = 1u << 24;
                            const double gain = v.gain;
                            double sum = 0.0;
                            float x = 0.0f, last;
                            if (k + (at + step) / one >= count)
                                break;
                            several += (at + step) / one > 1u;
                            while (rest > 0u) {
                                const uint32_t here = one - at < rest ? one - at : rest;
                                sum += (double)step_value(s, way, counter, k) * here;
                                rest -= here;
                                at += here;
                                if (at == one) {
                                    at = 0;
                                    ++k;
                                }
                            }
                            (void)sc__pcm_render(&v, &x, 1, &last);
                            const double off = fabs(x - sum / step * gain);
                            if (off > worst) worst = off;
                        }
                        CHECK_MSG(worst < 1.0e-5, "kit %d drum %u way %d at %u Hz, corner %d: off by %f, %u frames with several steps",
                                  kit, k_drums[d], way, rates[r], m, worst, several);
                        if (way == SC_PCM_DELTA && k_drums[d] == SC_BAND_DV_TOM_HI)
                            CHECK(several > 100u);
                    }
}

static void test_hits(void)
{
    static const float macros[4][SC_MACROS] = { { 0.3f, 0.25f, 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f, 1.0f },
                                                { 0.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 0.6f, 0.5f, 0.0f } };
    static const uint32_t rates[4] = { RATE, 44100u, 8000u, 192000u };
    const uint32_t most = 192000u;
    float *a = malloc(most * sizeof *a), *b = malloc(most * sizeof *b);
    if (!a || !b) exit(2);
    for (int e = 0; e < 4; ++e)
        for (int kit = 0; kit < KITS; ++kit)
            for (int d = 0; d < 6; ++d)
                for (int m = 0; m < 4; ++m)
                    for (int r = 0; r < 4; ++r) {
                        const uint8_t id = (uint8_t)(FIRST + kit);
                        const uint32_t n = rates[r];
                        const bool live = hit(k_engines[e], id, k_drums[d], macros[m], rates[r], -1, 512, a, n);
                        CHECK_MSG(!live && a[n - 1] == 0.0f, "engine %u kit %u drum %u does not end", k_engines[e], id, k_drums[d]);
                        hit(k_engines[e], id, k_drums[d], macros[m], rates[r], -1, r ? 77 : 1, b, n);
                        CHECK_MSG(!memcmp(a, b, n * sizeof *a), "engine %u kit %u drum %u: block size", k_engines[e], id, k_drums[d]);
                        float peak = 0.0f;
                        uint32_t end = 0;
                        for (uint32_t i = 0; i < n; ++i) {
                            CHECK(isfinite(a[i]));
                            if (fabsf(a[i]) > peak) peak = fabsf(a[i]);
                            if (a[i] != 0.0f) end = i;
                        }
                        const float jump = fabsf(a[end]);
                        CHECK_MSG(peak > 0.2f && peak < 1.0f, "peak %f", (double)peak);
                        /* on sixteen levels the last thing heard is one of them */
                        const bool coarse = k_engines[e] == SC_ENGINE_SID || k_engines[e] == SC_ENGINE_QUAD;
                        CHECK_MSG(jump < (coarse ? 0.08f : 0.01f), "ends with a click of %f", (double)jump);
                        CHECK(end > n / 25u); /* longer than 40 ms even when cut short */
                    }
    /* Any voice taken over: after the short fade the hit is the hit alone. */
    for (int e = 0; e < 4; ++e)
        for (int kit = 0; kit < KITS; ++kit)
            for (int from = 0; from < 3; ++from) {
                const int before = from == 0 ? SC_SEAT_DRUMS : FIRST + (from - 1);
                hit(k_engines[e], (uint8_t)(FIRST + kit), SC_BAND_DV_KICK, k_plain, RATE, -1, 512, a, RATE);
                hit(k_engines[e], (uint8_t)(FIRST + kit), SC_BAND_DV_KICK, k_plain, RATE, before, 512, b, RATE);
                CHECK_MSG(!memcmp(a + 120, b + 120, (RATE - 120) * sizeof *a), "engine %u remembers", k_engines[e]);
                hit(k_engines[e], SC_SEAT_DRUMS, SC_BAND_DV_KICK, k_plain, RATE, -1, 512, a, RATE);
                hit(k_engines[e], SC_SEAT_DRUMS, SC_BAND_DV_KICK, k_plain, RATE, FIRST + kit, 512, b, RATE);
                CHECK_MSG(!memcmp(a + 120, b + 120, (RATE - 120) * sizeof *a), "engine %u remembers a sample", k_engines[e]);
            }
    free(a);
    free(b);
}

/* What has no sample is a kit the engine had already, sample for sample. */
static void test_rest(void)
{
    float *a = malloc(RATE * sizeof *a), *b = malloc(RATE * sizeof *b);
    if (!a || !b) exit(2);
    CHECK(sc__pcm_base(SC_SEAT_DRUMS) == SC_SEAT_DRUMS && sc__pcm_base(SC_VOICE_KIT) == SC_VOICE_KIT);
    CHECK(!sc__pcm_hit(SC_VOICE_KIT, SC_BAND_DV_KICK) && !sc__pcm_hit(SC_SEAT_DRUMS, SC_BAND_DV_KICK));
    CHECK(!sc__pcm_hit(FIRST, SC_BAND_DV_COUNT) && !sc__pcm_hit(SC_VOICE_KIT + SC_KIT_COUNT, 0) && !sc__pcm_hit(255, 0));
    for (uint8_t e = 0; e < SC_ENGINE_COUNT; ++e)
        for (int kit = 0; kit < KITS; ++kit)
            for (uint8_t d = 0; d <= SC_BAND_DV_ALL; ++d) {
                const uint8_t id = (uint8_t)(FIRST + kit), base = sc__pcm_base(id);
                CHECK(base == SC_SEAT_DRUMS || (base >= SC_VOICE_KIT && base < FIRST));
                hit(e, id, d, k_plain, RATE, -1, 512, a, RATE);
                hit(e, base, d, k_plain, RATE, -1, 512, b, RATE);
                if (e == SC_ENGINE_SAMPLER || e == SC_ENGINE_DISC || e == SC_ENGINE_CART) /* have whole kits of their own */
                    continue;
                CHECK_MSG(!memcmp(a, b, RATE * sizeof *a) == (e == SC_ENGINE_WAVE || !sc__pcm_hit(id, d)),
                          "engine %u kit %u drum %u", e, id, d);
            }
    /* Names and stand-ins. The seat keeps what was asked for. */
    for (uint8_t e = 0; e < SC_ENGINE_COUNT; ++e)
        for (int kit = 0; kit < KITS; ++kit) {
            sc_seat s;
            sc_seat_default(&s, SC_SEAT_DRUMS);
            s.patch.engine = e;
            CHECK(sc_seat_set_voice(&s, (uint8_t)(FIRST + kit)) && s.patch.voice == FIRST + kit);
            /* the kit that is called sampled is the sampler's usual one */
            const bool has = e != SC_ENGINE_WAVE && !((e == SC_ENGINE_SAMPLER || e == SC_ENGINE_DISC || e == SC_ENGINE_CART) && FIRST + kit == SC_VOICE_KIT + SC_KIT_SAMPLED);
            CHECK((sc_seat_voice(&s) == FIRST + kit) == has);
            CHECK((sc_voice_name(e, (uint8_t)(FIRST + kit)) != NULL) == has);
            CHECK(sc_voice_name(e, sc_seat_voice(&s)) != NULL);
        }
    CHECK(!sc_voice_name(SC_ENGINE_FM, 77) && !SC_VOICE_IS_KIT(77));
    free(a);
    free(b);
}

/* A full band on a pool that has to steal, and the same loop again. The sample: one kit on each engine, each
 * kit on two of them, over the first two chords, and other blocks for one time round instead of three. */
static void test_loops(void)
{
    for (int e = 0; e < 4; ++e)
        for (int kit = 0; kit < KITS; ++kit) {
            if (!g_all && kit != e % KITS)
                continue;
            sc_song s;
            sc_song_demo(&s);
            sc_song_apply_style(&s, 1, 0, 2, false);
            sc_song_set_engine(&s, k_engines[e]);
            if (!g_all && s.chord_count > 2)
                s.chord_count = 2;
            sc_song_compile(&s);
            for (int i = 0; i < SC_MAX_SEATS; ++i) {
                sc_seat *st = &s.seats[i];
                st->enabled = 1;
                st->muted = 0;
                st->richness = 4;
                if (st->level > 0.1f && st->role != SC_SEAT_DRUMS) st->level = 0.1f;
                if (st->role == SC_SEAT_SECTION || st->role == SC_SEAT_CHORDS) st->patch.macros[SC_MACRO_SPACE] = 1.0f;
                if (st->role == SC_SEAT_DRUMS) CHECK(sc_seat_set_voice(st, (uint8_t)(FIRST + kit)));
            }
            const size_t L = (size_t)sc_song_loop_frames(&s, RATE);
            const size_t n[2] = { 3 * L, g_all ? 3 * L : L };
            float *b[2];
            for (int k = 0; k < 2; ++k) {
                test_engine t = te_make(RATE, 512u);
                te_post_song(&t, &s);
                te_post(&t, SC_CMD_PLAY);
                b[k] = te_render(&t, n[k], k ? 77 : 512);
                te_free(&t);
            }
            CHECK_MSG(!memcmp(b[0] + 2 * L, b[0] + 4 * L, sizeof(float) * 2 * L), "engine %u does not repeat", k_engines[e]);
            CHECK(!memcmp(b[0], b[1], sizeof(float) * 2 * n[1]));
            free(b[0]);
            free(b[1]);
        }
}

/* Energy from 5 to 10 kHz against all of it, in dB, over 43 ms that begin 20 ms into the hit: behind the
 * click that both have. */
static double top_of(uint8_t engine, uint8_t kit, uint8_t drum)
{
    enum { N = 2048 };
    static float x[RATE];
    static double w[N];
    double top = 0.0, all = 0.0;
    hit(engine, kit, drum, k_plain, RATE, -1, 512, x, RATE);
    for (int i = 0; i < N; ++i)
        w[i] = 0.5 - 0.5 * cos(2.0 * PI * i / N);
    for (int k = 1; k < N / 2; ++k) {
        double re = 0.0, im = 0.0;
        const double hz = (double)k * RATE / N;
        const double c = 2.0 * cos(2.0 * PI * k / N);
        double s1 = 0.0, s2 = 0.0;
        for (int i = 0; i < N; ++i) {
            const double s0 = (double)x[960 + i] * w[i] + c * s1 - s2;
            s2 = s1;
            s1 = s0;
        }
        re = s1 - s2 * cos(2.0 * PI * k / N);
        im = s2 * sin(2.0 * PI * k / N);
        const double p = re * re + im * im;
        all += p;
        if (hz >= 5000.0 && hz < 10000.0) top += p;
    }
    return 10.0 * log10(top / all + 1.0e-20);
}

static void test_rough_top(void)
{
    const double synth = top_of(SC_ENGINE_FM, SC_SEAT_DRUMS, SC_BAND_DV_KICK);
    const double tight = top_of(SC_ENGINE_FM, SC_VOICE_KIT + SC_KIT_TIGHT, SC_BAND_DV_KICK);
    for (int kit = 0; kit < KITS; ++kit) {
        const double top = top_of(SC_ENGINE_FM, (uint8_t)(FIRST + kit), SC_BAND_DV_KICK);
        printf("FM kick, 5 to 10 kHz after the click: %s %.1f dB, own kit %.1f, tight kit %.1f\n",
               sc_voice_name(SC_ENGINE_FM, (uint8_t)(FIRST + kit)), top, synth, tight);
        CHECK(top > synth + 20.0 && top > tight + 20.0);
        CHECK(top > -45.0 && top < -20.0); /* fizz, not hiss */
    }
}

int main(int argc, char **argv)
{
    g_all = argc > 1 && !strcmp(argv[1], "all");
    test_tables();
    test_ways();
    test_staircase();
    test_hits();
    test_rest();
    test_loops();
    test_rough_top();
    return test_finish("test_pcm");
}
