/* The bare tier: every feel of every style breaks down to kick, pulse, roots and held chords, with
 * less to play than in the sparse tier, and stays exact over loops and prints. */
#include "band_plan.h"
#include "band_takes.h"
#include "pedal_rule.h"
#include "sc_internal.h"
#include "test_util.h"

#include <string.h>

#define CAP 1024
#define STEP_MAX 64
#define RATE 32000u
#define BARS 4

typedef struct notes { sc_note v[CAP]; int n; } notes;
static sc_band_plan g_plan;
static notes g_bare, g_other;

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

static void band(sc_song *s, int style, int feel, int tier, bool next)
{
    int bpm[3];
    sc_song_demo(s);
    for (int i = 0; i < BARS; ++i) {
        s->chords[i].length_16ths = 16;
        s->chords[i].push = SC_PUSH_NONE;
    }
    s->chord_count = BARS;
    s->drums_next = next;
    CHECK(sc_style_feel_tempo(style, feel, next, bpm));
    s->tempo_bpm = (float)bpm[1];
    CHECK(sc_song_apply_style(s, style, feel, tier, false) && s->feel == feel);
    sc_song_compile(s);
}

static int strikes(const notes *n)
{
    int k = 0;
    for (int i = 0; i < n->n; ++i)
        k += i == 0 || n->v[i].tick != n->v[i - 1].tick;
    return k;
}

static void test_order(void)
{
    static const int order[SC_TIER_COUNT] = { SC_TIER_BARE, SC_TIER_SPARSE, SC_TIER_GROOVE, SC_TIER_FULL };
    static const int numbers[SC_TIER_COUNT] = { SC_TIER_SPARSE, SC_TIER_GROOVE, SC_TIER_FULL, SC_TIER_BARE };
    for (int i = 0; i < SC_TIER_COUNT; ++i)
        CHECK(numbers[i] == i); /* songs and callers hold them */
    for (int i = 0; i < SC_TIER_COUNT; ++i)
        CHECK(sc_tier_at(i) == order[i] && sc_tier_place(order[i]) == i && sc_tier_id(i));
    CHECK(sc_tier_at(-1) == SC_TIER_BARE && sc_tier_at(9) == SC_TIER_FULL);
    CHECK(!strcmp(sc_tier_id(SC_TIER_BARE), "bare") && !sc_tier_id(-1) && !sc_tier_id(SC_TIER_COUNT));
    sc_rhythm r;
    for (int k = 0; k < sc_style_count(); ++k)
        CHECK(sc_style_rhythm(k, SC_TIER_BARE, &r) && r.hit[SC_RHYTHM_LOW][0] && r.hit[SC_RHYTHM_MID][0]);
}

