/* Takes: the same song with other take seeds. Every style and tier has to give another
 * performance of the same part from the chords, the bass and the drummer, and the same seed
 * has to give the same notes. Run with an argument to print the full table. */
#include "test_util.h"
#include "pedal_rule.h"
#include "sc_internal.h"

#include "band_plan.h"
#include "band_tables.h"

#include <time.h>

#define RATE  48000u
#define CAP   4096
#define TAKES 9 /* take 0 and eight others */
#define BAR   SC_TICKS_PER_BAR_44
#define SONGS 4

typedef struct notes { int n; sc_note v[CAP]; } notes;

static sc_band_plan g_plan;
static notes g_take[TAKES], g_again;

static const char *const k_role[3] = { "chords", "bass", "drums" };
static const uint8_t k_roles[3] = { SC_SEAT_CHORDS, SC_SEAT_BASS, SC_SEAT_DRUMS };

static void chord(sc_chord *c, uint8_t degree, int seventh, uint8_t bass_iv, uint16_t len,
                  uint8_t push)
{
    sc_slot f;
    memset(&f, 0, sizeof f);
    f.degree = degree;
    f.seventh = (uint8_t)seventh;
    f.bass_iv = bass_iv;
    memset(c, 0, sizeof *c);
    sc_slot_pack(c->h, &f);
    c->top_tone = -1;
    c->top_octave = 4;
    c->length_16ths = len;
    c->push = push;
}

/* 0: the demo's four bars. 1: eight bars. 2: a minor turn. 3: two chords a bar, a held chord,
 * pushes (one across the seam), sevenths and a slash bass. */
static void make_song(sc_song *s, int which)
{
    sc_song_demo(s);
    if (which == 1)
        CHECK(sc_song_apply_progression(s, SC_BAND_PROG_I_vi_ii_V_cycle));
    if (which == 2)
        CHECK(sc_song_apply_progression(s, SC_BAND_PROG_andalusian));
    if (which == 3) {
        s->chord_count = 6;
        chord(&s->chords[0], 0, SC_SEV_MAJ7, 0, 16, SC_PUSH_8TH);
        chord(&s->chords[1], 5, SC_SEV_B7, 0, 8, SC_PUSH_NONE);
        chord(&s->chords[2], 4, SC_SEV_NONE, 4, 8, SC_PUSH_NONE);
        chord(&s->chords[3], 3, SC_SEV_MAJ7, 0, 32, SC_PUSH_8TH);
        chord(&s->chords[4], 1, SC_SEV_B7, 0, 16, SC_PUSH_NONE);
        chord(&s->chords[5], 4, SC_SEV_B7, 0, 16, SC_PUSH_16TH);
        sc_song_compile(s);
    }
}

/* As sc_render and the app make a take. */
static void retake(sc_song *s, uint32_t k)
{
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s->seats[i].take_seed ^= k * 0x9e3779b9u;
}

static void collect(const sc_song *s, int seat, notes *out)
{
    out->n = 0;
    for (int64_t t = 0; t < g_plan.tl.total_ticks; t += SC_TICKS_PER_16)
        out->n += sc_band_seat_notes(&g_plan, s, seat, t, t + SC_TICKS_PER_16, RATE,
                                     out->v + out->n, CAP - out->n);
    CHECK(out->n < CAP);
}

/* Share of the notes of two takes with no partner of the same start and pitch. */
static double differ(const notes *a, const notes *b)
{
    static uint8_t used[CAP];
    int same = 0, lo = 0;
    memset(used, 0, sizeof used);
    for (int i = 0; i < a->n; ++i) {
        while (lo < b->n && b->v[lo].tick < a->v[i].tick)
            ++lo;
        for (int j = lo; j < b->n && b->v[j].tick == a->v[i].tick; ++j)
            if (!used[j] && b->v[j].pitch == a->v[i].pitch) {
                used[j] = 1;
                ++same;
                break;
            }
    }
    return a->n + b->n ? 1.0 - 2.0 * same / (a->n + b->n) : 0.0;
}

