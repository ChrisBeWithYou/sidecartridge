/* A chord that starts between the beats lands as one hit in a triplet feel: the bass, the chords
 * and the pad start it on the same tick, whatever grid their parts are written on. A push may put it
 * there, or the lengths of the chords before it. */
#include "band_plan.h"
#include "sc_internal.h"
#include "test_util.h"

#include <string.h>

#define CAP 1024
#define STEP_MAX 64
#define BARS 4
#define RATE 32000u

typedef struct notes { sc_note v[CAP]; int n; } notes;
static sc_band_plan g_plan;
static notes g_pad, g_part, g_plain, g_even;

static void collect(const sc_song *s, int seat, notes *out)
{
    sc_note n[STEP_MAX];
    out->n = 0;
    for (int64_t t = 0; t < sc__song_total_ticks(s); t += SC_TICKS_PER_16) {
        const int c = sc_band_seat_notes(&g_plan, s, seat, t, t + SC_TICKS_PER_16, 48000, n, STEP_MAX);
        for (int i = 0; i < c && out->n < CAP; ++i)
            out->v[out->n++] = n[i];
    }
}

static int starts(const notes *n, int64_t tick)
{
    int k = 0;
    for (int i = 0; i < n->n; ++i)
        k += n->v[i].tick == tick;
    return k;
}

/* Bass, chords and pad on shuffled 8ths. `bass` and `comp`: table entries, or -1 for the style's. */
static void band(sc_song *s, int bass, int comp, uint8_t busy, bool ease, float bpm)
{
    sc_song_demo(s);
    CHECK(sc_song_apply_style(s, SC_BAND_STYLE_blues, 0, SC_TIER_GROOVE, false));
    CHECK(sc_song_seat_player(s, SC_SEAT_SECTION, SC_SEAT_SECTION, SC_BAND_STYLE_blues, SC_TIER_GROOVE));
    s->chord_count = BARS;
    for (int i = 0; i < BARS; ++i) {
        s->chords[i].length_16ths = 16;
        s->chords[i].push = SC_PUSH_NONE;
    }
    if (bass >= 0)
        s->seats[SC_SEAT_BASS].feel.pattern = (uint8_t)(bass + 1);
    if (comp >= 0)
        s->seats[SC_SEAT_CHORDS].feel.pattern = (uint8_t)(comp + 1);
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        s->seats[i].feel.busy = busy;
        s->seats[i].feel.length_pct = 100;
    }
    s->swing_pct = 67;
    s->swing_grid = 8;
    s->swing_ease = ease;
    s->tempo_bpm = bpm;
    sc_song_compile(s);
}

/* Pushes chord `at` and compares the seat with the pad. Returns whether the part strikes there. */
static bool one_hit(const char *id, sc_song *s, int seat, int at, sc_push push)
{
    const int64_t total = sc__song_total_ticks(s), slot = at * (int64_t)SC_TICKS_PER_BAR;
    const int64_t raw = (slot + total - sc_push_ticks(push)) % total;
    sc_band_plan_build(&g_plan, s);
    collect(s, seat, &g_plain);
    s->chords[at].push = (uint8_t)push;
    sc_song_compile(s);
    sc_band_plan_build(&g_plan, s);
    collect(s, seat, &g_part);
    collect(s, SC_SEAT_SECTION, &g_pad);
    s->chords[at].push = SC_PUSH_NONE;
    sc_song_compile(s);

    int64_t hit = -1; /* the pad starts nothing else in the last beat before the slot */
    for (int i = 0; i < g_pad.n; ++i)
        if (g_pad.v[i].tick >= (slot + total - SC_PPQ) % total && g_pad.v[i].tick < (slot ? slot : total))
            hit = g_pad.v[i].tick;
    CHECK_MSG(hit > raw, "%s: the pad does not swing", id);
    if (!starts(&g_plain, slot)) /* nothing on the chord's beat, so nothing to push */
        return false;
    CHECK_MSG(starts(&g_part, hit) > 0 && !starts(&g_part, raw),
              "%s, chord %d pushed by %d: %d notes with the pad, %d ahead of it", id, at,
              (int)sc_push_ticks(push), starts(&g_part, hit), starts(&g_part, raw));
    for (int i = 0; i < g_part.n; ++i) { /* the chord before is held up to it, never cut early */
        const int64_t end = g_part.v[i].tick + g_part.v[i].length_ticks;
        CHECK_MSG(end != raw && end != raw + total, "%s, chord %d: a note stops at the straight place", id, at);
    }
    return true;
}

