/* The drummer against reference hits for every groove, plus loop, fill, overlay, split,
 * variation and timing rules over all grooves. */
#include "test_util.h"

#include "band_drums.h"

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define BAR ((int64_t)SC_TICKS_PER_BAR_44)
#define CAP 4096

typedef struct vec_hit { int32_t tick; uint8_t voice; uint16_t level; uint8_t accent; } vec_hit;
typedef struct vec_drums {
    uint8_t groove, rotation, bars, swings; int32_t first, count;
} vec_drums;

#include "vectors/drum_vectors.inc"

static sc_note g_a[CAP], g_b[CAP];

static sc_band_drummer drummer(int groove, int64_t ticks)
{
    sc_band_drummer d;
    memset(&d, 0, sizeof d);
    d.groove = (uint8_t)groove;
    d.loop_ticks = ticks;
    d.seat = 5;
    d.seed = 1234;
    return d;
}

static bool same_note(const sc_note *a, const sc_note *b)
{
    return a->tick == b->tick && a->offset_frames == b->offset_frames &&
           a->length_ticks == b->length_ticks && a->velocity == b->velocity &&
           a->pitch == b->pitch && a->seat == b->seat && a->voice_index == b->voice_index &&
           a->voice_count == b->voice_count && a->accent == b->accent && a->flags == b->flags;
}

static bool same_notes(const sc_note *a, int na, const sc_note *b, int nb)
{
    if (na != nb)
        return false;
    for (int i = 0; i < na; ++i)
        if (!same_note(&a[i], &b[i]))
            return false;
    return true;
}

static int count_voice(const sc_note *n, int count, int voice, int64_t from, int64_t to)
{
    int c = 0;
    for (int i = 0; i < count; ++i)
        c += n[i].pitch == voice && n[i].tick >= from && n[i].tick < to;
    return c;
}

/* Every reference hit is there and nothing else. The reference rotates its overlays, so the
 * test pins each bar to the overlay the reference used. */
static void test_vectors(void)
{
    bool seen[SC_BAND_DRUM_COUNT] = { false };
    for (int c = 0; c < COUNT(k_vec_drums); ++c) {
        const vec_drums *v = &k_vec_drums[c];
        const sc_band_drum_groove *g = &sc_band_drum_grooves[v->groove];
        sc_band_drummer d = drummer(v->groove, v->bars * BAR);
        seen[v->groove] = true;
        CHECK(sc_band_drums_swings(v->groove) == (v->swings != 0));
        int n = 0;
        for (int bar = 0; bar < v->bars; ++bar) {
            if (g->overlay_count)
                d.overlay_pin = (uint8_t)((bar + v->rotation) % g->overlay_count + 1);
            n += sc_band_drums_notes(&d, bar * BAR, (bar + 1) * BAR, g_a + n, CAP - n);
        }
        CHECK_MSG(n == v->count, "%s: %d hits, expected %d", g->id, n, (int)v->count);
        for (int i = 0; i < v->count; ++i) {
            const vec_hit *h = &k_vec_hits[v->first + i];
            int found = 0;
            for (int k = 0; k < n; ++k)
                found += g_a[k].tick == h->tick && g_a[k].pitch == h->voice &&
                         g_a[k].velocity == (uint32_t)h->level * 65535u / 10000u &&
                         g_a[k].accent == h->accent;
            CHECK_MSG(found == 1, "%s: tick %d voice %d found %d times", g->id, (int)h->tick,
                      h->voice, found);
        }
    }
    for (int i = 0; i < SC_BAND_DRUM_COUNT; ++i)
        CHECK_MSG(seen[i], "no reference for %s", sc_band_drum_grooves[i].id);
}

/* Any split of the loop gives the notes of one call, in the same order, with variation on;
 * a second cycle is identical; note fields are in range. */