static double g_mean[SC_BAND_STYLE_COUNT][3][3];  /* style, tier, role: between two takes */
static double g_least[3] = { 1, 1, 1 }, g_most[3]; /* role: a take against take 0 */

/* Notes of one voice group sounding at once, before feel stretches them. */
static bool bass_overlaps(const sc_band_bass_plan *p, int32_t total)
{
    for (int i = 0; i < p->count; ++i) {
        const sc_band_bass_note *a = &p->note[i], *b = &p->note[(i + 1) % p->count];
        int32_t next = i + 1 < p->count ? b->tick : b->tick + total;
        if (a->length == 0 || a->tick + a->length > next)
            return true;
    }
    return false;
}

/* Without the shaker: he plays on under every take, and his strokes only thin out what the rest changes. So does
 * the scraper of cumbia, which is an open and two closed strokes of the hand kit's hats on every beat. */
static const notes *no_shaker(int style, const notes *from, notes *to)
{
    to->n = 0;
    for (int i = 0; i < from->n; ++i)
        if (from->v[i].pitch != SC_BAND_DV_SHAKER &&
            (style != SC_BAND_STYLE_cumbia ||
             (from->v[i].pitch != SC_BAND_DV_HH_OPEN && from->v[i].pitch != SC_BAND_DV_HH_CLOSED)))
            to->v[to->n++] = from->v[i];
    return to;
}

static void test_styles(void)
{
    /* least share for six takes of eight, and the most any take may reach, against take 0. A move
     * in the A bars is heard twice in a phrase, so a comp of few hits gets a little over half */
    static const double least[3] = { 0.03, 0.03, 0.02 }, most[3] = { 0.55, 0.50, 0.30 };
    for (int i = 0; i < SC_BAND_STYLE_COUNT * 9; ++i)
        g_mean[i / 9][i / 3 % 3][i % 3] = -1.0; /* not looked at: under an emulator most are not */
    FOR_PLAYED_STYLES(k, 0)
        for (int tier = 0; tier < 3; ++tier)
            for (int r = 0; r < 3; ++r) {
                g_mean[k][tier][r] = 0.0;
                for (int which = 0; which < SONGS; ++which) {
                    int seat = -1, lo = 127, hi = 0;
                    bool still = false, blocks = false;
                    for (uint32_t t = 0; t < TAKES; ++t) {
                        sc_song s;
                        make_song(&s, which);
                        CHECK(sc_song_apply_style(&s, k, 0, tier, false));
                        retake(&s, t);
                        seat = sc_song_find_seat(&s, k_roles[r]);
                        if (seat < 0)
                            break;
                        still = r == 1 && only_tied(s.seats[seat].feel.pattern - 1); /* in every take */
                        blocks = r == 0 && (sc_band_comp_patterns[s.seats[seat].feel.pattern - 1].flags &
                                            SC_BAND_PAT_PARALLEL);
                        sc_band_plan_build(&g_plan, &s);
                        collect(&s, seat, &g_take[t]);
                        sc_song other;
                        make_song(&other, (which + 1) % SONGS); /* no trace of an earlier plan */
                        sc_band_plan_build(&g_plan, &other);
                        sc_band_plan_build(&g_plan, &s);
                        collect(&s, seat, &g_again);
                        CHECK(g_again.n == g_take[t].n &&
                              !memcmp(g_again.v, g_take[t].v, (size_t)g_again.n * sizeof(sc_note)));
                        for (int i = 0; i < g_take[t].n; ++i) {
                            int m = g_take[t].v[i].pitch;
                            if (t == 0) {
                                lo = m < lo ? m : lo;
                                hi = m > hi ? m : hi;
                            } else if (r == 0) {
                                /* one move of the cold stab puts in the root and the fifth alone, which sit lower */
                                const int floor = s.seats[seat].feel.pattern - 1 == SC_BAND_COMP_electro_cold ? 40 : 48;
                                CHECK_MSG(m >= (lo < floor ? lo : floor) && m <= (hi > 76 ? hi : 76),
                                          "%s: chord note %d", sc_style_id(k), m);
                            } else if (r == 1) {
                                CHECK_MSG(m >= 28 && m <= 51, "%s: bass note %d", sc_style_id(k), m);
                            }
                        }
                    }
                    if (seat < 0) {
                        g_mean[k][tier][r] = -1.0;
                        break;
                    }
                    int varied = 0;
                    for (int t = 1; t < TAKES; ++t) {
                        double d = differ(&g_take[0], &g_take[t]);
                        static notes a, b;
                        /* chords moved as one block are never turned over: their moves are all that varies */
                        varied += (r == 2 ? differ(no_shaker(k, &g_take[0], &a), no_shaker(k, &g_take[t], &b)) : d) >=
                                  (blocks ? 0.025 : least[r]);
                        if (d < g_least[r]) g_least[r] = d;
                        if (d > g_most[r])  g_most[r] = d;
                        CHECK_MSG(d <= most[r], "%s tier %d song %d take %d: %s "
                                  "differ by %.0f%%", sc_style_id(k), tier, which, t, k_role[r],
                                  100.0 * d);
                    }
                    CHECK_MSG(varied >= 6 || still, "%s tier %d song %d: the %s vary in %d takes of 8",
                              sc_style_id(k), tier, which, k_role[r], varied);
                    double sum = 0.0;
                    int pairs = 0;
                    for (int a = 0; a < 8; ++a)
                        for (int b = a + 1; b < 8; ++b, ++pairs)
                            sum += differ(&g_take[a], &g_take[b]);
                    g_mean[k][tier][r] += sum / pairs / SONGS;
                }
            }
}