/* Who plays what, against the sparse tier of the same feel. */
static void test_rule(void)
{
    int equal_bass = 0, lines = 0;
    for (int k = 0; k < sc_style_count(); ++k)
        for (int f = 0; f < sc_style_feel_count(k); ++f)
            for (int next = 0; next < 1 + sc_style_feel_has_next(k, f); ++next) {
                sc_song b, s;
                band(&b, k, f, SC_TIER_BARE, next != 0);
                band(&s, k, f, SC_TIER_SPARSE, next != 0);
                CHECK(b.seats[SC_SEAT_ARP].enabled);
                for (int i = 0; i < SC_MAX_SEATS; ++i)
                    b.seats[i].feel.length_pct = 100;
                for (int i = 0; i < SC_MAX_SEATS; ++i) {
                    CHECK(b.seats[i].enabled == s.seats[i].enabled);
                    if (!b.seats[i].enabled)
                        continue;
                    const uint8_t role = b.seats[i].role;
                    sc_band_plan_build(&g_plan, &s);
                    if (role == SC_SEAT_ARP) {
                        CHECK(g_plan.seat[i].play == (sc_style_second_part(k, f, SC_TIER_SPARSE)
                                                          ? SC_BAND_PLAY_COMP : SC_BAND_PLAY_PLACEHOLDER));
                        continue; /* rests in the bare band, see below */
                    }
                    if (g_plan.seat[i].play == SC_BAND_PLAY_PLACEHOLDER)
                        continue;
                    collect(&s, i, &g_other);
                    sc_band_plan_build(&g_plan, &b);
                    collect(&b, i, &g_bare);
                    CHECK_MSG(g_bare.n > 0, "%s feel %d: seat %d is silent", sc_style_id(k), f, i);
                    int now = strikes(&g_bare), was = strikes(&g_other);
                    if (role == SC_SEAT_CHORDS) {
                        CHECK_MSG(now == BARS, "%s feel %d: %d strikes for %d chords", sc_style_id(k), f,
                                  now, BARS);
                        CHECK_MSG(now < was, "%s feel %d: chords %d, sparse %d", sc_style_id(k), f, now, was);
                        for (int n = 0; n < g_bare.n; ++n)
                            CHECK(g_bare.v[n].tick % SC_TICKS_PER_BAR == 0 &&
                                  g_bare.v[n].length_ticks > SC_TICKS_PER_BAR * 9 / 10);
                    } else if (role == SC_SEAT_BASS) {
                        const int figure = s.seats[i].feel.pattern - 1; /* a tied one has nothing to thin out */
                        CHECK_MSG(now < was || (now == was && (now == BARS || only_tied(figure))), "%s feel %d: bass %d, sparse %d",
                                  sc_style_id(k), f, now, was);
                        equal_bass += now == was;
                        ++lines;
                        for (int n = 0; n < g_bare.n; ++n) {
                            const sc_note *v = &g_bare.v[n];
                            const sc_harmony_frame *h = &b.frames[v->tick / SC_TICKS_PER_BAR];
                            /* only a tied one stays as it is: any other is rewritten on the roots */
                            const bool pedal = only_tied(figure) && sc_band_bass_is_pedal(&g_plan, i);
                            sc_band_bass_note p = { .pitch = v->pitch };
                            if (pedal)
                                p.hold = sc_band_bass_steps[sc_band_bass_figures[figure].offset].flags;
                            CHECK_MSG(pedal ? pedal_rule(&b, h, &p, true)
                                            : v->pitch % 12 == (h->bass_iv ? h->bass_pc : h->root_pc),
                                      "%s feel %d: bass plays %d", sc_style_id(k), f, v->pitch);
                            const int64_t to = n + 1 < g_bare.n ? g_bare.v[n + 1].tick
                                                                : sc__song_total_ticks(&b);
                            CHECK(v->tick + v->length_ticks <= to && /* held: a lean may cut a little */
                                  v->tick + v->length_ticks > to - SC_TICKS_PER_16 / 2);
                        }
                    } else if (role == SC_SEAT_DRUMS) {
                        int kicks = 0, others = 0, voice = -1, extra = 0;
                        for (int n = 0; n < g_bare.n; ++n) {
                            const sc_note *v = &g_bare.v[n];
                            const bool end = v->tick >= sc__song_total_ticks(&b) - SC_PPQ;
                            CHECK(v->accent == 1 && v->pitch != SC_BAND_DV_CRASH);
                            if (v->pitch == SC_BAND_DV_KICK)
                                ++kicks;
                            else if (voice < 0 || v->pitch == voice) {
                                voice = v->pitch;
                                ++others;
                            } else {
                                ++extra;
                                CHECK_MSG(end, "%s feel %d: voice %d", sc_style_id(k), f, v->pitch);
                            }
                        }
                        CHECK_MSG(kicks + others > 0 && extra <= 1, "%s feel %d", sc_style_id(k), f);
                        CHECK_MSG(g_bare.n < g_other.n, "%s feel %d: drums %d, sparse %d", sc_style_id(k),
                                  f, g_bare.n, g_other.n);
                        CHECK_MSG(voice != SC_BAND_DV_SNARE || others < g_other.n, "%s", sc_style_id(k));
                    } else {
                        CHECK(now <= was);
                    }
                }
            }
    printf("bare: %d bass lines, %d as sparse as the sparse one\n", lines, equal_bass);
}