static bool all_pushes(const char *id, sc_song *s, int seat)
{
    int struck = 0;
    for (int at = 0; at < BARS; ++at) /* chord 0 is pushed across the loop's seam */
        for (int k = 0; k < 2; ++k)
            struck += one_hit(id, s, seat, at, k ? SC_PUSH_16TH : SC_PUSH_8TH);
    return struck > 0;
}

/* The same for every chord that starts off the beat in this song. Without swing all parts play where
 * they are written: that tells which starts the part strikes and which pad note belongs to them. */
static bool odd_starts(const char *id, const sc_song *s, int seat)
{
    sc_song even = *s;
    int struck = 0;
    even.swing_pct = 50;
    even.swing_ease = 0;
    sc_band_plan_build(&g_plan, &even);
    collect(&even, seat, &g_plain);
    collect(&even, SC_SEAT_SECTION, &g_even);
    sc_band_plan_build(&g_plan, s);
    collect(s, seat, &g_part);
    collect(s, SC_SEAT_SECTION, &g_pad);
    CHECK(g_even.n == g_pad.n && g_plain.n == g_part.n);
    for (int i = 0; i < g_pad.n; ++i) {
        const int64_t raw = g_even.v[i].tick, hit = g_pad.v[i].tick;
        if (raw % SC_PPQ == 0 || (i > 0 && raw == g_even.v[i - 1].tick))
            continue;
        CHECK_MSG(hit > raw, "%s: the pad does not swing", id);
        for (int k = 0; k < g_part.n; ++k) {
            const int64_t end = g_part.v[k].tick + g_part.v[k].length_ticks;
            CHECK_MSG(end != raw, "%s: a note stops at %d, the next chord starts at %d", id, (int)end, (int)hit);
            CHECK_MSG(g_part.v[k].length_ticks >= SC_PPQ / 12, "%s: a note of %d ticks", id,
                      (int)g_part.v[k].length_ticks);
            CHECK_MSG(g_part.v[k].tick >= hit || end <= hit, "%s: a note rings into the next chord", id);
        }
        if (!starts(&g_plain, raw))
            continue;
        ++struck;
        CHECK_MSG(starts(&g_part, hit) == starts(&g_plain, raw) && !starts(&g_part, raw),
                  "%s, lengths %d %d %d %d: chord at %d, pad at %d", id, s->chords[0].length_16ths,
                  s->chords[1].length_16ths, s->chords[2].length_16ths, s->chords[3].length_16ths,
                  (int)raw, (int)hit);
    }
    return struck > 0;
}

static bool all_lengths(const char *id, sc_song *s, int seat)
{
    static const uint8_t len[][BARS] = {
        { 6, 6, 4, 16 }, { 12, 4, 6, 10 }, { 6, 10, 16, 16 }, { 14, 2, 16, 16 }, { 10, 2, 4, 16 },
        { 3, 13, 15, 1 }, { 16, 16, 10, 6 }, /* the last chord runs to the seam */
        { 16, 16, 16, 6 } };                 /* and here the loop ends between two beats */
    int struck = 0;
    for (size_t l = 0; l < sizeof len / sizeof len[0]; ++l)
        for (int push = 0; push < 2; ++push) { /* chord 0 is then also pushed across the seam */
            for (int i = 0; i < BARS; ++i) {
                s->chords[i].length_16ths = len[l][i];
                s->chords[i].push = i == 0 && push ? SC_PUSH_16TH : SC_PUSH_NONE;
            }
            sc_song_compile(s);
            struck += odd_starts(id, s, seat);
        }
    return struck > 0;
}