static bool in_scale(const sc_harmony_frame *f, int iv)
{
    for (int k = 0; k < 7; ++k)
        if (f->scale_iv[k] == iv)
            return true;
    return (f->stated_mask >> iv) & 1;
}

/* Every figure over every progression in every key: takes stay in the chord scale and the
 * register, sound one note at a time, and strike each chord as the home take does. */
static void test_bass(void)
{
    static sc_band_bass_plan home;
    for (int g = 0; g < SC_BAND_BASS_COUNT; ++g) {
        if (sc_band_bass_figures[g].generator != SC_BAND_GEN_PATTERN)
            continue;
        long out = 0, range = 0, strikes = 0, order = 0;
        for (int p = 0; p < SC_BAND_PROG_COUNT; ++p)
            for (int key = 0; key < 12; ++key)
                for (uint32_t t = 0; t < 5; ++t) {
                    sc_song s;
                    sc_song_demo(&s);
                    s.key_root = (uint8_t)key;
                    sc_song_apply_progression(&s, p);
                    if (key & 1) {
                        s.chords[0].push = SC_PUSH_8TH;
                        s.chords[1].push = SC_PUSH_16TH;
                        sc_song_compile(&s);
                    }
                    s.seats[SC_SEAT_BASS].feel.pattern = (uint8_t)(g + 1);
                    retake(&s, t);
                    sc_band_plan_build(&g_plan, &s);
                    const sc_band_timeline *tl = &g_plan.tl;
                    const sc_band_bass_plan *line = &g_plan.bass[g_plan.seat[SC_SEAT_BASS].index];
                    if (t == 0)
                        home = *line;
                    order += bass_overlaps(line, tl->total_ticks);
                    for (int i = 0; i < line->count; ++i) {
                        const sc_band_bass_note *n = &line->note[i];
                        int w = sc_band_window_at(tl, n->tick);
                        const sc_harmony_frame *f = &s.frames[tl->win[w].slot];
                        out += (n->hold & SC_BAND_B_PEDAL) ? !pedal_rule(&s, f, n, n->tick == tl->win[w].start)
                                                           : !in_scale(f, (n->pitch + 120 - f->root_pc) % 12);
                        range += n->pitch < 28 || n->pitch > 51;
                    }
                    for (int w = 0; w < tl->count; ++w) {
                        const sc_band_bass_note *a = NULL, *b = NULL;
                        for (int i = 0; i < line->count; ++i)
                            if (line->note[i].tick == tl->win[w].start) a = &line->note[i];
                        for (int i = 0; i < home.count; ++i)
                            if (home.note[i].tick == tl->win[w].start) b = &home.note[i];
                        if (!a != !b && ((a ? a : b)->hold & SC_BAND_B_TIE)) { /* one rings on: the same note */
                            a = sounding(line, tl->win[w].start);
                            b = sounding(&home, tl->win[w].start);
                        }
                        strikes += !a != !b || (a && a->pitch != b->pitch);
                    }
                }
        CHECK_MSG(!out && !range && !strikes && !order,
                  "%s: %ld out of scale, %ld out of range, %ld strikes moved, %ld overlaps",
                  sc_band_bass_figures[g].id, out, range, strikes, order);
    }
}

