/* The second chords part: a style's other player, on the arp's seat. */
#include "test_util.h"
#include "band_plan.h"
#include "parts_tables.h"
#include "sc_internal.h"

#include <time.h>

#define RATE 48000u
#define CAP  4096

typedef struct notes { int n; sc_note v[CAP]; } notes;
static sc_band_plan g_plan;
static notes g_first, g_second, g_other;

static void collect(const sc_song *s, int seat, notes *out)
{
    out->n = 0;
    for (int64_t t = 0; t < g_plan.tl.total_ticks; t += SC_TICKS_PER_16)
        out->n += sc_band_seat_notes(&g_plan, s, seat, t, t + SC_TICKS_PER_16, RATE, out->v + out->n,
                                     CAP - out->n);
    CHECK(out->n < CAP);
}

static bool same(const notes *a, const notes *b)
{
    return a->n == b->n && !memcmp(a->v, b->v, (size_t)a->n * sizeof a->v[0]);
}

/* Who sits where, and what a change of density, of feel or of players does to him. */
static void test_seat(void)
{
    sc_song s;
    sc_seat *arp = &s.seats[SC_SEAT_ARP], *keys = &s.seats[SC_SEAT_CHORDS];
    sc_song_demo(&s);
    CHECK(sc_song_apply_style(&s, PARTS_STYLE, FEEL_SECOND, SC_TIER_GROOVE, false));
    CHECK(arp->enabled && !arp->muted && arp->feel.pattern == COMP_BELLS + 1 && arp->voice_cap == 4);
    CHECK(arp->patch.macros[SC_MACRO_SHAPE] == 0.55f && keys->patch.macros[SC_MACRO_SHAPE] == 0.25f);
    CHECK(sc_pattern_id(SC_SEAT_ARP, COMP_BELLS + 1) == sc_band_comp_patterns[COMP_BELLS].id);
    CHECK(sc_style_second_part(PARTS_STYLE, FEEL_SECOND, SC_TIER_GROOVE) == COMP_BELLS + 1);
    CHECK(sc_style_second_part(PARTS_STYLE, FEEL_SECOND, SC_TIER_SPARSE) == 0);
    CHECK(sc_style_second_part(PARTS_STYLE, FEEL_PLAIN, SC_TIER_GROOVE) == 0);
    CHECK(sc_style_second_part(PARTS_STYLE, 99, 1) == 0 && sc_style_second_part(-1, 0, 1) == 0);

    CHECK(sc_song_apply_style_sounds(&s, PARTS_STYLE)); /* his sound, but the pattern's Shape */
    CHECK(arp->patch.voice != 0 && arp->patch.macros[SC_MACRO_SHAPE] == 0.55f);

    CHECK(sc_song_apply_style(&s, PARTS_STYLE, FEEL_SECOND, SC_TIER_FULL, false));
    CHECK(arp->enabled && arp->feel.pattern == COMP_PLACED + 1);
    CHECK(sc_song_apply_style(&s, PARTS_STYLE, FEEL_SECOND, SC_TIER_SPARSE, false)); /* he sits out */
    CHECK(!arp->enabled && arp->feel.pattern == 0);
    CHECK(sc_song_apply_style(&s, PARTS_STYLE, FEEL_DRAG, SC_TIER_SPARSE, false));
    CHECK(arp->enabled && arp->feel.pattern == COMP_BELLS + 1 && arp->feel.drag_hi_ms == 30);
    CHECK(sc_song_apply_style(&s, PARTS_STYLE, FEEL_PLAIN, SC_TIER_GROOVE, false)); /* no second part */
    CHECK(!arp->enabled && arp->feel.pattern == 0 && arp->feel.drag_hi_ms == 0);

    /* asked for by hand he plays the style's part, also where he sits out by himself */
    sc_song_demo(&s);
    CHECK(sc_song_apply_style(&s, PARTS_STYLE, FEEL_SECOND, SC_TIER_SPARSE, false));
    CHECK(sc_song_seat_player(&s, SC_SEAT_ARP, SC_SEAT_ARP, PARTS_STYLE, SC_TIER_SPARSE));
    CHECK(arp->enabled && arp->feel.pattern == COMP_BELLS + 1 && arp->voice_cap == 4);
    CHECK(sc_song_apply_style(&s, PARTS_STYLE, FEEL_PLAIN, SC_TIER_GROOVE, false));
    CHECK(sc_song_seat_player(&s, SC_SEAT_ARP, SC_SEAT_ARP, PARTS_STYLE, SC_TIER_GROOVE));
    CHECK(arp->enabled && arp->feel.pattern == 0); /* an arp, as ever */

    CHECK(sc_style_feel_drummer_waits(PARTS_STYLE, FEEL_DRONE));
    CHECK(!sc_style_feel_drummer_waits(PARTS_STYLE, FEEL_SECOND) && !sc_style_feel_drummer_waits(-1, 0));
    CHECK(sc_song_apply_style(&s, PARTS_STYLE, FEEL_DRONE, SC_TIER_GROOVE, false));
    CHECK(sc_song_find_seat(&s, SC_SEAT_DRUMS) >= 0); /* seated all the same */
}

