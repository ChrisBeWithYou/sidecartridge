/* The feels of every style, for the whole band: their numbers, what they change, the swing of every
 * seat, and that loops and prints of each stay exact. */
#include "band_feel.h"
#include "band_plan.h"
#include "sc_internal.h"
#include "test_util.h"

#include <string.h>

#define CAP 1024
#define STEP_MAX 64 /* notes of one seat in a 16th */
#define RATE 32000u

typedef struct notes { sc_note v[CAP]; int n; } notes;
static sc_band_plan g_plan;
static notes g_a, g_b;

static void collect(const sc_song *s, int seat, notes *out)
{
    const int64_t total = sc__song_total_ticks(s);
    sc_note n[STEP_MAX];
    out->n = 0;
    for (int64_t t = 0; t < total; t += SC_TICKS_PER_16) {
        const int c = sc_band_seat_notes(&g_plan, s, seat, t, t + SC_TICKS_PER_16, 48000, n,
                                         STEP_MAX);
        for (int i = 0; i < c && out->n < CAP; ++i)
            out->v[out->n++] = n[i];
    }
}

/* `bars` one-bar chords in a feel at its own tempo. */
static void band(sc_song *s, int style, int feel, int tier, int bars, bool next)
{
    int bpm[3];
    sc_song_demo(s);
    for (int i = 0; i < bars; ++i) {
        s->chords[i] = s->chords[i % 4];
        s->chords[i].length_16ths = 16;
        s->chords[i].push = SC_PUSH_NONE;
    }
    s->chord_count = (uint8_t)bars;
    s->drums_next = next;
    CHECK(sc_style_feel_tempo(style, feel, next, bpm));
    s->tempo_bpm = (float)bpm[1];
    CHECK(sc_song_apply_style(s, style, feel, tier, false) && s->feel == feel);
    s->seats[SC_SEAT_ARP].enabled = s->seats[SC_SEAT_ARP].feel.pattern > 0; /* a second part */
    sc_song_compile(s);
    sc_band_plan_build(&g_plan, s);
}

/* Songs store the number of a feel, so it stays. A new feel goes to the end of its row. */
static void test_numbers(void)
{
    static const struct { const char *style, *feels; } T[] = {
        { "blues", "default slow128 rhumba straight jump" }, { "rock", "default drive half toms" },
        { "metal", "default thrash half blast" }, { "djent", "default half bounce clean" },
        { "jazz", "default two brush even" }, { "funk", "default deep swung halfshuf" },
        { "pop", "default dance half laid" }, { "disco", "default hats boogie slow" },
        { "soul", "default ballad stomp swung" }, { "ragtime", "default boogie stomp drag" },
        { "bluegrass", "default easy brush waltz" }, { "folk", "default jig stomp slow" },
        { "synthwave", "default back half dark" }, { "emo", "default half drive twinkle" },
        { "prog", "default fusion half groups" }, { "country", "default train shuffle ballad" },
        { "norteno", "default cumbia vals huapango" }, { "tango", "default 332 milonga walk" },
        { "surf", "default toms moody slow128" }, { "punk", "default dbeat double post" },
        { "western_swing", "default two boogie ballad" }, { "house", "default deep piano bump" },
        { "hiphop", "default lofi chop offgrid" }, { "trap", "default drill fast slow" },
        { "rnb", "default swingbeat dark pocket" }, { "chiptune", "default cave battle town" },
        { "film_score", "default suspense tender chase" }, { "ambient", "default heavy chill dark" },
        { "boogie", "default broken slow machine" }, { "uk_garage", "default four half bassline" },
        { "jungle", "default liquid dark deep" }, { "electro", "default boom breaks rave" },
        { "techno", "default dub acid hard" }, { "trance", "default progressive psychedelic breakdown" },
        { "afropop", "default sway coast run" }, { "amapiano", "default log afro hymn" },
        { "reggaeton", "default perreo half island" }, { "cumbia", "default psych slowed digital" },
        { "salsa", "default verse son cha" },
        { "reggae", "default rockers steppers lilt dub" } };
    for (size_t i = 0; i < sizeof T / sizeof T[0]; ++i)
        for (int k = 0; k < sc_style_count(); ++k) {
            char all[128] = "";
            if (strcmp(sc_style_id(k), T[i].style))
                continue;
            for (int f = 0; f < sc_style_feel_count(k); ++f) {
                strcat(all, f ? " " : "");
                strcat(all, sc_style_feel_id(k, f));
            }
            CHECK_MSG(!strcmp(all, T[i].feels), "%s has %s", T[i].style, all);
        }
}

