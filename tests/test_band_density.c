/* Density: what the drummer's two hands and two feet play in each tier of every groove. */
#include "band_drums.h"
#include "band_plan.h"
#include "band_takes.h"
#include "test_util.h"

#include <string.h>

#define BAR SC_TICKS_PER_BAR_44
#define CAP 4096 /* the longest loop with a stroke everywhere */
#define FIRST_STAGE (SC_BAND_DRUM_afrobeat + 1)

static sc_note g_n[SC_BAND_TIER_COUNT][CAP];

static bool is_foot(int v) { return v == SC_BAND_DV_KICK || v == SC_BAND_DV_HH_PEDAL; }
/* The strokes of the drummer's hands at n[i]'s tick. Percussion has a player of its own, and a clap with
 * a snare or a cross-stick is one stroke. */
static int hands_at(const sc_note *n, int i, int count)
{
    int hands = 0, clap = 0, backbeat = 0;
    const int64_t tick = n[i].tick;
    for (; i < count && n[i].tick == tick; ++i) {
        clap += n[i].pitch == SC_BAND_DV_CLAP;
        backbeat += n[i].pitch == SC_BAND_DV_SNARE || n[i].pitch == SC_BAND_DV_XSTICK;
        hands += !is_foot(n[i].pitch) && !SC_BAND_IS_PERC(n[i].pitch);
    }
    return hands - (clap && backbeat);
}

static bool is_hat(int v) { return v == SC_BAND_DV_HH_CLOSED || v == SC_BAND_DV_HH_OPEN; }

/* One line per rule a tick breaks. `strict`: one of the newer grooves; the first ones have an open
 * and a closed hat on one tick here and there. */
static void check_limbs(const char *id, int tier, const sc_note *n, int count, bool strict)
{
    int64_t kick[3] = { -9999, -9999, -9999 };
    const sc_band_drum_groove *g = NULL;
    for (int i = 0; i < SC_BAND_DRUM_COUNT; ++i)
        if (!strcmp(sc_band_drum_grooves[i].id, id))
            g = &sc_band_drum_grooves[i];
    for (int i = 0; i < count;) {
        const int hands = hands_at(n, i, count);
        int feet = 0, hats = 0, open = 0, pedal = 0, k = i;
        for (; k < count && n[k].tick == n[i].tick; ++k) {
            const int v = n[k].pitch;
            feet += is_foot(v);
            hats += is_hat(v);
            open += v == SC_BAND_DV_HH_OPEN;
            pedal += v == SC_BAND_DV_HH_PEDAL;
            for (int j = i; j < k; ++j)
                CHECK_MSG(n[j].pitch != v, "%s tier %d tick %d: voice %d twice", id, tier,
                          (int)n[i].tick, v);
            if (v == SC_BAND_DV_KICK) {
                kick[0] = kick[1];
                kick[1] = kick[2];
                kick[2] = n[k].tick;
                CHECK_MSG(!strict || (sc_band_drum_infos[g - sc_band_drum_grooves].flags &
                                      SC_BAND_INFO_TWO_KICKS) ||
                              kick[2] - kick[0] > 2 * SC_TICKS_PER_16,
                          "%s tier %d tick %d: three kicks in a row", id, tier, (int)n[k].tick);
            }
        }
        CHECK_MSG(hands <= (strict ? 2 : 3) && feet <= 2, "%s tier %d tick %d: %d hands, %d feet",
                  id, tier, (int)n[i].tick, hands, feet);
        CHECK_MSG(!strict || (hats <= 1 && !(pedal && hats) && open <= 1),
                  "%s tier %d tick %d: hats", id, tier, (int)n[i].tick);
        i = k;
    }
}

static bool same_strokes(const sc_note *a, int na, const sc_note *b, int nb)
{
    if (na != nb)
        return false;
    for (int i = 0; i < na; ++i)
        if (a[i].tick != b[i].tick || a[i].pitch != b[i].pitch || a[i].accent != b[i].accent)
            return false;
    return true;
}