/* Under every progression, key, richness and take the second part is above all the first one plays on
 * that chord, or below it; and the first one plays the same without it. */
static void test_register(void)
{
    static const uint8_t firsts[] = { COMP_HOLD, COMP_PLACED, COMP_LINE, COMP_UP2, COMP_DOWN };
    long above = 0, below = 0, rests = 0, chords = 0, leaps = 0, moves = 0;
    int lowest = 127, highest = 0;
    for (int prog = 0; prog < SC_BAND_PROG_COUNT; ++prog)
        for (int key = 0; key < 12; ++key)
            for (int v = 0; v < 10; ++v) {
                sc_song s;
                sc_song_demo(&s);
                sc_song_apply_progression(&s, prog);
                s.key_root = (uint8_t)key;
                sc_song_compile(&s);
                CHECK(sc_song_apply_style(&s, PARTS_STYLE, FEEL_SECOND, v % 2 + 1, false));
                s.seats[SC_SEAT_CHORDS].feel.pattern = (uint8_t)(firsts[v % 5] + 1);
                for (int i = 0; i < SC_MAX_SEATS; ++i) {
                    s.seats[i].richness = (uint8_t)(v % 5);
                    s.seats[i].take_seed ^= (uint32_t)(v / 2) * 0x9e3779b9u;
                }
                s.seats[SC_SEAT_BASS].enabled = v != 7;
                sc_band_plan_build(&g_plan, &s);
                collect(&s, SC_SEAT_CHORDS, &g_first);
                collect(&s, SC_SEAT_ARP, &g_second);
                int before = -1;
                for (int w = 0; w < g_plan.tl.count; ++w) {
                    const int64_t from = g_plan.tl.win[w].start, to = g_plan.tl.win[w].end;
                    int lo = 127, hi = 0, lo2 = 127, hi2 = 0;
                    for (int i = 0; i < g_first.n; ++i)
                        if (g_first.v[i].tick >= from && g_first.v[i].tick < to) {
                            lo = g_first.v[i].pitch < lo ? g_first.v[i].pitch : lo;
                            hi = g_first.v[i].pitch > hi ? g_first.v[i].pitch : hi;
                        }
                    for (int i = 0; i < g_second.n; ++i)
                        if (g_second.v[i].tick >= from && g_second.v[i].tick < to) {
                            lo2 = g_second.v[i].pitch < lo2 ? g_second.v[i].pitch : lo2;
                            hi2 = g_second.v[i].pitch > hi2 ? g_second.v[i].pitch : hi2;
                        }
                    ++chords;
                    if (hi2 == 0) {
                        ++rests;
                        continue;
                    }
                    CHECK_MSG(lo2 >= hi + 2 || hi2 <= lo - 2, "prog %d key %d v %d: %d..%d in the way of %d..%d",
                              prog, key, v, lo2, hi2, lo, hi);
                    above += lo2 > hi;
                    below += hi2 < lo;
                    lowest = lo2 < lowest ? lo2 : lowest;
                    highest = hi2 > highest ? hi2 : highest;
                    leaps += before >= 0 && abs(lo2 - before) > 9;
                    ++moves;
                    before = lo2;
                }
                s.seats[SC_SEAT_ARP].enabled = 0; /* taken out: nobody else plays another note */
                sc_band_plan_build(&g_plan, &s);
                collect(&s, SC_SEAT_CHORDS, &g_other);
                CHECK(same(&g_first, &g_other));
            }
    CHECK(lowest >= 48 && highest <= 86);
    CHECK(above > 0 && below > 0 && rests * 50 < chords);
    printf("second part: %ld chords, above the first on %ld, below on %ld, rests on %ld; notes %d..%d, "
           "%ld of %ld moves leap\n", chords, above, below, rests, lowest, highest, leaps, moves);
}

