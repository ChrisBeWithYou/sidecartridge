/* Clap and hand percussion on every kit of every engine: levels against the snare, lengths, macro
 * corners, taken-over voices, block sizes, unknown ids, the strokes a clap begins with. `test_perc
 * levels` prints what the k_perc_level tables of the engines are set from. */
#include "../core/src/sc_perc.h"
#include "../core/src/sc_internal.h"
#include "band_tables.h"
#include "test_util.h"

#define VOICES SC_PERC_VOICES
#define KITS   (1 + SC_KIT_COUNT) /* 0: the engine's own */
#define VEL    51117u             /* 78 % */

static const char *const k_word[VOICES] = { "clap", "shaker", "cowbell", "conga hi", "conga low", "slap", "clave",
                                            "tamb" };
/* Loudest 30 ms against the kit's snare, dB: aimed at, and how far off a table may be. */
static const double k_aim[VOICES] = { -2.0, -14.0, -8.0, -4.0, -3.0, -5.0, -8.0, -12.0 };
#define SLACK 1.5
/* Longest that may take, in seconds, at the longest setting of the macros and full velocity. */
static const double k_longest[VOICES] = { 1.6, 0.8, 2.6, 2.2, 2.4, 1.2, 1.0, 2.0 };

typedef union { double align; void *p; uint8_t bytes[SC_VOICE_STATE_MAX]; } state;

static uint8_t kit_id(int kit) { return kit ? (uint8_t)(SC_VOICE_KIT + kit - 1) : (uint8_t)SC_SEAT_DRUMS; }

static size_t play(const sc_engine_api *api, state *st, uint8_t kit, uint8_t drum, uint32_t vel, const float *macros,
                   float *out, size_t n, uint32_t block)
{
    size_t end = 0;
    memset(out, 0, n * sizeof *out);
    api->note_on(st->bytes, kit, drum, (uint16_t)vel, macros);
    for (size_t at = 0; at < n;) {
        const uint32_t part = n - at < block ? (uint32_t)(n - at) : block;
        const bool more = api->render(st->bytes, out + at, part);
        at += part;
        if (!more) {
            end = at;
            break;
        }
    }
    return end ? end : n + 1;
}

static double loudest(const float *x, size_t n, uint32_t rate)
{
    const size_t w = rate * 3u / 100u;
    double sum = 0.0, best = 0.0;
    for (size_t i = 0; i < n; ++i) {
        sum += (double)x[i] * x[i];
        if (i >= w)
            sum -= (double)x[i - w] * x[i - w];
        if (sum > best)
            best = sum;
    }
    return 10.0 * log10(best / (double)w + 1e-20);
}

static const float k_home[SC_MACROS] = { 0.30f, 0.25f, 0.0f, 0.0f };