/* The walking line over every progression in every key: a take has the home take's rhythm, stays
 * in the register, and leaps no wider than an octave where the home take did not either. */
static void test_walking(void)
{
    static sc_band_bass_plan home;
    long total = 0, high = 0, moved = 0;
    for (int p = 0; p < SC_BAND_PROG_COUNT; ++p)
        for (int key = 0; key < 12; ++key) {
            int home_leap = 0;
            for (uint32_t t = 0; t < TAKES; ++t) {
                sc_song s;
                sc_song_demo(&s);
                s.key_root = (uint8_t)key;
                sc_song_apply_progression(&s, p);
                if (key & 1)
                    s.chords[0].push = SC_PUSH_8TH;
                sc_song_compile(&s);
                s.seats[SC_SEAT_BASS].feel.pattern = SC_BAND_BASS_walking + 1;
                retake(&s, t);
                sc_band_plan_build(&g_plan, &s);
                const sc_band_bass_plan *line = &g_plan.bass[g_plan.seat[SC_SEAT_BASS].index];
                if (t == 0)
                    home = *line;
                CHECK(line->count == home.count);
                int leap = 0;
                for (int i = 0; i < line->count; ++i) {
                    const sc_band_bass_note *n = &line->note[i], *h = &home.note[i];
                    int d = abs(n->pitch - line->note[(i + 1) % line->count].pitch);
                    leap = d > leap ? d : leap;
                    CHECK(n->tick == h->tick && n->length == h->length && n->pitch >= 28 &&
                          n->pitch <= 51);
                    ++total;
                    high += n->pitch > 43;
                    moved += n->pitch != h->pitch;
                }
                if (t == 0)
                    home_leap = leap;
                CHECK_MSG(leap <= 12 || leap <= home_leap, "%s key %d take %u: a leap of %d",
                          sc_progression_id(p), key, (unsigned)t, leap);
            }
        }
    CHECK(moved > 0 && high * 50 < total);
}

/* The chord types the progressions do not have, under every figure: a take breaks none of the
 * rules for power, sus, altered-fifth and minor-major chords. */
