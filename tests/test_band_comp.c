/* Comp cells against reference velocities and hits, plus the rules that are this engine's
 * own: two-bar patterns on the loop bar, held chords, pushes across the seam, variant
 * picks and splits. */
#include "test_util.h"

#include "band_comp.h"
#include "band_voicing.h"

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define BAR SC_TICKS_PER_BAR_44
#define CAP 1024
#define MIN_LEN 115 /* 60 ms at 120 BPM, the tempo of the reference data */

typedef struct vec_vel { uint8_t step, k, div, beats, pct; } vec_vel;
typedef struct vec_comp { uint8_t pattern, lift, keys; int first, count; } vec_comp;
typedef struct vec_bar {
    uint8_t root; sc_band_voicing iv, voicing; uint8_t variant; int first, count;
} vec_bar;
typedef struct vec_hit { int32_t tick, end; uint8_t artic, pct; sc_band_voicing notes; } vec_hit;

#include "vectors/comp_vectors.inc"

static sc_band_comp_hit g_a[CAP], g_b[CAP];

static void song_of(sc_song *s, int chords, uint16_t len16)
{
    sc_song_demo(s);
    s->chord_count = (uint8_t)chords;
    for (int i = 0; i < chords; ++i) {
        s->chords[i] = s->chords[0];
        s->chords[i].length_16ths = len16;
    }
}

static int all_hits(const sc_band_timeline *tl, uint8_t pattern, const uint8_t *variant,
                    sc_band_comp_hit *out)
{
    return sc_band_comp_hits(tl, pattern, variant, MIN_LEN, 0, tl->total_ticks, out, CAP);
}

static void test_velocity(void)
{
    for (int i = 0; i < COUNT(k_vec_vel); ++i) {
        const vec_vel *v = &k_vec_vel[i];
        int got = sc_band_comp_vel_pct(v->step, v->k, v->div, v->beats);
        CHECK_MSG(got == v->pct, "row %d: %d, want %d", i, got, v->pct);
    }
}

/* The reference restarts a two-bar pattern at every chord, so under one-bar chords it only
 * ever plays the first bar. Here the bar comes from the loop on purpose: odd bars play the
 * pattern's second bar and are checked against the table in test_two_bar(). */
static void test_hits(void)
{
    int compared = 0, skipped = 0;
    for (int c = 0; c < COUNT(k_vec_comp); ++c) {
        const vec_comp *v = &k_vec_comp[c];
        const char *id = sc_band_comp_patterns[v->pattern].id;
        sc_song s;
        sc_band_timeline tl;
        uint8_t variant[SC_MAX_LOOP_BARS] = { 0 };
        song_of(&s, v->count, 16);
        sc_band_timeline_build(&tl, &s);
        for (int b = 0; b < v->count; ++b)
            variant[b] = k_vec_bars[v->first + b].variant;
        for (int b = 0; b < v->count; ++b) {
            const vec_bar *vb = &k_vec_bars[v->first + b];
            if (sc_band_comp_patterns[v->pattern].bars == 2 && b % 2 == 1) {
                ++skipped;
                continue;
            }
            int n = sc_band_comp_hits(&tl, v->pattern, variant, MIN_LEN, b * BAR,
                                      (b + 1) * BAR, g_a, CAP);
            CHECK_MSG(n == vb->count, "%s bar %d: %d hits, want %d", id, b, n, vb->count);
            for (int i = 0; i < n && i < vb->count; ++i) {
                const vec_hit *h = &k_vec_hits[vb->first + i];
                CHECK_MSG(g_a[i].tick == h->tick && g_a[i].tick + g_a[i].length == h->end &&
                          g_a[i].artic == h->artic && g_a[i].vel_pct == h->pct && g_a[i].slot == b,
                          "%s bar %d hit %d: %d..%d at %d%%, want %d..%d at %d%%", id, b, i,
                          (int)g_a[i].tick, (int)(g_a[i].tick + g_a[i].length), g_a[i].vel_pct,
                          (int)h->tick, (int)h->end, h->pct);
                sc_band_voicing got;
                if (v->keys)
                    sc_band_voice_keys(vb->root, vb->iv.midi, vb->iv.count, b, &got);
                else
                    sc_band_comp_target(g_a[i].target, &vb->voicing, vb->root, vb->iv.midi,
                                        vb->iv.count, v->lift != 0, &got);
                CHECK_MSG(got.count == h->notes.count &&
                          !memcmp(got.midi, h->notes.midi, got.count), "%s bar %d hit %d notes",
                          id, b, i);
                ++compared;
            }
        }
    }
    CHECK(skipped == 2);
    printf("compared %d hits; %d second bars of a two-bar pattern differ on purpose\n", compared,
           skipped);
}

static void test_two_bar(void)
{
    const uint8_t id = SC_BAND_COMP_rhumba_boogie;
    const sc_band_comp_pattern *p = &sc_band_comp_patterns[id];
    const uint8_t variant[SC_MAX_LOOP_BARS] = { 0 };
    sc_song s;
    sc_band_timeline tl;
    CHECK(p->bars == 2 && p->variants == 0);
    /* one-bar chords and one chord held for two bars give the same strikes */
    for (int held = 0; held < 2; ++held) {
        song_of(&s, held ? 2 : 4, held ? 32 : 16);
        sc_band_timeline_build(&tl, &s);
        int n = all_hits(&tl, id, variant, g_a), at = 0;
        for (int k = 0; k < 4 * 16; ++k) {
            uint8_t step = sc_band_comp_steps[p->offset + k % p->steps];
            if (!step)
                continue;
            CHECK(at < n && g_a[at].tick == k * SC_TICKS_PER_16 &&
                  g_a[at].target == sc_band_step_target(step));
            ++at;
        }
        CHECK(at == n);
    }
}