static void test_getters(void)
{
    int bpm[3] = { 1, 2, 3 }, changed = 0;
    CHECK(!sc_style_feel_name(-1, 0, false) && !sc_style_feel_name(0, 99, true));
    CHECK(!sc_style_feel_tempo(0, -1, false, bpm) && bpm[0] == 1);
    CHECK(!sc_style_feel_has_next(0, 99) && sc_style_default_feel(-1, false) == 0);
    for (int k = 0; k < sc_style_count(); ++k) {
        CHECK(sc_style_default_feel(k, false) == 0); /* older songs start where they always did */
        CHECK(sc_style_default_feel(k, true) < sc_style_feel_count(k));
        for (int f = 0; f < sc_style_feel_count(k); ++f)
            for (int next = 0; next < 2; ++next) {
                const char *name = sc_style_feel_name(k, f, next != 0);
                CHECK(name && name[0] && strlen(name) <= 12);
                CHECK(sc_style_feel_tempo(k, f, next != 0, bpm));
                CHECK(40 <= bpm[0] && bpm[0] < bpm[1] && bpm[1] < bpm[2] && bpm[2] <= 240);
                changed += next && sc_style_feel_has_next(k, f);
            }
        sc_song s;
        sc_song_demo(&s);
        CHECK(sc_song_apply_style(&s, k, -1, 1, false) && s.feel == sc_style_default_feel(k, false));
        s.drums_next = 1;
        CHECK(sc_song_apply_style(&s, k, -1, 1, false) && s.feel == sc_style_default_feel(k, true));
    }
    CHECK(changed > 20);
}

static bool same_notes(const notes *a, const notes *b)
{
    bool same = a->n == b->n;
    for (int i = 0; same && i < a->n; ++i)
        same = a->v[i].tick == b->v[i].tick && a->v[i].pitch == b->v[i].pitch;
    return same;
}

/* Every feel sounds unlike the others of its style, in the notes of at least one seat, and the
 * newer parts change something wherever a feel says it has some. */
static void test_differ(void)
{
    for (int k = 0; k < sc_style_count(); ++k)
        for (int f = 0; f < sc_style_feel_count(k); ++f)
            for (int o = 0; o <= f; ++o) {
                sc_song a, b;
                bool differ = false;
                if (o == f && !sc_style_feel_has_next(k, f))
                    continue;
                band(&a, k, f, 1, 4, false);
                band(&b, k, o, 1, 4, o == f);
                if (o == f)
                    differ = a.swing_pct != b.swing_pct || a.swing_ease != b.swing_ease ||
                             strcmp(sc_style_feel_name(k, f, false), sc_style_feel_name(k, f, true)) ||
                             memcmp(&a.seats, &b.seats, sizeof a.seats);
                for (int i = 0; i < SC_MAX_SEATS && !differ; ++i) {
                    if (a.seats[i].enabled != b.seats[i].enabled) {
                        differ = true;
                        break;
                    }
                    sc_band_plan_build(&g_plan, &a);
                    collect(&a, i, &g_a);
                    sc_band_plan_build(&g_plan, &b);
                    collect(&b, i, &g_b);
                    differ = !same_notes(&g_a, &g_b);
                }
                CHECK_MSG(differ, "%s: feel %d%s plays like %d", sc_style_id(k), f,
                          o == f ? " with newer parts" : "", o);
            }
}

/* Ticks a written place may be played at: straight, swung on the song's grid, or a triplet that is
 * left alone (or eased with the rest). Every seat of every feel and tier obeys it. */
