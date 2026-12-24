/* The bass player: every reference case through the generators and through the plan,
 * plus hand-written cases for pushes, long chords and two-bar figures. */
#include "test_util.h"

#include "band_bass.h"
#include "band_tables.h"

typedef struct vec_chord { uint8_t root_pc; uint16_t iv_mask; int32_t start, end; } vec_chord;
typedef struct vec_note { int32_t tick, end; uint8_t pitch, tier; } vec_note;
typedef struct vec_bass {
    uint8_t figure; uint32_t seed; int first_chord, chord_count, first_note, note_count;
} vec_bass;
#include "vectors/bass_vectors.inc"

#define MAX_NOTES SC_BAND_BASS_MAX_NOTES
#define MAJ 0x091u
#define MIN 0x089u

static int g_plan_cases;

static bool same_notes(const sc_band_bass_note *n, int count, const vec_bass *v)
{
    if (count != v->note_count)
        return false;
    for (int i = 0; i < count; ++i) {
        const vec_note *w = &vec_notes[v->first_note + i];
        if (n[i].tick != w->tick || n[i].tick + n[i].length != w->end ||
            n[i].pitch != w->pitch || n[i].tier != w->tier) {
            fprintf(stderr, "note %d: tick %d end %d pitch %d tier %d, expected %d %d %d %d\n",
                    i, (int)n[i].tick, (int)n[i].tick + n[i].length, n[i].pitch, n[i].tier,
                    (int)w->tick, (int)w->end, w->pitch, w->tier);
            return false;
        }
    }
    return true;
}

static void run_vectors(const char *name, const vec_bass *v, int cases)
{
    static sc_band_bass_note out[MAX_NOTES];
    static sc_band_bass_plan plan;
    int passed = 0;
    for (int c = 0; c < cases; ++c, ++v) {
        sc_band_bass_seg seg[SC_MAX_CHORDS];
        sc_song song = { 0 };
        for (int i = 0; i < v->chord_count; ++i) {
            const vec_chord *ch = &vec_chords[v->first_chord + i];
            seg[i].grid = seg[i].start = ch->start;
            seg[i].end = ch->end;
            seg[i].iv_mask = ch->iv_mask;
            seg[i].root_pc = ch->root_pc;
            song.chords[i].length_16ths = (uint16_t)((ch->end - ch->start) / SC_TICKS_PER_16);
            song.frames[i].root_pc = ch->root_pc;
            song.frames[i].stated_mask = ch->iv_mask;
        }
        song.chord_count = (uint8_t)v->chord_count;

        sc_band_rng rng;
        sc_band_rng_seed(&rng, v->seed);
        int gen = sc_band_bass_figures[v->figure].generator, n = 0;
        if (gen == SC_BAND_GEN_WALKING)
            n = sc_band_bass_walk(seg, v->chord_count, &rng, out, MAX_NOTES);
        else if (gen == SC_BAND_GEN_COUNTERLINE)
            n = sc_band_bass_counterline(seg, v->chord_count, &rng, out, MAX_NOTES);
        else
            for (int i = 0; i < v->chord_count; ++i)
                n += sc_band_bass_pattern(v->figure, &seg[i], 0, out + n, MAX_NOTES - n);
        bool ok = same_notes(out, n, v);
        CHECK_MSG(ok, "%s case %d", name, c);
        passed += ok;

        /* The same notes through timeline, segments and plan. A two-bar figure differs on
         * purpose: its bar follows the loop (see test_two_bar_figure). */
        if (sc_band_bass_figures[v->figure].bars == 2)
            continue;
        sc_band_timeline tl;
        sc_band_timeline_build(&tl, &song);
        sc_band_bass_plan_build(&plan, &tl, song.frames, v->figure, v->seed);
        CHECK_MSG(same_notes(plan.note, plan.count, v), "%s case %d via the plan", name, c);
        ++g_plan_cases;
    }
    printf("%s vectors: %d of %d cases match\n", name, passed, cases);
}

static void chord(sc_song *s, int root, unsigned mask, int length_16ths, uint8_t push)
{
    int i = s->chord_count++;
    s->chords[i].length_16ths = (uint16_t)length_16ths;
    s->chords[i].push = push;
    s->frames[i].root_pc = (uint8_t)root;
    s->frames[i].stated_mask = (uint16_t)mask;
}

static const sc_band_bass_plan *build(const sc_song *s, uint8_t figure, uint32_t seed)
{
    static sc_band_bass_plan plan;
    sc_band_timeline tl;
    sc_band_timeline_build(&tl, s);
    sc_band_bass_plan_build(&plan, &tl, s->frames, figure, seed);
    return &plan;
}

static bool is_note(const sc_band_bass_note *n, int tick, int length, int pitch)
{
    return n->tick == tick && n->length == length && n->pitch == pitch;
}