/* The arp and a second chords seat rest; a take moves the pickup and nothing else. */
static void test_rests_and_takes(void)
{
    sc_song s;
    band(&s, SC_BAND_STYLE_soul, 0, SC_TIER_BARE, false);
    CHECK(sc_song_seat_player(&s, 6, SC_SEAT_CHORDS, SC_BAND_STYLE_soul, SC_TIER_BARE));
    CHECK(s.seats[6].feel.busy == SC_BUSY_BARE);
    sc_band_plan_build(&g_plan, &s);
    collect(&s, 6, &g_bare);
    CHECK(g_bare.n == 0);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        CHECK(!s.seats[i].enabled || s.seats[i].role != SC_SEAT_ARP ||
              g_plan.seat[i].play == SC_BAND_PLAY_REST);

    int moved = 0;
    for (int k = 0; k < sc_style_count(); ++k) {
        band(&s, k, 0, SC_TIER_BARE, false);
        for (uint32_t t = 1; t < 5; ++t) {
            sc_song o = s;
            for (int i = 0; i < SC_MAX_SEATS; ++i)
                o.seats[i].take_seed ^= t * 0x9e3779b9u;
            for (int i = 0; i < SC_MAX_SEATS; ++i) {
                if (!s.seats[i].enabled || s.seats[i].role == SC_SEAT_ARP || s.seats[i].role == SC_SEAT_LEAD)
                    continue;
                sc_band_plan_build(&g_plan, &s);
                collect(&s, i, &g_other);
                sc_band_plan_build(&g_plan, &o);
                collect(&o, i, &g_bare);
                /* The dembow has nothing but its snare to keep the time with: the home take's pickup falls on one
                 * of its strokes and is left out, another take's stands a 16th later, as the last stroke. */
                const bool pickup = k == SC_BAND_STYLE_reggaeton && s.seats[i].role == SC_SEAT_DRUMS &&
                                    g_bare.n == g_other.n + 1;
                CHECK(g_bare.n == g_other.n || pickup);
                int differ = 0;
                for (int n = 0; n < g_other.n; ++n)
                    differ += g_bare.v[n].tick != g_other.v[n].tick || g_bare.v[n].pitch != g_other.v[n].pitch;
                /* one hit moved past another swaps two places of the list */
                CHECK_MSG(differ <= (s.seats[i].role == SC_SEAT_DRUMS ? 2 : 0), "%s seat %d: %d differ",
                          sc_style_id(k), i, differ);
                moved += differ > 0 || pickup;
            }
        }
    }
    CHECK(moved > 10);
}

/* A pad is voiced around the chord that sounds: held in the bare band, it is the voicing the
 * sparse tier plays, so the pad is the same too, and strikes none of its notes again. */
static void test_pad(void)
{
    static sc_band_plan sparse;
    int pads = 0;
    for (int k = 0; k < sc_style_count(); ++k)
        for (int f = 0; f < sc_style_feel_count(k); ++f) {
            sc_song s;
            band(&s, k, f, SC_TIER_SPARSE, false);
            CHECK(sc_song_seat_player(&s, SC_SEAT_SECTION, SC_SEAT_SECTION, k, SC_TIER_SPARSE));
            const int keys = sc_song_find_seat(&s, SC_SEAT_CHORDS);
            const int pad = sc_song_find_seat(&s, SC_SEAT_SECTION);
            sc_song_compile(&s);
            sc_band_plan_build(&sparse, &s);
            if (sparse.seat[keys].play != SC_BAND_PLAY_COMP || sparse.seat[pad].play != SC_BAND_PLAY_PAD)
                continue;
            for (int i = 0; i < SC_MAX_SEATS; ++i)
                s.seats[i].feel.busy = SC_BUSY_BARE;
            sc_band_plan_build(&g_plan, &s);
            CHECK(g_plan.seat[keys].play == SC_BAND_PLAY_HOLD);
            for (int c = 0; c < BARS; ++c, ++pads) {
                const sc_band_voicing *held = &g_plan.seat[keys].voicing[c];
                const sc_band_voicing *over = &g_plan.seat[pad].voicing[c];
                int twice = 0, was = 0;
                CHECK(!memcmp(held, &sparse.seat[keys].voicing[c], sizeof *held));
                /* an octave the sparse pattern asks for is not in the held chord, so the pad has other room */
                CHECK_MSG(sparse.seat[keys].shift || !memcmp(over, &sparse.seat[pad].voicing[c], sizeof *over),
                          "%s feel %d chord %d: the pad is not voiced around it", sc_style_id(k), f, c);
                for (int a = 0; a < held->count; ++a)
                    for (int b = 0; b < over->count; ++b) {
                        twice += held->midi[a] == over->midi[b];
                        was += held->midi[a] == sparse.seat[pad].voicing[c].midi[b];
                    }
                CHECK_MSG(twice <= was, "%s feel %d chord %d: %d notes twice", sc_style_id(k), f, c, twice);
            }
        }
    CHECK(pads > 100);
}