static void test_swing(void)
{
    int sixteenths = 0, eased = 0, late = 0;
    for (int k = 0; k < sc_style_count(); ++k)
        for (int f = 0; f < sc_style_feel_count(k); ++f)
            for (int v = 0; v < 6; ++v) {
                sc_song s;
                band(&s, k, f, v % 3, 2, v >= 3);
                const int half = s.swing_grid == 8 ? SC_PPQ / 2 : SC_PPQ / 4;
                sixteenths += s.swing_grid == 16;
                eased += s.swing_ease && s.tempo_bpm > 140.0f;
                CHECK(s.swing_grid == 16 || s.swing_grid == 8);
                for (int seat = 0; seat < SC_MAX_SEATS; ++seat) {
                    collect(&s, seat, &g_a);
                    for (int i = 0; i < g_a.n; ++i) {
                        const int64_t at = g_a.v[i].tick;
                        if (g_a.v[i].roll) { /* a hit inside a roll divides the way to the next one */
                            CHECK(s.seats[seat].role == SC_SEAT_DRUMS);
                            continue;
                        }
                        bool ok = false;
                        for (int slot = 0; slot < 12 && !ok; ++slot) { /* 80 ticks each */
                            const int64_t w = at / SC_PPQ * SC_PPQ + slot * 80;
                            ok = at == sc_band_swing_tick(w, g_plan.swing, s.swing_grid) || at == w ||
                                 (s.swing_ease && at == sc_band_triplet_tick(w, g_plan.swing));
                        }
                        CHECK_MSG(ok, "%s feel %d seat %d plays at %d", sc_style_id(k), f, seat,
                                  (int)(at % SC_PPQ));
                        late += s.swing_grid == 16 && at % (2 * half) == half * g_plan.swing / 500;
                        /* swung 16ths leave the 8ths where they are */
                        if (s.swing_grid == 16 && at % SC_PPQ > SC_PPQ / 2 - 40 &&
                            at % SC_PPQ < SC_PPQ / 2 + 40)
                            CHECK(at % SC_PPQ == SC_PPQ / 2);
                    }
                }
            }
    CHECK(sixteenths > 0 && late > 100 && eased > 0);
}

/* Chords and bass on triplets meet a drummer on triplets, whatever the swing says. */
static void test_triplets(void)
{
    int checked = 0;
    for (int role = 0; role < 2; ++role)
        for (int p = 0; p < (role ? SC_BAND_BASS_COUNT : SC_BAND_COMP_COUNT); ++p) {
            if ((role ? sc_band_bass_figures[p].div : sc_band_comp_patterns[p].div) != 3)
                continue;
            for (int pct = 50; pct <= 67; pct += 17) {
                sc_song s;
                band(&s, 0, 0, 1, 2, false);
                s.seats[role ? SC_SEAT_BASS : SC_SEAT_CHORDS].feel.pattern = (uint8_t)(p + 1);
                s.swing_pct = (uint8_t)pct;
                sc_band_plan_build(&g_plan, &s);
                collect(&s, role ? SC_SEAT_BASS : SC_SEAT_CHORDS, &g_a);
                for (int i = 0; i < g_a.n; ++i)
                    CHECK_MSG(g_a.v[i].tick % (SC_PPQ / 3) == 0, "%s warps",
                              role ? sc_band_bass_figures[p].id : sc_band_comp_patterns[p].id);
                checked += g_a.n;
            }
        }
    CHECK(checked > 100);
    /* eased: monotonic, beats stay, the last triplet and a swung 8th still meet */
    CHECK(sc_band_swing_eased(100) == 667 && sc_band_swing_eased(140) == 667 &&
          sc_band_swing_eased(176) == 640 && sc_band_swing_eased(200) == 620 &&
          sc_band_swing_eased(240) == 600);
    for (int pm = 600; pm <= 667; ++pm) {
        for (int t = 1; t <= SC_PPQ; ++t)
            CHECK(sc_band_triplet_tick(t, pm) >= sc_band_triplet_tick(t - 1, pm));
        CHECK(sc_band_triplet_tick(SC_PPQ, pm) == SC_PPQ);
        CHECK(sc_band_triplet_tick(640, pm) == sc_band_swing_tick(480, pm, 8));
    }
}

/* What a lean says, on every limb of the drummer: ghosts and hats have their own, a timeline and the
 * kick have none. */