static void test_splits_and_repeat(void)
{
    static const int k_spans[] = { 1, 79, 80, 240, 241, 700, 3840, 5000 };
    for (int g = 0; g < SC_BAND_DRUM_COUNT; ++g) {
        for (int len = 1; len <= 17; len += 4) {
            /* the last length is not a whole number of bars */
            sc_band_drummer d = drummer(g, len * BAR - (len == 17 ? 3 * SC_TICKS_PER_16 : 0));
            d.human_pct = 100;
            d.flags = SC_BAND_DRUMS_CRASH_WRAP;
            int na = sc_band_drums_notes(&d, 0, d.loop_ticks, g_a, CAP);
            CHECK(na > 0 && na < CAP);
            for (int i = 0; i < na; ++i) {
                const sc_note *n = &g_a[i];
                CHECK(n->tick >= 0 && n->tick < d.loop_ticks && n->pitch < SC_BAND_DV_COUNT);
                CHECK(n->velocity > 0 && n->length_ticks > 0 && n->seat == 5 && n->accent <= 2);
                CHECK(((n->flags & SC_NOTE_ANCHOR) != 0) == (n->tick == 0));
                if (i > 0)
                    CHECK(n->tick >= g_a[i - 1].tick);
                for (int k = i - 1; k >= 0 && g_a[k].tick == n->tick; --k)
                    CHECK(g_a[k].pitch != n->pitch); /* one hit per voice and tick */
            }
            /* two cycles, each in its own spans, each against the single call */
            for (int s = 0; s < COUNT(k_spans); ++s) {
                int nb = 0;
                for (int64_t t = 0; t < d.loop_ticks; t += k_spans[s])
                    nb += sc_band_drums_notes(&d, t, t + k_spans[s] < d.loop_ticks
                                              ? t + k_spans[s] : d.loop_ticks, g_b + nb, CAP - nb);
                CHECK_MSG(same_notes(g_a, na, g_b, nb), "%s: %d bars in spans of %d",
                          sc_band_drum_grooves[g].id, len, k_spans[s]);
            }
        }
    }
}

/* The documented bound holds for every window of a 16th, and the buffer limit is kept. */
static void test_step_bound(void)
{
    int most = 0;
    for (int g = 0; g < SC_BAND_DRUM_COUNT; ++g) {
        int div_ok = 1;
        for (int i = 0; i < SC_BAND_DRUM_LANE_COUNT; ++i)
            div_ok &= SC_PPQ % sc_band_drum_lanes[i].div == 0 &&
                      SC_PPQ / sc_band_drum_lanes[i].div % 80 == 0;
        CHECK(div_ok); /* every lane is on the generator's 80-tick grid */
        sc_band_drummer d = drummer(g, 32 * BAR);
        d.flags = SC_BAND_DRUMS_CRASH_WRAP;
        for (int64_t t = 0; t < d.loop_ticks; t += 80) {
            int n = sc_band_drums_notes(&d, t, t + SC_TICKS_PER_16, g_a, CAP);
            if (n > most) most = n;
        }
        CHECK(sc_band_drums_notes(&d, 0, BAR, g_a, 3) == 3);
        CHECK(sc_band_drums_notes(&d, 0, BAR, g_a, 0) == 0);
    }
    CHECK(most <= SC_BAND_DRUM_MAX_PER_STEP);
    printf("most notes in a 16th step: %d\n", most);
}