/* The chords gone: he plays in a register of his own. The bare band: he rests. */
static void test_alone_and_bare(void)
{
    sc_song s;
    sc_song_demo(&s);
    CHECK(sc_song_apply_style(&s, PARTS_STYLE, FEEL_SECOND, SC_TIER_GROOVE, false));
    s.seats[SC_SEAT_CHORDS].enabled = 0;
    sc_band_plan_build(&g_plan, &s);
    collect(&s, SC_SEAT_ARP, &g_second);
    CHECK(g_second.n > 0);
    for (int i = 0; i < g_second.n; ++i)
        CHECK(g_second.v[i].pitch >= 60 && g_second.v[i].pitch <= 86);
    sc_song_demo(&s);
    CHECK(sc_song_apply_style(&s, PARTS_STYLE, FEEL_DRAG, SC_TIER_BARE, false));
    for (int k = 0; k < 2; ++k) {
        s.seats[SC_SEAT_CHORDS].enabled = k == 0;
        sc_band_plan_build(&g_plan, &s);
        collect(&s, SC_SEAT_ARP, &g_second);
        CHECK(g_second.n == 0);
    }
}

/* Every loop is the same, also for another take, and another take is another performance. */
static void test_loops(void)
{
    for (int engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        sc_song s;
        sc_song_demo(&s);
        CHECK(sc_song_apply_style(&s, PARTS_STYLE, FEEL_SECOND, SC_TIER_GROOVE, false));
        sc_song_set_engine(&s, (uint8_t)engine);
        CHECK(sc_song_apply_style_sounds(&s, PARTS_STYLE));
        const size_t n = (size_t)sc_song_loop_frames(&s, RATE);
        test_engine t = te_make(RATE, 512u);
        te_post_song(&t, &s);
        te_post(&t, SC_CMD_PLAY);
        float *b = te_render(&t, 3 * n, 512);
        sc_stats st;
        sc_engine_stats(t.e, &st);
        CHECK(st.voices_stolen == 0);
        CHECK(!memcmp(b + 2 * n, b + 4 * n, 2 * n * sizeof *b));
        CHECK(buf_peak(b, 6 * n) <= 0.95f);
        free(b);
        te_free(&t);
    }
}

/* Informational: what the part costs when a song is adopted, on the audio thread: 32 chords of a bar. */
static void print_cost(void)
{
    double us[2];
    for (int k = 0; k < 2; ++k) {
        sc_song s;
        sc_song_demo(&s);
        s.chord_count = SC_MAX_CHORDS;
        for (int i = 0; i < SC_MAX_CHORDS; ++i)
            s.chords[i] = s.chords[i % 4];
        sc_song_compile(&s);
        CHECK(sc_song_apply_style(&s, PARTS_STYLE, FEEL_SECOND, SC_TIER_GROOVE, false));
        s.seats[SC_SEAT_ARP].enabled = (uint8_t)k;
        us[k] = 1e9;
        for (int run = 0; run < 20; ++run) {
            const clock_t a = clock();
            for (int i = 0; i < 2000; ++i)
                sc_band_plan_build(&g_plan, &s);
            us[k] = fmin(us[k], (double)(clock() - a) / CLOCKS_PER_SEC * 1e6 / 2000);
        }
    }
    printf("plan of 32 chords: %.1f us, with the second part %.1f; %u bytes\n", us[0], us[1],
           (unsigned)sizeof(sc_band_plan));
}

int main(void)
{
    test_seat();
    test_register();
    test_alone_and_bare();
    test_loops();
    print_cost();
    return test_finish("test_second_part");
}