static void test_every_groove(void)
{
    int tiered = 0, plain_ones = 0;
    for (int g = 0; g < SC_BAND_DRUM_COUNT; ++g) {
        const sc_band_drum_groove *gr = &sc_band_drum_grooves[g];
        const sc_band_drum_info *info = &sc_band_drum_infos[g];
        const bool varies = info->flags & SC_BAND_INFO_TIERED;
        int count[SC_BAND_TIER_COUNT];
        sc_band_drummer d;
        memset(&d, 0, sizeof d);
        d.groove = (uint8_t)g;
        d.loop_ticks = gr->bars * BAR;
        d.overlay_pin = 1; /* the groove alone */
        sc_note plain[CAP];
        const int plain_count = sc_band_drums_notes(&d, 0, d.loop_ticks, plain, CAP);
        for (int t = 0; t < SC_BAND_TIER_COUNT; ++t) {
            d.density = (uint8_t)(t + 1);
            count[t] = sc_band_drums_notes(&d, 0, d.loop_ticks, g_n[t], CAP);
            CHECK_MSG(count[t] > 0, "%s is silent in tier %d", gr->id, t);
            check_limbs(gr->id, t, g_n[t], count[t], g >= FIRST_STAGE);
        }
        CHECK(same_strokes(plain, plain_count, g_n[1], count[1])); /* no density: the groove tier */
        tiered += varies;
        plain_ones += (info->flags & SC_BAND_INFO_PLAIN) && !varies;
        for (int t = 1; t < SC_BAND_TIER_COUNT; ++t)
            CHECK_MSG(same_strokes(g_n[t - 1], count[t - 1], g_n[t], count[t]) != varies,
                      "%s: tiers %d and %d", gr->id, t - 1, t);
        CHECK_MSG(!varies || count[0] <= count[2], "%s thins out upward", gr->id);
    }
    /* every new one but the plain drummers with one part, twelve of the first */
    CHECK(tiered == 12 + SC_BAND_DRUM_COUNT - FIRST_STAGE - plain_ones);
}

/* With the moves and overlays of a take on top the limbs still suffice, in every tier. */
static void test_takes(void)
{
    static sc_band_plan plan;
    for (int g = 0; g < SC_BAND_DRUM_COUNT; ++g)
        for (int t = 0; t < SC_BAND_TIER_COUNT; ++t)
            for (uint32_t take = 0; take < 3; ++take) {
                sc_song s;
                sc_song_demo(&s);
                const int seat = SC_SEAT_DRUMS;
                memset(&s.seats[seat].feel, 0, sizeof s.seats[seat].feel);
                s.seats[seat].role = SC_SEAT_DRUMS;
                s.seats[seat].enabled = 1;
                s.seats[seat].feel.pattern = (uint8_t)(g + 1);
                s.seats[seat].feel.busy = t == 0 ? 17 : t == 1 ? 50 : 84;
                s.seats[seat].take_seed ^= take * 0x9e3779b9u;
                sc_song_compile(&s);
                sc_band_plan_build(&plan, &s);
                const sc_band_seat_plan *sp = &plan.seat[seat];
                CHECK(sp->play == SC_BAND_PLAY_DRUMS && sc_band_drummer_tier(&sp->drummer) == t);
                const int n = sc_band_drums_notes_edited(&sp->drummer, &sp->take.drums, 0,
                                                         plan.tl.total_ticks, g_n[0], CAP);
                int kicks = 0;
                int64_t last = -9999;
                for (int i = 0; i < n; ++i) {
                    const int hands = hands_at(g_n[0], i, n);
                    CHECK_MSG(hands <= (g >= FIRST_STAGE ? 2 : 3),
                              "%s tier %d take %u tick %d: %d hands", sc_band_drum_grooves[g].id,
                              t, (unsigned)take, (int)g_n[0][i].tick, hands);
                    if (g_n[0][i].pitch != SC_BAND_DV_KICK)
                        continue;
                    kicks = g_n[0][i].tick - last == SC_TICKS_PER_16 ? kicks + 1 : 1;
                    last = g_n[0][i].tick;
                    CHECK_MSG(kicks < 3 || t == SC_BAND_TIER_GROOVE ||
                                  (sc_band_drum_infos[g].flags & SC_BAND_INFO_TWO_KICKS) ||
                                  g == SC_BAND_DRUM_metal_double_kick || g == SC_BAND_DRUM_metal_drive,
                              "%s tier %d take %u: three kicks in a row",
                              sc_band_drum_grooves[g].id, t, (unsigned)take);
                }
            }
}