/* A two-bar groove reads its bar from the loop bar; an odd loop restarts on bar one. */
static void test_two_bar(void)
{
    int tested = 0;
    for (int g = 0; g < SC_BAND_DRUM_COUNT; ++g) {
        if (sc_band_drum_grooves[g].bars != 2)
            continue;
        ++tested;
        sc_band_drummer d = drummer(g, 5 * BAR);
        int n0 = sc_band_drums_notes(&d, 0, BAR, g_a, CAP);
        int n1 = sc_band_drums_notes(&d, BAR, 2 * BAR, g_a + n0, CAP - n0);
        bool differ = n0 != n1;
        for (int i = 0; i < n0 && !differ; ++i)
            differ = g_a[i].tick + BAR != g_a[n0 + i].tick || g_a[i].pitch != g_a[n0 + i].pitch;
        CHECK(differ);
        for (int bar = 2; bar < 5; ++bar) {
            const sc_note *want = bar % 2 ? g_a + n0 : g_a;
            int nw = bar % 2 ? n1 : n0;
            int nb = sc_band_drums_notes(&d, bar * BAR, (bar + 1) * BAR, g_b, CAP);
            CHECK(nb == nw);
            for (int i = 0; i < nb && i < nw; ++i)
                CHECK(g_b[i].tick - bar * BAR == want[i].tick - (bar % 2) * BAR &&
                      g_b[i].pitch == want[i].pitch && g_b[i].velocity == want[i].velocity);
        }
        for (int bar = 0; bar < 32; ++bar)
            CHECK(!sc_band_drums_is_fill(&d, bar));
    }
    CHECK(tested == 3);
}

static void test_fills(void)
{
    /* default spacing: bar 8 of 16 and bar 16, each followed by a crash */
    sc_band_drummer d = drummer(SC_BAND_DRUM_straight_8th_rock, 16 * BAR);
    for (int bar = 0; bar < 20; ++bar)
        CHECK(sc_band_drums_is_fill(&d, bar) == (bar == 7 || bar == 15));
    CHECK(!sc_band_drums_is_fill(&d, -1));
    int n = sc_band_drums_notes(&d, 0, 16 * BAR, g_a, CAP);
    CHECK(count_voice(g_a, n, SC_BAND_DV_HH_CLOSED, 7 * BAR, 8 * BAR) == 0);
    CHECK(count_voice(g_a, n, SC_BAND_DV_HH_CLOSED, 6 * BAR, 7 * BAR) == 8);
    for (int v = SC_BAND_DV_TOM_LOW; v <= SC_BAND_DV_TOM_FLOOR; ++v) {
        CHECK(count_voice(g_a, n, v, 7 * BAR, 8 * BAR) >= 1);
        CHECK(count_voice(g_a, n, v, 0, 7 * BAR) == 0);
    }
    CHECK(count_voice(g_a, n, SC_BAND_DV_CRASH, 0, 16 * BAR) == 1);
    CHECK(count_voice(g_a, n, SC_BAND_DV_CRASH, 8 * BAR, 8 * BAR + 1) == 1);

    /* the crash of a fill in the last bar: dropped, or on beat one with the flag */
    d.flags = SC_BAND_DRUMS_CRASH_WRAP;
    n = sc_band_drums_notes(&d, 0, 16 * BAR, g_a, CAP);
    CHECK(count_voice(g_a, n, SC_BAND_DV_CRASH, 0, 1) == 1);
    CHECK(count_voice(g_a, n, SC_BAND_DV_CRASH, 0, 16 * BAR) == 2);
    d.loop_ticks = 10 * BAR; /* last bar is no fill: nothing to wrap */
    n = sc_band_drums_notes(&d, 0, 10 * BAR, g_a, CAP);
    CHECK(count_voice(g_a, n, SC_BAND_DV_CRASH, 0, 1) == 0);

    /* a bar the loop cuts short is never a fill; a loop shorter than the spacing has none */
    d.loop_ticks = 8 * BAR - SC_TICKS_PER_16;
    CHECK(!sc_band_drums_is_fill(&d, 7));
    d.loop_ticks = 4 * BAR;
    for (int bar = 0; bar < 4; ++bar)
        CHECK(!sc_band_drums_is_fill(&d, bar));

    /* a groove's own spacing, and one crash only where the groove also writes one */
    d = drummer(SC_BAND_DRUM_jazz_swing, 24 * BAR);
    CHECK(sc_band_drums_is_fill(&d, 11) && !sc_band_drums_is_fill(&d, 7));
    d = drummer(SC_BAND_DRUM_metal_drive, 16 * BAR);
    n = sc_band_drums_notes(&d, 8 * BAR, 8 * BAR + 1, g_a, CAP);
    CHECK(count_voice(g_a, n, SC_BAND_DV_CRASH, 8 * BAR, 9 * BAR) == 1);
    CHECK(g_a[0].pitch == SC_BAND_DV_CRASH && g_a[0].accent == 2);
}