static void test_register(void)
{
    CHECK(sc_band_bass_root(4, 0) == 28 && sc_band_bass_root(3, 0) == 39);
    CHECK(sc_band_bass_root(7, 0) == 43 - 12 && sc_band_bass_root(2, 12) == 38);
    CHECK(sc_band_bass_root(3, 12) == 39); /* stays above the floor */
    CHECK(sc_band_bass_nearest(6, 36) == 42 && sc_band_bass_nearest(7, 36) == 31);
    CHECK(sc_band_bass_nearest(-5, 36) == 31);
    for (int m = -40; m < 140; ++m) {
        int c = sc_band_bass_clamp(m);
        CHECK(c >= 28 && c <= 50 && (c - m) % 12 == 0);
        CHECK(m < 28 || m > 50 || c == m);
    }
}

static void test_pushes(void)
{
    sc_song s = { 0 };
    chord(&s, 0, MAJ, 16, SC_PUSH_NONE);
    chord(&s, 5, MAJ, 16, SC_PUSH_8TH);
    const sc_band_bass_plan *p = build(&s, SC_BAND_BASS_root_pump, 1);
    /* C fills seven 8ths, F arrives on the last one, tied over the bar line; the rest of
     * the bar stays on the grid. */
    CHECK(p->count == 15);
    CHECK(is_note(&p->note[6], 2880, 432, 36));
    CHECK(is_note(&p->note[7], 3360, 480 + 432, 29) && p->note[7].tier == 2);
    CHECK(is_note(&p->note[8], 4320, 432, 29));

    p = build(&s, SC_BAND_BASS_sustained_root, 1);
    CHECK(p->count == 2 && is_note(&p->note[0], 0, 3360, 36));
    CHECK(is_note(&p->note[1], 3360, 4320, 29));

    /* A walking bar shortened by an 8th keeps four notes, the last one cut short. */
    p = build(&s, SC_BAND_BASS_walking, 1);
    CHECK(p->count == 8);
    CHECK(p->note[3].tick == 2880 && p->note[3].length == 480);
    CHECK(p->note[4].tick == 3360 && p->note[4].length == 480 + 864);
    CHECK(p->note[5].tick == 4800);

    /* The counter-line's approach moves off the 8th the push took. */
    for (uint32_t seed = 0; seed < 32; ++seed) {
        p = build(&s, SC_BAND_BASS_soul_counterline, seed);
        int i = 0;
        while (i + 1 < p->count && p->note[i + 1].tick < 3360)
            ++i;
        CHECK(p->note[i].tick == 2880 && abs(p->note[i].pitch - 41) == 1);
        CHECK(p->note[i + 1].tick == 3360 && p->note[i + 1].pitch == 29);
    }

    /* Chord 0 pushed: its first note is at the end of the loop, ringing over the seam. */
    memset(&s, 0, sizeof s);
    chord(&s, 0, MAJ, 16, SC_PUSH_8TH);
    chord(&s, 5, MAJ, 16, SC_PUSH_NONE);
    p = build(&s, SC_BAND_BASS_root_pump, 1);
    CHECK(p->count == 15 && is_note(&p->note[0], 480, 432, 36));
    CHECK(is_note(&p->note[14], 7200, 480 + 432, 36));
}

static void test_long_chords(void)
{
    /* Two bars of one chord play like two one-bar chords. */
    sc_song a = { 0 }, b = { 0 };
    chord(&a, 9, MIN, 32, SC_PUSH_NONE);
    chord(&a, 2, MIN, 8, SC_PUSH_NONE);
    chord(&b, 9, MIN, 16, SC_PUSH_NONE);
    chord(&b, 9, MIN, 16, SC_PUSH_NONE);
    chord(&b, 2, MIN, 8, SC_PUSH_NONE);
    for (uint8_t f = 0; f < SC_BAND_BASS_COUNT; ++f) {
        sc_band_bass_plan pa = *build(&a, f, 77);
        CHECK(memcmp(&pa, build(&b, f, 77), sizeof pa) == 0);
    }
    /* A chord starting on beat 3 realigns with the bar. */
    memset(&a, 0, sizeof a);
    chord(&a, 0, MAJ, 8, SC_PUSH_NONE);
    chord(&a, 7, MAJ, 24, SC_PUSH_NONE);
    const sc_band_bass_plan *p = build(&a, SC_BAND_BASS_sustained_root, 0);
    CHECK(p->count == 3 && is_note(&p->note[1], 1920, 1920, 31));
    CHECK(is_note(&p->note[2], 3840, 3840, 31));
}

static void test_two_bar_figure(void)
{
    /* One-bar chords: bar two of the figure plays in every second loop bar. */
    sc_song s = { 0 };
    chord(&s, 0, MAJ, 16, SC_PUSH_NONE);
    chord(&s, 5, MAJ, 16, SC_PUSH_NONE);
    const sc_band_bass_figure *fig = &sc_band_bass_figures[SC_BAND_BASS_tresillo_nola];
    const sc_band_bass_step *step = &sc_band_bass_steps[fig->offset];
    const sc_band_bass_plan *p = build(&s, SC_BAND_BASS_tresillo_nola, 0);
    int n = 0;
    for (int k = 0; k < 32; ++k)
        if (step[k].flags) {
            CHECK(n < p->count && p->note[n].tick == k * 240);
            CHECK(p->note[n].pitch == (k < 16 ? 36 : 29) + step[k].iv);
            ++n;
        }
    CHECK(n == p->count);
}