/* Any split gives the notes of one call; every hit stays inside its chord. */
static void test_splits(void)
{
    static const int spans[] = { 240, 80, 1, 700, 3840 };
    static const uint16_t lengths[3][4] = { { 16, 16, 16, 16 }, { 6, 10, 22, 3 }, { 40, 1, 2, 9 } };
    for (int pat = 0; pat < SC_BAND_COMP_COUNT; ++pat)
        for (int len = 0; len < 3; ++len)
            for (int push = 0; push < SC_PUSH_COUNT; ++push) {
                sc_song s;
                sc_band_timeline tl;
                uint8_t variant[SC_MAX_LOOP_BARS];
                song_of(&s, 4, 16);
                for (int i = 0; i < 4; ++i) {
                    s.chords[i].length_16ths = lengths[len][i];
                    s.chords[i].push = (uint8_t)push;
                }
                sc_band_timeline_build(&tl, &s);
                sc_band_comp_variants((uint8_t)pat, 77, 0, tl.total_ticks, variant);
                int n = all_hits(&tl, (uint8_t)pat, variant, g_a);
                CHECK(n > 0 && n < CAP);
                for (int i = 0; i < n; ++i) {
                    int w = sc_band_window_at(&tl, g_a[i].tick);
                    CHECK(w >= 0 && tl.win[w].slot == g_a[i].slot && g_a[i].length > 0);
                    int32_t end = tl.win[w].flags & SC_BAND_WIN_WRAPPED
                                      ? tl.total_ticks + tl.win[0].end : tl.win[w].end;
                    CHECK(g_a[i].tick + g_a[i].length <= end);
                    CHECK(i == 0 || g_a[i].tick > g_a[i - 1].tick);
                }
                for (int k = 0; k < COUNT(spans); ++k) {
                    int m = 0;
                    for (int64_t t = 0; t < tl.total_ticks; t += spans[k]) {
                        int got = sc_band_comp_hits(&tl, (uint8_t)pat, variant, MIN_LEN, t,
                                                    t + spans[k], g_b + m, CAP - m);
                        CHECK(spans[k] > 240 || got <= SC_BAND_COMP_MAX_PER_STEP);
                        m += got;
                    }
                    bool same = m == n;
                    for (int i = 0; same && i < n; ++i)
                        same = g_a[i].tick == g_b[i].tick && g_a[i].length == g_b[i].length &&
                               g_a[i].target == g_b[i].target && g_a[i].vel_pct == g_b[i].vel_pct;
                    CHECK_MSG(same, "%s in spans of %d", sc_band_comp_patterns[pat].id, spans[k]);
                }
            }
}

static void test_push(void)
{
    const uint8_t variant[SC_MAX_LOOP_BARS] = { 0 };
    sc_song s;
    sc_band_timeline tl;
    song_of(&s, 2, 16);
    s.chords[0].push = SC_PUSH_8TH;
    s.chords[1].push = SC_PUSH_16TH;
    sc_band_timeline_build(&tl, &s);
    /* half notes on beats 1 and 3, each held to the next hit */
    int n = all_hits(&tl, SC_BAND_COMP_vamp_half, variant, g_a);
    static const struct { int32_t tick, end; uint8_t slot; } want[] = {
        { 1920, 3840 - 240, 0 },               /* beat 3, cut by the next chord's push */
        { 3840 - 240, 3840 + 1920, 1 },        /* early, and it ends where it always did */
        { 3840 + 1920, 7680 - 480, 1 },
        { 7680 - 480, 7680 + 1920, 0 },        /* chord 0, in the tail of the loop */
    };
    CHECK(n == COUNT(want));
    for (int i = 0; i < n && i < COUNT(want); ++i)
        CHECK_MSG(g_a[i].tick == want[i].tick && g_a[i].tick + g_a[i].length == want[i].end &&
                  g_a[i].slot == want[i].slot, "hit %d: %d..%d", i, (int)g_a[i].tick,
                  (int)(g_a[i].tick + g_a[i].length));

    /* no sounding slot: silent */
    s.chords[0].length_16ths = s.chords[1].length_16ths = 0;
    sc_band_timeline_build(&tl, &s);
    CHECK(tl.count == 0 && all_hits(&tl, SC_BAND_COMP_vamp_half, variant, g_a) == 0);
    song_of(&s, 1, 16);
    sc_band_timeline_build(&tl, &s);
    CHECK(all_hits(&tl, SC_BAND_NONE, variant, g_a) == 0);
}

static void test_variants(void)
{
    uint8_t v[SC_MAX_LOOP_BARS];
    for (int pat = 0; pat < SC_BAND_COMP_COUNT; ++pat) {
        int n = sc_band_comp_patterns[pat].variants;
        unsigned seen = 0;
        for (uint32_t seed = 0; seed < 100; ++seed)
            for (int bars = 1; bars <= SC_MAX_LOOP_BARS; ++bars) {
                sc_band_comp_variants((uint8_t)pat, seed, 2, bars * BAR, v);
                for (int b = 0; b < bars; ++b) {
                    seen |= 1u << v[b];
                    CHECK(n ? v[b] < n : v[b] == 0);
                    bool wrap_repeat = n == 2 && bars % 2 && b == bars - 1; /* unavoidable */
                    if (n > 1 && bars > 1 && !wrap_repeat)
                        CHECK(v[b] != v[(b + 1) % bars]);
                }
            }
        CHECK(seen == (n ? (1u << n) - 1 : 1u));
    }
}

int main(void)
{
    test_velocity();
    test_hits();
    test_two_bar();
    test_splits();
    test_push();
    test_variants();
    return test_finish("test_band_comp");
}
