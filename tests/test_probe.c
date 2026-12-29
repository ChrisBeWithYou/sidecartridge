/* The measuring hook (sc_probe.h) and what the benchmark reads from it: the sound is the same with and
 * without, all the time of a block is booked to one part or another, and the counts are those of the block. */
#include "test_util.h"
#include "sc_bench.h"
#include "sc_internal.h"

#define RATE   48000u
#define BLOCK  256u
#define BLOCKS 400

static double g_ticks;
static double tick(void) { return g_ticks += 1.0; }

static void render(const sc_song *s, sc_probe *p, float *x)
{
    test_engine t = te_make(RATE, BLOCK);
    t.e->probe = p;
    te_post_song(&t, s);
    te_post(&t, SC_CMD_PLAY);
    for (int b = 0; b < BLOCKS; ++b) {
        if (b % 40 == 7) {
            sc_cmd c;
            memset(&c, 0, sizeof c);
            c.type = SC_CMD_HOLD_CHORD;
            sc_slot f;
            memset(&f, 0, sizeof f);
            f.degree = (uint8_t)(b / 40 % 7);
            sc_slot_pack(c.u.hold.h, &f);
            c.u.hold.late_ms = SC_LATE_MS;
            CHECK(sc_engine_post(t.e, &c));
        }
        double before = 0.0;
        if (p) {
            memset(p->us, 0, sizeof p->us);
            before = p->last = tick();
        }
        sc_engine_render(t.e, x + 2u * BLOCK * (size_t)b, BLOCK);
        double sum = 0.0;
        for (int i = 0; p && i < SC_PART_COUNT; ++i)
            sum += p->us[i];
        CHECK(!p || (sum > 0.0 && sum == p->last - before && p->last == g_ticks));
    }
    te_free(&t);
}

int main(void)
{
    static sc_song s;
    static float a[2 * BLOCK * BLOCKS], b[2 * BLOCK * BLOCKS];
    static sc_bench_block in[BLOCKS];
    static double t[BLOCKS];
    static float x[2 * BLOCK];
    for (int v = 0; v <= SC_BENCH_MIXED; ++v) {
        sc_probe p;
        memset(&p, 0, sizeof p);
        p.now_us = tick;
        sc_bench_song(&s, (sc_bench_variant)v);
        render(&s, NULL, a);
        render(&s, &p, b);
        CHECK(buf_peak(a, 2 * BLOCK * BLOCKS) > 0.01f);
        CHECK(!memcmp(a, b, sizeof a));
        CHECK(p.starts > 0 && p.spans >= BLOCKS && p.voice_spans > p.spans);
    }

    const sc_config cfg = { RATE, BLOCK };
    const size_t bytes = sc_engine_size(&cfg);
    void *mem = malloc(bytes);
    if (!mem) return 2;
    const sc_bench_case k = { (sc_bench_variant)(SC_BENCH_HOLD + SC_BENCH_WAVE), SC_MAX_CHORDS, SC_MAX_SEATS, 0 };
    sc_bench_result r;
    const uint32_t n = sc_bench_look(&k, RATE, BLOCK, 2.0, mem, bytes, x, t, in, true, BLOCKS, tick, NULL, &r);
    int pressed = 0, struck = 0;
    CHECK(n == 375);
    for (uint32_t i = 0; i < n; ++i) {
        pressed += in[i].pressed;
        struck += in[i].struck;
        CHECK(in[i].spans >= 1 && in[i].voice_spans >= in[i].spans && in[i].stolen <= in[i].starts);
        CHECK(!in[i].pressed || (in[i].us[SC_PART_PLAN] > 0.0f && in[i].starts > 0 && in[i].ends > 0));
        CHECK(in[i].pressed || in[i].us[SC_PART_PLAN] == 0.0f);
        CHECK(!in[i].struck || in[i].starts > 0); /* its old voice may be gone already: no end then */
        CHECK(in[i].songs == 0);
    }
    CHECK(pressed == 6 && struck == 4);
    for (int i = 0; i < SC_BENCH_PARTS; ++i)
        CHECK(sc_bench_part_name(i) != NULL);
    CHECK(sc_bench_part_name(SC_BENCH_PARTS) == NULL && sc_bench_name(SC_BENCH_VARIANTS) == NULL);
    free(mem);
    return test_finish("test_probe");
}
