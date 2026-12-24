/* Swing warp on both grids, and lean in frames. */
#include "test_util.h"

#include "band_feel.h"
#include "band_tables.h"

typedef struct vec_swing { int permille; int32_t tick[9][2]; } vec_swing;
enum { LEAN_NONE, LEAN_COMP, LEAN_BASS, LEAN_SNARE, LEAN_XSTICK };
typedef struct vec_lean_event { uint8_t role; int32_t in_us, out_us; } vec_lean_event;
typedef struct vec_lean { uint8_t style; int32_t duration_us; int first, count; } vec_lean;
#include "vectors/feel_vectors.inc"

static void test_swing_vectors(void)
{
    int cases = (int)(sizeof vec_swings / sizeof vec_swings[0]), worst = 0;
    for (int c = 0; c < cases; ++c)
        for (int i = 0; i < 9; ++i) {
            const int32_t *t = vec_swings[c].tick[i];
            int d = abs((int)sc_band_swing_tick(t[0], vec_swings[c].permille, 8) - t[1]);
            CHECK_MSG(d <= 1, "case %d tick %d", c, (int)t[0]);
            if (d > worst) worst = d;
        }
    printf("swing vectors: %d cases, worst difference %d tick\n", cases, worst);
}

static void test_swing_16(void)
{
    static const int32_t T[][3] = { /* percent, tick in, tick out */
        { 50, 240, 240 },  { 50, 717, 717 },
        { 66, 0, 0 },      { 66, 240, 316 },  { 66, 480, 480 },  { 66, 720, 796 },
        { 66, 120, 158 },  { 66, 360, 398 },  { 66, 960, 960 },  { 66, 4080, 4156 },
        { 75, 240, 360 },  { 75, 1200, 1320 }, { 60, 240, 288 }, { 60, 360, 384 },
    };
    for (size_t i = 0; i < sizeof T / sizeof T[0]; ++i)
        CHECK_MSG(sc_band_swing_tick(T[i][1], sc_band_swing_from_pct((uint8_t)T[i][0]), 16)
                  == T[i][2], "row %d", (int)i);
    /* The 8th off-beat moves on the 8th grid only. */
    CHECK(sc_band_swing_tick(480, 750, 8) == 720);
    CHECK(sc_band_swing_tick(480, 750, 16) == 480);
    CHECK(sc_band_swing_tick(240, 750, 0) == 360);
}

static void test_swing_properties(void)
{
    static const uint8_t grids[2] = { 8, 16 };
    for (int g = 0; g < 2; ++g)
        for (int pct = 50; pct <= 75; ++pct) {
            int r = sc_band_swing_from_pct((uint8_t)pct);
            int pair = grids[g] == 8 ? 960 : 480;
            bool ordered = true, fixed = true, inside = true, periodic = true;
            for (int t = -pair; t < 2 * pair; ++t) {
                int64_t a = sc_band_swing_tick(t, r, grids[g]);
                ordered = ordered && a <= sc_band_swing_tick(t + 1, r, grids[g]);
                fixed = fixed && (t % pair != 0 || a == t);
                inside = inside && a >= t && a <= t + pair / 4;
                periodic = periodic && sc_band_swing_tick(t + 3840, r, grids[g]) == a + 3840;
            }
            CHECK(ordered && fixed && inside && periodic);
        }
    CHECK(sc_band_swing_from_pct(0) == 500 && sc_band_swing_from_pct(50) == 500);
    CHECK(sc_band_swing_from_pct(67) == 670);
    CHECK(sc_band_swing_from_pct(75) == 750 && sc_band_swing_from_pct(255) == 750);

    int64_t tick = 480;
    int32_t len = 480;
    sc_band_swing_note(&tick, &len, 600, 8);
    CHECK(tick == 576 && len == 384);
    tick = 0; len = 480;
    sc_band_swing_note(&tick, &len, 600, 8);
    CHECK(tick == 0 && len == 576);
    tick = 481; len = 1;
    sc_band_swing_note(&tick, &len, 750, 8);
    CHECK(len >= 1);
}

static int lean_us(uint8_t style, uint8_t role)
{
    for (int i = 0; i < SC_BAND_LEAN_COUNT; ++i) {
        const sc_band_lean *l = &sc_band_leans[i];
        if (l->style == style)
            return role == LEAN_COMP ? l->comp_us : role == LEAN_BASS ? l->bass_us
                 : role == LEAN_SNARE ? l->snare_us : role == LEAN_XSTICK ? l->xstick_us : 0;
    }
    return 0;
}

static void test_lean(void)
{
    static const uint32_t rates[3] = { 48000, 44100, 32000 };
    int cases = (int)(sizeof vec_leans / sizeof vec_leans[0]);
    double worst = 0.0;
    for (int c = 0; c < cases; ++c)
        for (int i = 0; i < vec_leans[c].count; ++i) {
            const vec_lean_event *ev = &vec_lean_events[vec_leans[c].first + i];
            int us = lean_us(vec_leans[c].style, ev->role);
            CHECK(us % 1000 == 0); /* every table lean fits timing_ms */
            for (int k = 0; k < 3; ++k) {
                double f = rates[k] / 1e6;
                double got = ev->in_us * f + sc_band_lean_frames(us / 1000, rates[k]);
                /* The source also keeps events inside a one-pass chart. The core has no
                 * such edges (the loop wraps, anchors are held by the sequencer), so the
                 * test applies that limit to compare every event. */
                double hi = (vec_leans[c].duration_us - 20000) * f;
                if (us != 0) {
                    if (got > hi) got = hi;
                    if (got < 0.0) got = 0.0;
                }
                double d = fabs(got - ev->out_us * f);
                CHECK_MSG(d <= 1.0, "case %d event %d rate %u: %f", c, i, rates[k], d);
                if (d > worst) worst = d;
            }
        }
    printf("lean vectors: %d cases, worst difference %.3f frames\n", cases, worst);
    CHECK(sc_band_lean_frames(10, 48000) == 480 && sc_band_lean_frames(-5, 48000) == -240);
    CHECK(sc_band_lean_frames(5, 44100) == 221 && sc_band_lean_frames(-5, 44100) == -221);
    CHECK(sc_band_lean_frames(0, 48000) == 0 && sc_band_lean_frames(-128, 48000) == -6144);
}

int main(void)
{
    test_swing_vectors();
    test_swing_16();
    test_swing_properties();
    test_lean();
    return test_finish("test_band_feel");
}