int main(int argc, char **argv)
{
    static float a[48000 * 4], b[48000 * 4];
    const bool print = argc > 1 && !strcmp(argv[1], "levels");
    for (int e = 0; e < SC_ENGINE_COUNT; ++e) {
        const sc_engine_api *api = sc_engine_api_get((uint8_t)e);
        static const uint32_t rates[3] = { 32000, 44100, 48000 };
        for (int kit = 0; kit < KITS; ++kit) {
            const uint8_t id = kit_id(kit);
            state st;
            api->voice_init(st.bytes, 48000);
            (void)play(api, &st, id, SC_BAND_DV_SNARE, VEL, k_home, a, 48000 * 2, 512);
            const double snare = loudest(a, 48000 * 2, 48000);
            if (print && kit < SC_PERC_KITS)
                printf("%s %d", kit ? "" : api->name, kit);
            for (int v = 0; v < VOICES; ++v) {
                const uint8_t drum = (uint8_t)(SC_BAND_DV_COUNT + v);
                for (int r = 0; r < 3; ++r) {
                    const uint32_t rate = rates[r];
                    api->voice_init(st.bytes, rate);
                    const size_t len = play(api, &st, id, drum, VEL, k_home, a, rate * 3u, 512);
                    const double db = loudest(a, rate * 3u, rate) - snare;
                    if (print && r == 2 && kit < SC_PERC_KITS)
                        printf(" %.4f", pow(10.0, (k_aim[v] - db) / 20.0));
                    /* a sampled kit has a snare of its own; the rest of it is another kit */
                    const double slack = r == 2 && kit < SC_PERC_KITS ? SLACK : 6.0;
                    if (!print)
                        CHECK_MSG(fabs(db - k_aim[v]) < slack, "%s kit %d %s at %u: %.1f dB from the snare, not %.0f",
                                  api->name, kit, k_word[v], rate, db, k_aim[v]);
                    CHECK_MSG(len > rate / 100u && len < rate * 3u, "%s kit %d %s lasts %zu", api->name, kit, k_word[v], len);
                    CHECK(buf_finite(a, rate * 3u) && buf_peak(a, rate * 3u) < 1.0f);
                }
                if (print)
                    continue;
                /* block sizes; and once more on a voice that was playing something else */
                const size_t n = 48000 * 2;
                api->voice_init(st.bytes, 48000);
                (void)play(api, &st, id, drum, VEL, k_home, a, n, 512);
                static const uint32_t blocks[3] = { 1, 77, 480 };
                for (int k = 0; k < 3; ++k) {
                    api->voice_init(st.bytes, 48000);
                    (void)play(api, &st, id, drum, VEL, k_home, b, n, blocks[k]);
                    CHECK_MSG(!memcmp(a, b, n * sizeof *a), "%s kit %d %s in blocks of %u", api->name, kit, k_word[v], blocks[k]);
                }
                api->voice_init(st.bytes, 48000);
                (void)play(api, &st, id, SC_BAND_DV_CRASH, 65535u, k_home, b, 4800, 512);
                (void)play(api, &st, id, drum, VEL, k_home, b, n, 512);
                const size_t faded = 48000 / 200; /* the old sound is gone in 5 ms */
                double off = 0.0;
                for (size_t i = faded; i < n; ++i)
                    off = fmax(off, fabs((double)a[i] - (double)b[i]));
                CHECK_MSG(off == 0.0, "%s kit %d %s on a used voice: off by %g", api->name, kit, k_word[v], off);
                /* note off does nothing: they are one-shots */
                api->voice_init(st.bytes, 48000);
                memset(b, 0, n * sizeof *b);
                api->note_on(st.bytes, id, drum, (uint16_t)VEL, k_home);
                bool more = api->render(st.bytes, b, 2400);
                api->note_off(st.bytes);
                if (more)
                    (void)api->render(st.bytes, b + 2400, (uint32_t)n - 2400u);
                CHECK_MSG(!memcmp(a, b, n * sizeof *a), "%s kit %d %s hears note off", api->name, kit, k_word[v]);
                /* corners of the macros, and a ghost note */
                for (int c = 0; c < 16; ++c) {
                    const float m[SC_MACROS] = { (float)(c & 1), (float)(c >> 1 & 1), (float)(c >> 2 & 1), (float)(c >> 3) };
                    api->voice_init(st.bytes, 48000);
                    const size_t len = play(api, &st, id, drum, 65535u, m, b, 48000 * 4, 512);
                    CHECK_MSG((double)len < 48000.0 * k_longest[v] + 512.0, "%s kit %d %s corner %d lasts %.2f s", api->name, kit,
                              k_word[v], c, (double)len / 48000.0);
                    CHECK_MSG(buf_finite(b, 48000 * 4) && buf_peak(b, 48000 * 4) < 1.6f && loudest(b, 48000, 48000) > snare - 34.0,
                              "%s kit %d %s corner %d: peak %.2f, %.1f dB", api->name, kit, k_word[v], c,
                              (double)buf_peak(b, 48000 * 4), loudest(b, 48000, 48000) - snare);
                }
                api->voice_init(st.bytes, 48000);
                (void)play(api, &st, id, drum, 65535u * 28u / 100u, k_home, b, n, 512);
                const double soft = loudest(b, n, 48000) - loudest(a, n, 48000);
                CHECK_MSG(soft < -6.0 && soft > -22.0, "%s kit %d %s ghost %.1f dB", api->name, kit, k_word[v], soft);
                /* no thud of DC */
                double mean = 0.0;
                for (size_t i = 0; i < n; ++i)
                    mean += a[i];
                CHECK_MSG(fabs(mean / 48000.0) < 0.004, "%s kit %d %s leans by %.4f", api->name, kit, k_word[v], mean / 48000.0);
            }
            if (print && kit < SC_PERC_KITS)
                printf("\n");
            /* beyond the last id: the quiet hat, as ever */
            api->voice_init(st.bytes, 48000);
            (void)play(api, &st, id, SC_BAND_DV_ALL, VEL, k_home, a, 48000, 512);
            api->voice_init(st.bytes, 48000);
            (void)play(api, &st, id, 127, VEL, k_home, b, 48000, 512);
            CHECK(!memcmp(a, b, 48000 * sizeof *a) && loudest(a, 48000, 48000) < snare && buf_peak(a, 48000) > 0.005f);
        }
        /* kits differ: a machine's clap is not a hand clap */
        for (int v = 0; v < VOICES; ++v)
            for (int k = 1; k < SC_PERC_KITS; ++k)
                for (int j = 0; j < k; ++j) {
                    state st;
                    api->voice_init(st.bytes, 48000);
                    (void)play(api, &st, kit_id(j), (uint8_t)(SC_BAND_DV_COUNT + v), VEL, k_home, a, 24000, 512);
                    api->voice_init(st.bytes, 48000);
                    (void)play(api, &st, kit_id(k), (uint8_t)(SC_BAND_DV_COUNT + v), VEL, k_home, b, 24000, 512);
                    CHECK_MSG(memcmp(a, b, 24000 * sizeof *a), "%s %s: kits %d and %d are the same", api->name, k_word[v], j, k);
                }
    }

    /* the strokes: as written on their tick, full from the end on, for any rate */
    for (uint8_t kind = 0; kind < 12; ++kind) {
        const sc_onset *o = sc__onset(kind);
        CHECK(o->count <= SC_ONSET_STEPS && o->level[0] <= 15);
        CHECK(sc__onset_at(o, sc__onset_frames(o, 44100) + 1u, 44100) == 1.0f);
        for (uint32_t f = 0; f < sc__onset_frames(o, 44100); f += 13) {
            const float x = sc__onset_at(o, f, 44100);
            CHECK(x >= 0.0f && x <= 1.0f);
        }
    }
    CHECK(sc__onset_of(SC_SEAT_DRUMS, SC_BAND_DV_SNARE) == 0 && sc__onset_of(SC_SEAT_DRUMS, SC_BAND_DV_CLAP) != 0);
    CHECK(sc__onset_of(SC_VOICE_KIT + SC_KIT_REAL, SC_BAND_DV_CLAP) == sc__onset_of(SC_SEAT_DRUMS, SC_BAND_DV_CLAP));
    CHECK(sc__onset_of(SC_VOICE_KIT + SC_KIT_SAMPLED, SC_BAND_DV_CLAP) == sc__onset_of(SC_VOICE_KIT, SC_BAND_DV_CLAP));
    return test_finish("test_perc");
}