static void test_leans(void)
{
    int ghost = 0, hat = 0, line = 0;
    for (int k = 0; k < sc_style_count(); ++k)
        for (int f = 1; f < sc_style_feel_count(k); ++f) {
            sc_song s;
            band(&s, k, f, 2, 2, false);
            const int seat = sc_song_find_seat(&s, SC_SEAT_DRUMS);
            if (seat < 0)
                continue;
            s.seats[seat].feel.loose_ms = 0;
            sc_band_plan_build(&g_plan, &s);
            collect(&s, seat, &g_a);
            const sc_feel *l = &s.seats[seat].feel;
            const uint8_t info = sc_band_drum_infos[l->pattern - 1].flags;
            const double most = 1800.0 / s.tempo_bpm; /* 12 % of a 16th */
            for (int i = 0; i < g_a.n; ++i) {
                const sc_note *n = &g_a.v[i];
                if (n->tick == 0 || sc_band_drums_in_fill(&g_plan.seat[seat].drummer,
                                                          &g_plan.seat[seat].take.drums, n->tick))
                    continue;
                double want = -1000;
                const bool time = n->pitch == SC_BAND_DV_HH_CLOSED || n->pitch == SC_BAND_DV_RIDE;
                if (n->pitch == SC_BAND_DV_KICK || (time && (info & SC_BAND_INFO_BELL)) ||
                    (n->pitch == SC_BAND_DV_XSTICK && (info & SC_BAND_INFO_CLAVE))) {
                    want = 0;
                    line += n->pitch != SC_BAND_DV_KICK;
                } else if (time) {
                    want = l->hat_ms;
                    hat += want != 0;
                } else if (n->pitch == SC_BAND_DV_SNARE && n->accent == 0) {
                    want = l->ghost_ms;
                    ghost += want != 0;
                }
                if (want > most)  want = most;
                if (want > -1000 && want < -most) want = -most;
                CHECK_MSG(want <= -1000 || fabs(n->offset_frames / 48.0 - want) < 0.03,
                          "%s feel %d voice %d tick %d: %.2f ms, not %.2f", sc_style_id(k), f,
                          n->pitch, (int)n->tick, n->offset_frames / 48.0, want);
            }
        }
    CHECK(ghost > 20 && hat > 20 && line > 20);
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

/* Every feel, the tiers in turn, on the engines in turn: the loop comes round exactly. One feel of
 * each style is printed as well, and that is what is heard: a print starts with four seconds that
 * nobody hears, so it costs more than the loop does. Two bars at 240 BPM each: this runs under
 * emulation too. */
static void test_exact(void)
{
    int at = 0;
    unsigned engines = 0, tiers = 0; /* printed */
    for (int k = 0; k < sc_style_count(); ++k)
        for (int f = 0; f < sc_style_feel_count(k); ++f, ++at)
        /* the later engines come on top, with the feel that is printed: the others stay with the feels they had */
        for (int more = 0; more < (f == k % sc_style_feel_count(k) ? 5 : 1); ++more) {
            const int engine = more ? SC_ENGINE_SAMPLER + more - 1 : at % SC_ENGINE_SAMPLER;
            sc_song s;
            sc_print p;
            band(&s, k, f, at % 3, 2, at % 2 != 0);
            for (int i = 0; i < SC_MAX_SEATS; ++i)
                s.seats[i].print = 1;
            s.tempo_bpm = 240.0f;
            sc_song_set_engine(&s, (uint8_t)engine);
            sc_song_compile(&s);
            const size_t loop = (size_t)sc_song_loop_frames(&s, RATE);
            test_engine t = te_make(RATE, 256u);
            te_post_song(&t, &s);
            te_post(&t, SC_CMD_PLAY);
            float *x = te_render(&t, 3 * loop, 256);
            te_free(&t);
            CHECK_MSG(!memcmp(x + 2 * loop, x + 4 * loop, 2 * loop * sizeof(float)),
                      "%s feel %d: the loop changes", sc_style_id(k), f);
            if (f != k % sc_style_feel_count(k)) {
                free(x);
                continue;
            }
            engines |= 1u << s.seats[SC_SEAT_CHORDS].patch.engine;
            tiers |= 1u << at % 3;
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
    CHECK(engines == (1u << SC_ENGINE_COUNT) - 1 && tiers == 7u);
}

int main(void)
{
    test_numbers();
    test_getters();
    test_differ();
    test_swing();
    test_triplets();
    test_leans();
    test_exact();
    return test_finish("test_band_feels");
}