/* In loops long enough for fills the crash a fill lands on takes one of the two hands. */
static void test_landings(void)
{
    static sc_band_drum_edits edits;
    int crashes = 0;
    for (int g = 0; g < SC_BAND_DRUM_COUNT; ++g)
        for (int t = 0; t < SC_BAND_TIER_COUNT; ++t)
            for (int bars = 8; bars <= 16; bars += 4)
                for (uint32_t take = 0; take < 3; ++take) {
                    sc_band_drummer d;
                    memset(&d, 0, sizeof d);
                    d.groove = (uint8_t)g;
                    d.density = (uint8_t)(t + 1);
                    d.loop_ticks = bars * BAR;
                    d.seed = take * 0x9e3779b9u;
                    d.flags = SC_BAND_DRUMS_CRASH_WRAP;
                    sc_band_take_drums(&edits, &d);
                    const int n = sc_band_drums_notes_edited(&d, &edits, 0, d.loop_ticks, g_n[0], CAP);
                    CHECK(n < CAP);
                    for (int i = 0, k; i < n; i = k) {
                        const int hands = hands_at(g_n[0], i, n);
                        for (k = i; k < n && g_n[0][k].tick == g_n[0][i].tick; ++k) {
                            crashes += g >= FIRST_STAGE && g_n[0][k].pitch == SC_BAND_DV_CRASH;
                        }
                        CHECK_MSG(hands <= (g >= FIRST_STAGE ? 2 : 3),
                                  "%s tier %d, %d bars, take %u tick %d: %d hands",
                                  sc_band_drum_grooves[g].id, t, bars, (unsigned)take,
                                  (int)g_n[0][i].tick, hands);
                    }
                }
    CHECK(crashes > 0);
}

/* A drummer whose tiers differ in strokes differs less in loudness. */
static void test_levels(void)
{
    static sc_band_plan plan;
    for (int marked = 0; marked < 2; ++marked) {
        uint32_t kick[SC_BAND_TIER_COUNT] = { 0 };
        for (int t = 0; t < SC_BAND_TIER_COUNT; ++t) {
            sc_song s;
            sc_song_demo(&s);
            sc_seat *st = &s.seats[SC_SEAT_DRUMS];
            st->role = SC_SEAT_DRUMS;
            st->enabled = 1;
            st->feel.pattern = (uint8_t)((marked ? SC_BAND_DRUM_gospel_pocket
                                                 : SC_BAND_DRUM_straight_8th_rock) + 1);
            st->feel.busy = t == 0 ? 17 : t == 1 ? 50 : 84;
            st->feel.loose_ms = 0; /* no variation: the bare level */
            sc_song_compile(&s);
            sc_band_plan_build(&plan, &s);
            const int n = sc_band_seat_notes(&plan, &s, SC_SEAT_DRUMS, 0, BAR, 48000, g_n[0], CAP);
            for (int i = 0; i < n; ++i)
                if (g_n[0][i].tick == 0 && g_n[0][i].pitch == SC_BAND_DV_KICK)
                    kick[t] = g_n[0][i].velocity;
        }
        const double low = 100.0 * kick[0] / kick[1];
        CHECK_MSG(fabs(low - (marked ? 94.0 : 85.0)) < 0.1, "sparse plays at %.1f %%", low);
        CHECK(kick[2] >= kick[1]);
    }
}

int main(void)
{
    test_every_groove();
    test_takes();
    test_landings();
    test_levels();
    return test_finish("test_band_density");
}