static void test_bass_chord_types(void)
{
    static const int8_t type[][2] = {
        { SC_TRIAD_POWER, 0 }, { SC_TRIAD_AUG, 0 }, { SC_TRIAD_AUG, SC_SEV_MAJ7 },
        { SC_TRIAD_MIN, SC_SEV_MAJ7 }, { SC_TRIAD_DIM, 0 }, { SC_TRIAD_DIM, SC_SEV_DIM7 },
        { SC_TRIAD_SUS4, SC_SEV_B7 }, { SC_TRIAD_SUS2, 0 } };
    static const uint16_t length[4] = { 16, 8, 24, 16 };
    for (int g = 0; g < SC_BAND_BASS_COUNT; ++g)
        for (size_t k = 0; k < sizeof type / sizeof type[0]; ++k)
            for (uint32_t t = 1; t < 25; ++t) {
                if (sc_band_bass_figures[g].generator != SC_BAND_GEN_PATTERN)
                    continue;
                sc_song s;
                sc_song_demo(&s);
                s.key_root = (uint8_t)(t % 12);
                for (int i = 0; i < 4; ++i) {
                    sc_slot f;
                    memset(&f, 0, sizeof f);
                    f.degree = (uint8_t)((t + (uint32_t)i * 3u) % 7u);
                    f.triad_explicit = 1;
                    f.triad = (uint8_t)type[k][0];
                    f.seventh = (uint8_t)type[k][1];
                    sc_slot_pack(s.chords[i].h, &f);
                    s.chords[i].length_16ths = length[i];
                }
                s.chords[2].push = SC_PUSH_8TH;
                sc_song_compile(&s);
                s.seats[SC_SEAT_BASS].feel.pattern = (uint8_t)(g + 1);
                retake(&s, t);
                sc_band_plan_build(&g_plan, &s);
                const sc_band_timeline *tl = &g_plan.tl;
                const sc_band_bass_plan *line = &g_plan.bass[g_plan.seat[SC_SEAT_BASS].index];
                for (int i = 0; i < line->count; ++i) {
                    const sc_band_bass_note *n = &line->note[i];
                    const sc_band_bass_note *nx = &line->note[(i + 1) % line->count];
                    const sc_harmony_frame *f =
                        &s.frames[tl->win[sc_band_window_at(tl, n->tick)].slot];
                    int iv = (n->pitch + 120 - f->root_pc) % 12;
                    int nr = s.frames[tl->win[sc_band_window_at(tl, nx->tick)].slot].root_pc;
                    bool ok = n->pitch >= 28 && n->pitch <= 51;
                    if (f->flags & SC_HF_FIFTH_ALTERED) ok = ok && iv != 7;
                    if (f->family == SC_FAM_POWER)      ok = ok && (iv == 0 || iv == 7);
                    if (f->flags & SC_HF_NO_THIRD)      ok = ok && iv != 3 && iv != 4;
                    if (f->family == SC_FAM_MINMAJ && iv == 11)
                        ok = ok && n->tick % (2 * SC_PPQ) != 0 &&
                             (nx->pitch % 12 == f->root_pc || nx->pitch % 12 == nr);
                    if (n->hold & SC_BAND_B_PEDAL)
                        ok = n->pitch >= 28 && n->pitch <= 51 && pedal_rule(&s, f, n, false);
                    CHECK_MSG(ok, "%s, triad %d seventh %d, take %u: interval %d at %d",
                              sc_band_bass_figures[g].id, type[k][0], type[k][1], (unsigned)t, iv,
                              (int)n->tick);
                }
            }
}

/* Voicings: a take plays the same chord tones, in order, keeps a pinned top, and a template
 * the user picked is played as it is. The pad stays clear of the chords. */