/* Overlays: all of them turn up, neighbours differ (also at the wrap), seeds differ. */
static void test_overlays(void)
{
    int seen[4] = { 0 }, seeds_differ = 0;
    for (uint32_t seed = 0; seed < 200; ++seed) {
        for (int bars = 1; bars <= 32; ++bars) {
            sc_band_drummer d = drummer(SC_BAND_DRUM_jazz_swing, bars * BAR);
            d.seed = seed;
            for (int bar = 0; bar < bars; ++bar) {
                int o = sc_band_drums_overlay(&d, bar);
                CHECK(o >= 0 && o < 4);
                if (o >= 0 && o < 4) ++seen[o];
                if (bars > 1)
                    CHECK(o != sc_band_drums_overlay(&d, (bar + 1) % bars));
            }
            sc_band_drummer e = d;
            e.seed = seed + 1;
            seeds_differ += sc_band_drums_overlay(&d, 0) != sc_band_drums_overlay(&e, 0);
        }
    }
    int total = seen[0] + seen[1] + seen[2] + seen[3];
    for (int i = 0; i < 4; ++i)
        CHECK_MSG(seen[i] > total / 5 && seen[i] < total * 3 / 10, "overlay %d: %d of %d", i,
                  seen[i], total);
    CHECK(seeds_differ > 0);
    sc_band_drummer d = drummer(SC_BAND_DRUM_jazz_swing, 4 * BAR);
    d.overlay_pin = 3;
    CHECK(sc_band_drums_overlay(&d, 2) == 2);
    d.groove = SC_BAND_DRUM_bossa;
    CHECK(sc_band_drums_overlay(&d, 2) == 0);
}

/* A pedal hat ends an open hat too. No groove in the tables has both, so the groove here is
 * hand-made: one lane, the table's pedal lane (beats 2 and 4). */
static void test_pedal_chokes_open_hat(void)
{
    int lane = 0;
    while (lane < SC_BAND_DRUM_LANE_COUNT &&
           sc_band_drum_lanes[lane].voice != SC_BAND_DV_HH_PEDAL)
        ++lane;
    CHECK(lane < SC_BAND_DRUM_LANE_COUNT);
    sc_band_drum_groove g;
    memset(&g, 0, sizeof g);
    g.lane_offset = (uint16_t)lane;
    g.lane_count = 1;
    CHECK(sc_band_drums_open_hat_ticks(&g, 0) == SC_PPQ);             /* to beat 2 */
    CHECK(sc_band_drums_open_hat_ticks(&g, 3 * 320) == 2 * SC_PPQ);   /* beat 2 to beat 4 */
    CHECK(sc_band_drums_open_hat_ticks(&g, 10 * 320) == 5 * 320);     /* over the bar line */
    g.lane_count = 0; /* no hats at all: one bar */
    CHECK(sc_band_drums_open_hat_ticks(&g, 0) == BAR);
}