static void test_every_triplet_part(void)
{
    static const uint8_t busy[4] = { SC_BUSY_BARE, 17, 50, 84 };
    int basses = 0, comps = 0, struck = 0;
    sc_song s;
    for (int e = 0; e < 2; ++e) /* also where the swing evens out at speed */
        for (int t = 0; t < 4; ++t) {
            for (int b = 0; b < SC_BAND_BASS_COUNT; ++b)
                if (sc_band_bass_figures[b].div == 3 &&
                    sc_band_bass_figures[b].generator == SC_BAND_GEN_PATTERN) {
                    band(&s, b, -1, busy[t], e != 0, e ? 200.0f : 100.0f);
                    CHECK_MSG(all_pushes(sc_band_bass_figures[b].id, &s, SC_SEAT_BASS),
                              "%s never strikes a chord", sc_band_bass_figures[b].id);
                    CHECK(all_lengths(sc_band_bass_figures[b].id, &s, SC_SEAT_BASS));
                    ++basses;
                }
            for (int c = 0; c < SC_BAND_COMP_COUNT; ++c)
                if (sc_band_comp_patterns[c].div == 3) {
                    band(&s, -1, c, busy[t], e != 0, e ? 200.0f : 100.0f);
                    /* some rest on the first beat; held in the bare band, they all strike it */
                    const bool on_one = all_pushes(sc_band_comp_patterns[c].id, &s, SC_SEAT_CHORDS);
                    CHECK_MSG(on_one || t > 0, "%s never strikes a chord", sc_band_comp_patterns[c].id);
                    struck += on_one && t > 0;
                    CHECK(all_lengths(sc_band_comp_patterns[c].id, &s, SC_SEAT_CHORDS) == on_one);
                    ++comps;
                }
        }
    printf("push: %d triplet bass figures, %d triplet chord patterns, %d of them on the one\n",
           basses / 8, comps / 8, struck / 6);
    CHECK(basses / 8 == 9 && struck > 0);
}

/* The loop still repeats exactly with a chord pushed across its seam, or starting off the beat. */
static void test_loop_exact(void)
{
    static const int style[3] = { SC_BAND_STYLE_blues, SC_BAND_STYLE_gospel, SC_BAND_STYLE_funk };
    static const int feel[3] = { 1, 2, 3 };
    for (int at = 0; at < 6; ++at) {
        const int i = at / 2;
        sc_song s;
        sc_song_demo(&s);
        CHECK(sc_song_apply_style(&s, style[i], feel[i], SC_TIER_GROOVE, false));
        s.chord_count = 2;
        for (int k = 0; k < 2; ++k) {
            s.chords[k].length_16ths = (uint8_t)(at % 2 ? 22 - 12 * k : 16); /* 22 and 10 */
            s.chords[k].push = at % 2 ? SC_PUSH_NONE : SC_PUSH_8TH;
        }
        s.tempo_bpm = 180.0f;
        sc_song_compile(&s);
        const size_t loop = (size_t)sc_song_loop_frames(&s, RATE);
        test_engine t = te_make(RATE, 256u);
        te_post_song(&t, &s);
        te_post(&t, SC_CMD_PLAY);
        float *x = te_render(&t, 3 * loop, 256);
        te_free(&t);
        CHECK_MSG(!memcmp(x + 2 * loop, x + 4 * loop, 2 * loop * sizeof(float)), "%s feel %d: the loop changes",
                  sc_style_id(style[i]), feel[i]);
        free(x);
    }
}

int main(void)
{
    test_every_triplet_part();
    test_loop_exact();
    return test_finish("test_band_push");
}