static void test_voicings(void)
{
    static sc_band_plan home;
    int turned = 0;
    for (int p = 0; p < SC_BAND_PROG_COUNT; ++p)
        for (int key = 0; key < 12; ++key)
            for (int mode = 0; mode < 4; ++mode) /* plain, rich, pinned, a template */
                for (uint32_t t = 0; t < 5; ++t) {
                    sc_song s;
                    sc_song_demo(&s);
                    s.key_root = (uint8_t)key;
                    sc_song_apply_progression(&s, p);
                    for (int i = 0; mode == 2 && i < s.chord_count; ++i)
                        s.chords[i].top_tone = 0;
                    sc_song_compile(&s);
                    CHECK(sc_song_apply_style(&s, SC_BAND_STYLE_synthwave, 0, 1, false));
                    s.seats[SC_SEAT_CHORDS].feel.pattern = SC_BAND_COMP_vamp_half + 1;
                    s.seats[SC_SEAT_CHORDS].feel.voicing = mode == 3 ? 1 : 0;
                    int pad = sc_song_find_seat(&s, SC_SEAT_SECTION);
                    s.seats[SC_SEAT_CHORDS].richness = s.seats[pad].richness = mode == 1 ? 3 : 0;
                    retake(&s, t);
                    sc_band_plan_build(&g_plan, &s);
                    if (t == 0) {
                        home = g_plan;
                        continue;
                    }
                    for (int i = 0; i < s.chord_count; ++i)
                        for (int seat = 0; seat < 2; ++seat) {
                            const int at = seat ? pad : SC_SEAT_CHORDS;
                            const sc_band_voicing *v = &g_plan.seat[at].voicing[i];
                            const sc_band_voicing *h = &home.seat[at].voicing[i];
                            unsigned pcs = 0, hpcs = 0;
                            bool ok = v->count >= 1 && v->count <= SC_MAX_CHORD_NOTES;
                            for (int j = 0; j < v->count; ++j) {
                                pcs |= 1u << v->midi[j] % 12;
                                ok = ok && (j == 0 || v->midi[j] > v->midi[j - 1]) &&
                                     v->midi[j] <= (seat ? 84 : 76);
                            }
                            for (int j = 0; j < h->count; ++j)
                                hpcs |= 1u << h->midi[j] % 12;
                            bool same = !memcmp(v, h, sizeof *v);
                            if (seat == 0) /* the pad picks its tones around the chords */
                                ok = ok && pcs == hpcs && v->count == h->count;
                            else if (h->midi[0] > home.seat[SC_SEAT_CHORDS].voicing[i].midi[
                                         home.seat[SC_SEAT_CHORDS].voicing[i].count - 1])
                                ok = ok && v->midi[0] >= 52;
                            if (mode >= 2 && seat == 0)
                                ok = ok && same;
                            turned += !same;
                            CHECK_MSG(ok, "%s key %d mode %d take %u chord %d %s", sc_progression_id(p),
                                      key, mode, (unsigned)t, i, seat ? "pad" : "chords");
                        }
                }
    CHECK(turned > 0);
}

/* Through the engine: nothing dropped, two engines agree, loop 3 equals loop 2, nothing passes
 * the ceiling and no more voices are stolen than by patterns that ring anyway. */
static void test_engine_takes(void)
{
    static const uint32_t block[2] = { 256u, 331u };
    FOR_PLAYED_STYLES(k, 1)
        for (int tier = 0; tier < 3; ++tier) {
            int stolen[2] = { 0, 0 };
            for (uint32_t t = 0; t < 3; t += 1 + (uint32_t)tier) {
                sc_song s;
                make_song(&s, 0);
                CHECK(sc_song_apply_style(&s, k, 0, tier, false));
                s.seats[SC_SEAT_ARP].enabled = s.seats[SC_SEAT_ARP].feel.pattern > 0; /* a second part */
                retake(&s, t);
                const size_t L = (size_t)sc_song_loop_frames(&s, RATE);
                float *b[2];
                for (int e = 0; e < 2; ++e) {
                    test_engine te = te_make(RATE, 512u);
                    te_post_song(&te, &s);
                    te_post(&te, SC_CMD_PLAY);
                    b[e] = te_render(&te, 3 * L, block[e]);
                    sc_stats st;
                    sc_engine_stats(te.e, &st);
                    CHECK(te.e->queue.dropped == 0);
                    CHECK_MSG(te.e->lim_env < 0.7943f * SC_OUTPUT_GAIN, "%s tier %d", sc_style_id(k), tier);
                    stolen[t > 0] = st.voices_stolen > stolen[t > 0] ? st.voices_stolen
                                                                     : stolen[t > 0];
                    te_free(&te);
                }
                CHECK_MSG(!memcmp(b[0], b[1], 6 * L * sizeof(float)), "%s: two engines differ",
                          sc_style_id(k));
                CHECK_MSG(!memcmp(b[0] + 2 * L, b[0] + 4 * L, 2 * L * sizeof(float)),
                          "%s tier %d take %u: loop 3 differs from loop 2", sc_style_id(k), tier,
                          (unsigned)t);
                float peak = buf_peak(b[0], 6 * L);
                CHECK_MSG(peak > 0.01f && peak <= 0.95f, "%s tier %d take %u peaks at %.3f",
                          sc_style_id(k), tier, (unsigned)t, (double)peak);
                free(b[0]);
                free(b[1]);
            }
            CHECK_MSG(stolen[0] ? stolen[1] <= 2 * stolen[0] : stolen[1] == 0,
                      "%s tier %d: a take steals %d voices, take 0 %d", sc_style_id(k), tier,
                      stolen[1], stolen[0]);
        }
}