/* Open hats last until the next hat; variation stays in its bounds; timing. */
static void test_length_and_feel(void)
{
    sc_band_drummer d = drummer(SC_BAND_DRUM_four_on_floor, 4 * BAR);
    int n = sc_band_drums_notes(&d, 0, 4 * BAR, g_a, CAP), open = 0;
    for (int i = 0; i < n; ++i)
        if (g_a[i].pitch == SC_BAND_DV_HH_OPEN) {
            ++open;
            CHECK(g_a[i].length_ticks == SC_PPQ / 2);
        }
    CHECK(open == 16);

    for (int g = 0; g < SC_BAND_DRUM_COUNT; ++g) {
        d = drummer(g, 16 * BAR);
        n = sc_band_drums_notes(&d, 0, d.loop_ticks, g_a, CAP);
        d.human_pct = 100;
        int m = sc_band_drums_notes(&d, 0, d.loop_ticks, g_b, CAP);
        CHECK(m == n);
        int moved = 0, early = 0, late = 0;
        for (int i = 0; i < n && i < m; ++i) {
            int dv = (int)g_b[i].velocity - (int)g_a[i].velocity;
            int bound = (g_a[i].accent == 2 || (g_a[i].flags & SC_NOTE_GHOST) ? 500 : 800) *
                            65535 / 10000 + 1;
            CHECK(g_a[i].tick == g_b[i].tick && g_a[i].pitch == g_b[i].pitch);
            CHECK(dv >= -bound && dv <= bound);
            if (g_b[i].flags & SC_NOTE_GHOST)
                CHECK(g_b[i].velocity >= 65535 / 4);
            int32_t us = sc_band_drums_offset_us(&d, &g_b[i]);
            CHECK(us >= -8000 && us <= 8000);
            CHECK(us == 0 || g_b[i].tick != 0);
            moved += dv != 0;
            early += us < 0;
            late += us > 0;
        }
        CHECK(moved > n / 2 && early > n / 4 && late > n / 4);
    }

    /* lean only, on the two backbeat voices */
    d = drummer(SC_BAND_DRUM_country_backbeat, 8 * BAR);
    sc_band_drums_set_lean(&d, SC_BAND_STYLE_country);
    CHECK(d.snare_us == 13000 && d.xstick_us == 13000);
    n = sc_band_drums_notes(&d, 0, 8 * BAR, g_a, CAP);
    sc_band_drums_apply_timing(&d, g_a, n, 48000);
    for (int i = 0; i < n; ++i) {
        bool back = g_a[i].pitch == SC_BAND_DV_SNARE || g_a[i].pitch == SC_BAND_DV_XSTICK;
        CHECK(g_a[i].offset_frames == (back ? 624 : 0));
    }
    d.snare_us = -5000; /* an anchor is never early */
    sc_note one = { 0, 0, 240, 1, SC_BAND_DV_SNARE, 5, 0, 1, 2, SC_NOTE_ANCHOR };
    CHECK(sc_band_drums_offset_us(&d, &one) == 0);
    sc_band_drums_set_lean(&d, SC_BAND_STYLE_metal);
    CHECK(d.snare_us == 0 && d.xstick_us == 0);
}

static void test_bad_input(void)
{
    sc_band_drummer d = drummer(SC_BAND_NONE, 4 * BAR);
    CHECK(sc_band_drums_notes(&d, 0, 4 * BAR, g_a, CAP) == 0);
    CHECK(!sc_band_drums_swings(SC_BAND_NONE) && !sc_band_drums_swings(-1));
    d = drummer(SC_BAND_DRUM_bossa, 0);
    CHECK(sc_band_drums_notes(&d, 0, BAR, g_a, CAP) == 0);
    d.loop_ticks = BAR;
    CHECK(sc_band_drums_notes(&d, BAR, 2 * BAR, g_a, CAP) == 0);
    CHECK(sc_band_drums_notes(&d, 240, 240, g_a, CAP) == 0);
    int n = sc_band_drums_notes(&d, -BAR, 9 * BAR, g_a, CAP);
    CHECK(n > 0 && g_a[n - 1].tick < BAR);
    d.loop_ticks = INT64_MAX; /* clamped to the longest loop */
    n = sc_band_drums_notes(&d, 0, INT64_MAX, g_a, CAP);
    CHECK(n > 0 && n < CAP && g_a[n - 1].tick < SC_MAX_LOOP_BARS * BAR);
}

int main(void)
{
    test_vectors();
    test_splits_and_repeat();
    test_step_bound();
    test_two_bar();
    test_fills();
    test_overlays();
    test_length_and_feel();
    test_pedal_chokes_open_hat();
    test_bad_input();
    return test_finish("test_band_drums");
}