/* Pushes across the seam, long chords and slash basses keep the line whole. */
static void test_long_and_pushed(void)
{
    sc_song s;
    band(&s, SC_BAND_STYLE_rock, 0, SC_TIER_BARE, false);
    s.chord_count = 2;
    s.chords[0].length_16ths = 48;
    s.chords[0].push = SC_PUSH_8TH;
    s.chords[1].length_16ths = 16;
    s.chords[1].push = SC_PUSH_8TH;
    sc_song_compile(&s);
    sc_band_plan_build(&g_plan, &s);
    const int64_t total = sc__song_total_ticks(&s);
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        if (!s.seats[i].enabled || (s.seats[i].role != SC_SEAT_BASS && s.seats[i].role != SC_SEAT_CHORDS))
            continue;
        collect(&s, i, &g_bare);
        CHECK(g_bare.n > 0 && g_bare.v[0].tick > 0); /* chord 0 comes before the seam */
        CHECK(g_bare.v[g_bare.n - 1].tick == total - SC_PPQ / 2);
        const sc_note *last = &g_bare.v[g_bare.n - 1];
        CHECK(last->tick + last->length_ticks <= total + g_bare.v[0].tick);
        CHECK(last->tick + last->length_ticks > total + SC_PPQ);
        if (s.seats[i].role == SC_SEAT_CHORDS)
            CHECK(strikes(&g_bare) == 2);
    }
}

typedef struct sink_buf { float *x; size_t n, cap; } sink_buf;
static bool sink(void *user, const float *s, uint32_t n)
{
    sink_buf *b = user;
    if (b->n + n > b->cap)
        return false;
    memcpy(b->x + 2 * b->n, s, (size_t)n * 2 * sizeof(float));
    b->n += n;
    return true;
}

static void test_exact(void)
{
    int at = 0;
    for (int k = 0; k < sc_style_count(); ++k)
        for (int f = k % 2; f < sc_style_feel_count(k); f += 2, ++at) {
            sc_song s;
            sc_print p;
            band(&s, k, f, SC_TIER_BARE, at % 2 != 0);
            s.chord_count = 2;
            for (int i = 0; i < SC_MAX_SEATS; ++i)
                s.seats[i].print = 1;
            s.tempo_bpm = 240.0f;
            sc_song_set_engine(&s, (uint8_t)(at % SC_ENGINE_COUNT));
            sc_song_compile(&s);
            const size_t loop = (size_t)sc_song_loop_frames(&s, RATE);
            test_engine t = te_make(RATE, 256u);
            te_post_song(&t, &s);
            te_post(&t, SC_CMD_PLAY);
            float *x = te_render(&t, 3 * loop, 256);
            te_free(&t);
            CHECK_MSG(!memcmp(x + 2 * loop, x + 4 * loop, 2 * loop * sizeof(float)),
                      "%s feel %d: the loop changes", sc_style_id(k), f);
            sc_print_default(&p);
            p.loops = 1;
            p.keep_tempo = 1;
            sink_buf b = { malloc(2 * loop * sizeof(float)), 0, loop };
            t = te_make(RATE, 256u);
            CHECK(sc_print_render(t.e, &s, &p, sink, &b) == loop && b.n == loop);
            te_free(&t);
            CHECK_MSG(!memcmp(b.x, x + 4 * loop, 2 * loop * sizeof(float)),
                      "%s feel %d: the print is not what plays", sc_style_id(k), f);
            free(b.x);
            free(x);
        }
}

int main(void)
{
    test_order();
    test_rule();
    test_rests_and_takes();
    test_pad();
    test_long_and_pushed();
    test_exact();
    return test_finish("test_band_bare");
}