/* Any song: sorted, inside the loop, in range, no overlap, and the step lookup returns
 * each note exactly once. */
static void test_invariants(void)
{
    static const uint16_t masks[] = { MAJ, MIN, 0x491, 0x489, 0x891, 0x449, 0x249, 0x081,
                                      0x085, 0x0a1, 0x111, 0x495 };
    static const uint8_t lengths[] = { 1, 2, 3, 4, 6, 8, 12, 14, 16, 16, 16, 24, 32, 200 };
    sc_band_rng r;
    sc_band_rng_seed(&r, 4242);
    int most = 0;
    for (int run = 0; run < 3000; ++run) {
        sc_song s = { 0 };
        int chords = 1 + (int)(sc_band_rng_next(&r) % SC_MAX_CHORDS);
        for (int i = 0; i < chords; ++i)
            chord(&s, (int)(sc_band_rng_next(&r) % 12),
                  masks[sc_band_rng_next(&r) % (sizeof masks / sizeof masks[0])],
                  lengths[sc_band_rng_next(&r) % sizeof lengths],
                  (uint8_t)(sc_band_rng_next(&r) % SC_PUSH_COUNT));
        sc_band_timeline tl;
        sc_band_timeline_build(&tl, &s);
        uint8_t f = (uint8_t)(run % SC_BAND_BASS_COUNT);
        const sc_band_bass_plan *p = build(&s, f, (uint32_t)run);
        bool ok = p->count > 0 && p->count <= MAX_NOTES;
        if (p->count > most) most = p->count;
        for (int i = 0; i < p->count; ++i) {
            const sc_band_bass_note *n = &p->note[i];
            int32_t next = i + 1 < p->count ? p->note[i + 1].tick
                                            : p->note[0].tick + tl.total_ticks;
            ok = ok && n->tick >= 0 && n->tick < tl.total_ticks && n->length > 0;
            ok = ok && n->tick + n->length <= next;
            ok = ok && n->pitch >= 28 && n->pitch <= 51 && n->tier <= 2;
        }
        int seen = 0;
        for (int32_t t = 0; t < tl.total_ticks; t += SC_TICKS_PER_16) {
            sc_note out[8];
            int n = sc_band_bass_plan_notes(p, t, t + SC_TICKS_PER_16, out, 8);
            for (int i = 0; i < n; ++i, ++seen)
                ok = ok && seen < p->count && out[i].tick == p->note[seen].tick &&
                     out[i].pitch == p->note[seen].pitch;
        }
        ok = ok && seen == p->count;
        CHECK_MSG(ok, "run %d figure %d", run, f);
    }
    printf("invariants: 3000 random songs, most notes in a plan %d of %d\n", most, MAX_NOTES);
}

static void test_plan_notes(void)
{
    sc_song s = { 0 };
    chord(&s, 0, MAJ, 16, SC_PUSH_NONE);
    const sc_band_bass_plan *p = build(&s, SC_BAND_BASS_soul_counterline, 1);
    sc_note n[8];
    CHECK(sc_band_bass_plan_notes(p, 0, 240, n, 8) == 1);
    CHECK(n[0].flags == SC_NOTE_ANCHOR && n[0].velocity == 65535 && n[0].accent == 2);
    CHECK(n[0].length_ticks == 432 && n[0].offset_frames == 0 && n[0].voice_count == 1);
    CHECK(sc_band_bass_plan_notes(p, 240, 1440, n, 8) == 0);
    CHECK(sc_band_bass_plan_notes(p, 0, 3840, n, 2) == 2);
    CHECK(sc_band_bass_plan_notes(p, 3840, 9999, n, 8) == 0);
    p = build(&s, SC_BAND_BASS_funk_pocket_16, 1);
    CHECK(sc_band_bass_plan_notes(p, 720, 960, n, 8) == 1);
    CHECK(n[0].flags == SC_NOTE_GHOST && n[0].velocity == 45 * 65535 / 100);

    CHECK(build(&s, SC_BAND_BASS_COUNT, 1)->count == 0);
    s.chord_count = 0;
    for (uint8_t f = 0; f < SC_BAND_BASS_COUNT; ++f)
        CHECK(build(&s, f, 1)->count == 0);
}

int main(void)
{
    run_vectors("pattern", vec_patterns, (int)(sizeof vec_patterns / sizeof vec_patterns[0]));
    run_vectors("walking", vec_walks, (int)(sizeof vec_walks / sizeof vec_walks[0]));
    run_vectors("counter-line", vec_counterlines,
                (int)(sizeof vec_counterlines / sizeof vec_counterlines[0]));
    printf("matched through the plan as well: %d cases run\n", g_plan_cases);
    test_register();
    test_pushes();
    test_long_chords();
    test_two_bar_figure();
    test_invariants();
    test_plan_notes();
    printf("plan size: %d bytes\n", (int)sizeof(sc_band_bass_plan));
    return test_finish("test_band_bass");
}