/* Informational: plan builds, take 0 against another take, mean over all styles. */
static void print_cost(void)
{
    double us[2];
    for (uint32_t t = 0; t < 2; ++t) {
        const int reps = 1000;
        double sum = 0.0;
        for (int k = 0; k < sc_style_count(); ++k) {
            sc_song s;
            make_song(&s, 1);
            sc_song_apply_style(&s, k, 0, 1, false);
            retake(&s, t);
            clock_t a = clock();
            for (int i = 0; i < reps; ++i)
                sc_band_plan_build(&g_plan, &s);
            sum += (double)(clock() - a) / CLOCKS_PER_SEC * 1e6 / reps;
        }
        us[t] = sum / sc_style_count();
    }
    /* the longest loop, every seat playing, two walking lines */
    sc_song s;
    sc_song_demo(&s);
    sc_song_apply_style(&s, SC_BAND_STYLE_jazz, 0, 1, false);
    s.chord_count = SC_MAX_CHORDS;
    for (int i = 0; i < SC_MAX_CHORDS; ++i) {
        s.chords[i] = s.chords[i % 4];
        s.chords[i].length_16ths = 16;
        s.chords[i].push = SC_PUSH_8TH;
    }
    s.seats[2] = s.seats[SC_SEAT_CHORDS];
    s.seats[3] = s.seats[SC_SEAT_BASS];
    s.seats[3].take_seed ^= 1u;
    for (int p = 4; p < SC_MAX_SEATS; ++p)
        if (s.seats[p].role == SC_SEAT_SECTION || !s.seats[p].enabled) {
            s.seats[p].role = SC_SEAT_SECTION;
            s.seats[p].enabled = 1;
            s.seats[p].feel.pattern = 1;
        }
    sc_song_compile(&s);
    for (uint32_t t = 0; t < 2; ++t) {
        retake(&s, t);
        clock_t a = clock();
        for (int i = 0; i < 5000; ++i)
            sc_band_plan_build(&g_plan, &s);
        printf("plan build, every seat, 32 bars, take %u: %.1f us\n", (unsigned)t,
               (double)(clock() - a) / CLOCKS_PER_SEC * 1e6 / 5000);
    }
    printf("plan build, a style, 8 bars: %.1f us at take 0, %.1f us at take 1; plan %u bytes\n",
           us[0], us[1], (unsigned)sizeof(sc_band_plan));
}

int main(int argc, char **argv)
{
    CHECK_MSG(sc_band_moves_in_order(), "the rows of a moves table are not sorted by pattern");
    (void)argv;
    test_styles();
    test_bass();
    test_walking();
    test_bass_chord_types();
    test_voicings();
    test_engine_takes();
    print_cost();
    for (int r = 0; r < 3; ++r)
        printf("%s against take 0: %.1f to %.1f %% of the notes\n", k_role[r], 100.0 * g_least[r],
               100.0 * g_most[r]);
    for (int tier = argc > 1 ? 0 : 1; tier < (argc > 1 ? 3 : 2); ++tier) {
        printf("tier %d: mean %% of notes that differ between two takes (chords, bass, drums)\n",
               tier);
        for (int k = 0; k < sc_style_count(); ++k) {
            printf("  %-14s", sc_style_id(k));
            for (int r = 0; r < 3; ++r)
                if (g_mean[k][tier][r] < 0.0) printf("     -");
                else printf(" %5.1f", 100.0 * g_mean[k][tier][r]);
            printf("\n");
        }
    }
    return test_finish("test_band_takes");
}
