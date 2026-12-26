/* The percussionist in the drums seat: he plays on through fills, leaves with the drummer when the seat is
 * muted, is thinned and coloured like any drum, and a loop with him repeats to the sample on every engine. */
#include "band_drums.h"
#include "band_plan.h"
#include "sc/sc_events.h"
#include "test_util.h"

#include <string.h>

#define RATE 48000u
#define BAR ((int64_t)SC_TICKS_PER_BAR_44)
#define CAP 4096
#define DRUMS 7
#define SAME(a, b, n) (memcmp((a), (b), (n) * 2 * sizeof(float)) == 0)

static const uint8_t k_samples[] = { SC_BAND_DRUM_sample_clap_shaker, SC_BAND_DRUM_sample_clave_congas,
                                     SC_BAND_DRUM_sample_crowd };
#define SAMPLES (int)sizeof k_samples

static void band(sc_song *s, int groove, int tier, uint8_t engine)
{
    sc_song_demo(s);
    sc_song_apply_style(s, SC_BAND_STYLE_soul, 0, tier, false);
    s->seats[SC_SEAT_ARP].enabled = 0;
    sc_song_set_engine(s, engine);
    s->seats[DRUMS].feel.pattern = (uint8_t)(groove + 1);
    s->tempo_bpm = 120.0f;
    sc_song_compile(s);
}

static int perc_of(const sc_note *n, int count, int64_t from, int64_t to, const sc_note **out)
{
    int k = 0;
    for (int i = 0; i < count; ++i)
        if (SC_BAND_IS_PERC(n[i].pitch) && n[i].tick >= from && n[i].tick < to) {
            if (out)
                out[k] = &n[i];
            ++k;
        }
    return k;
}

/* The same strokes of percussion in every pass of the groove, a fill or a turn in it or not. */
static void test_through_fills(void)
{
    static sc_note n[CAP];
    int fills = 0;
    for (int g = 0; g < SAMPLES; ++g)
        for (int tier = 0; tier < SC_BAND_TIER_COUNT; ++tier) {
            sc_band_drummer d;
            sc_band_drum_edits e;
            memset(&d, 0, sizeof d);
            memset(&e, 0, sizeof e);
            d.groove = k_samples[g];
            d.loop_ticks = 16 * BAR;
            d.seed = 99;
            d.density = (uint8_t)(tier + 1);
            const int bars = sc_band_drum_grooves[d.groove].bars;
            if (sc_band_drums_turns(d.groove))
                e.turn[1] = 1;
            const int count = sc_band_drums_notes_edited(&d, &e, 0, d.loop_ticks, n, CAP);
            const sc_note *first[256], *now[256];
            const int m = perc_of(n, count, 0, bars * BAR, first);
            CHECK(m > 0 && m < 256);
            for (int bar = 0; bar < 16; bar += bars) {
                const int k = perc_of(n, count, bar * BAR, (bar + bars) * BAR, now);
                CHECK_MSG(k == m, "groove %d tier %d bar %d: %d strokes, not %d", g, tier, bar, k, m);
                for (int i = 0; i < k && k == m; ++i)
                    CHECK(now[i]->tick - bar * BAR == first[i]->tick && now[i]->pitch == first[i]->pitch);
            }
            for (int bar = 0; bar < 16; ++bar)
                fills += sc_band_drums_is_fill(&d, bar);
            for (int64_t t = 0; t < d.loop_ticks; t += 80) {
                int second = 0, all = sc_band_drums_notes_edited(&d, &e, t, t + 80, n, CAP);
                for (int i = 0; i < all; ++i)
                    second += SC_BAND_IS_PERC(n[i].pitch);
                CHECK(second <= 3 && all <= SC_BAND_DRUM_MAX_PER_STEP);
            }
        }
    CHECK(fills > 0);
}

/* A bare drummer keeps something, and never more than the sparse one has. */
static void test_bare(void)
{
    for (int g = 0; g < SAMPLES; ++g) {
        static sc_song s;
        int heard[2];
        for (int bare = 0; bare < 2; ++bare) {
            band(&s, k_samples[g], bare ? SC_TIER_BARE : SC_TIER_SPARSE, SC_ENGINE_CHIP);
            test_engine t = te_make(RATE, 256);
            sc_ui_event ev;
            void *mem = malloc(sc_ui_ring_size());
            if (!mem) exit(2);
            sc_ui_ring *ring = sc_ui_ring_init(mem, sc_ui_ring_size());
            sc_engine_set_ui_ring(t.e, ring);
            te_post_song(&t, &s);
            te_post(&t, SC_CMD_PLAY);
            heard[bare] = 0;
            for (int k = 0; k < 16; ++k) {
                free(te_render(&t, RATE / 4, 256));
                while (sc_ui_ring_pop(ring, &ev))
                    heard[bare] += ev.type == SC_UI_NOTE_ON && ev.seat == DRUMS;
            }
            te_free(&t);
            free(mem);
        }
        CHECK_MSG(heard[1] > 0 && heard[1] < heard[0], "groove %d: bare %d, sparse %d", g, heard[1], heard[0]);
    }
}

static float *play(const sc_song *s, size_t frames, uint32_t block)
{
    test_engine t = te_make(RATE, 512);
    te_post_song(&t, s);
    te_post(&t, SC_CMD_PLAY);
    float *x = te_render(&t, frames, block);
    te_free(&t);
    return x;
}

static void test_loop(void)
{
    static sc_song s;
    for (int e = 0; e < SC_ENGINE_COUNT; ++e)
        for (int g = 0; g < SAMPLES; ++g)
            for (int hw = 0; hw < 2; ++hw) {
                if (hw && g != e % SAMPLES) /* it takes long under emulation */
                    continue;
                band(&s, k_samples[g], SC_TIER_FULL, (uint8_t)e);
                s.hardware = (uint8_t)hw;
                sc_song_compile(&s);
                const size_t L = (size_t)sc_song_loop_frames(&s, RATE);
                float *a = play(&s, 3 * L, 256), *b = play(&s, 3 * L, 77);
                CHECK_MSG(SAME(a, b, 3 * L), "engine %d groove %d: the block size matters", e, g);
                CHECK_MSG(SAME(a + 2 * L, a + 4 * L, L), "engine %d groove %d: loops differ", e, g);
                CHECK(buf_finite(a, 6 * L) && buf_peak(a, 6 * L) <= 1.0f);
                free(b);
                /* muted with the drummer: which of them would have played makes no difference */
                s.seats[DRUMS].muted = 1;
                b = play(&s, L, 256);
                s.seats[DRUMS].feel.pattern = (uint8_t)(k_samples[(g + 1) % SAMPLES] + 1);
                sc_song_compile(&s);
                float *c = play(&s, L, 256);
                CHECK(!SAME(a, b, L) && SAME(b, c, L) && buf_peak(b, 2 * L) > 0.0f);
                free(a);
                free(b);
                free(c);
            }
}

int main(void)
{
    test_through_fills();
    test_bare();
    test_loop();
    return test_finish("test_percussion");
}
