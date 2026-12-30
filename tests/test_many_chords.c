/* As many chords as a song holds, one a bar over the longest loop: each has its frame, takes reach
 * the last one, the loop is exact, and every different chord gets a slice of its own. */
#include "test_util.h"
#include "sc_internal.h"

typedef struct sheet { float *x; size_t n, cap; } sheet; /* in frames */

static bool take_in(void *user, const float *s, uint32_t n)
{
    sheet *b = user;
    if (b->n + n > b->cap)
        return false;
    memcpy(b->x + 2 * b->n, s, (size_t)n * 2 * sizeof(float));
    b->n += n;
    return true;
}

static sheet blank(uint64_t frames)
{
    sheet b = { malloc((size_t)frames * 2 * sizeof(float)), 0, (size_t)frames };
    if (!b.x) exit(2);
    return b;
}

/* 32 chords with 32 different sets of notes: major and minor on every pitch, then eight sevenths. */
static sc_chord chord_of(int i)
{
    static const uint8_t degree[12] = { 0, 1, 1, 2, 2, 3, 3, 4, 5, 5, 6, 6 };
    const int pc = i * 7 % 12;
    const bool flat = pc == 1 || pc == 3 || pc == 8 || pc == 10;
    const sc_slot f = { degree[pc], (uint8_t)(flat ? SC_ACC_FLAT : pc == 6 ? SC_ACC_SHARP : SC_ACC_NATURAL), 1, 0,
                        (uint8_t)(i / 12 == 1 ? SC_TRIAD_MIN : SC_TRIAD_MAJ),
                        (uint8_t)(i / 12 == 2 ? SC_SEV_B7 : SC_SEV_NONE), 0, 0 };
    sc_chord c;
    memset(&c, 0, sizeof c);
    sc_slot_pack(c.h, &f);
    c.top_tone = -1;
    c.top_octave = 4;
    c.length_16ths = 16;
    return c;
}

static void make(sc_song *s, const char *style, uint8_t engine, int chords, float bpm)
{
    int k = 0;
    while (strcmp(sc_style_id(k), style))
        ++k;
    sc_song_demo(s);
    CHECK(sc_song_apply_style(s, k, 0, SC_TIER_GROOVE, false));
    sc_song_set_engine(s, engine);
    s->tempo_bpm = bpm;
    s->key_root = 0;
    s->key_mode = SC_MODE_MAJOR;
    s->chord_count = (uint8_t)chords;
    for (int i = 0; i < chords; ++i)
        s->chords[i] = chord_of(i);
    sc_song_compile(s);
}

/* A chord's frame depends on itself and the next one, wherever in the song they stand. */
static void test_compile(void)
{
    sc_song s, two;
    make(&s, "soul", SC_ENGINE_CHIP, SC_MAX_CHORDS, 120.0f);
    for (int i = 0; i < SC_MAX_CHORDS; ++i) {
        two = s;
        two.chord_count = 2;
        two.chords[0] = s.chords[i];
        two.chords[1] = s.chords[(i + 1) % SC_MAX_CHORDS];
        sc_song_compile(&two);
        CHECK_MSG(!memcmp(&two.frames[0], &s.frames[i], sizeof s.frames[i]), "chord %d", i + 1);
        CHECK(s.frames[i].tone_count == (i < 24 ? 3 : 4));
        const uint32_t sig = s.frames_sig;
        sc_song other = s;
        other.chords[i].h[2] ^= 1u;
        CHECK(sc__song_frames_sig(&other) != sig);
    }
    CHECK(sc__song_total_ticks(&s) == (int64_t)SC_MAX_LOOP_BARS * SC_TICKS_PER_BAR);
}

static void test_takes(void)
{
    static sc_band_plan home, other;
    uint32_t set = 0, clear = 0, moved = 0;
    for (uint32_t k = 1; k <= 64; ++k) {
        const uint32_t seed = SC_BAND_HOME_SEED ^ (k * 0x9e3779b9u);
        const uint32_t turns = sc_band_take_turns(seed, 0, SC_MAX_CHORDS);
        for (int i = 0; i < SC_MAX_CHORDS; i += 2) /* one of every pair */
            CHECK(((turns >> i) & 3u) == 1u || ((turns >> i) & 3u) == 2u);
        CHECK((turns & 0xFFFFu) == sc_band_take_turns(seed, 0, 16)); /* more chords leave the first ones be */
        set |= turns;
        clear |= ~turns;
    }
    CHECK_MSG(set == 0xFFFFFFFFu && clear == 0xFFFFFFFFu, "set %08x, clear %08x", (unsigned)set, (unsigned)clear);

    sc_song s;
    make(&s, "soul", SC_ENGINE_CHIP, SC_MAX_CHORDS, 120.0f);
    sc_band_plan_build(&home, &s);
    CHECK(home.seat[0].play == SC_BAND_PLAY_COMP && home.seat[0].turned == 0);
    for (uint32_t k = 1; k <= 16; ++k) {
        sc_song t = s;
        sc_song_set_take(&t, k);
        sc_band_plan_build(&other, &t);
        for (int i = 0; i < SC_MAX_CHORDS; ++i)
            if (memcmp(&home.seat[0].voicing[i], &other.seat[0].voicing[i], sizeof home.seat[0].voicing[i]))
                moved |= 1u << i;
    }
    int late = 0;
    for (int i = 16; i < 32; ++i)
        late += (int)((moved >> i) & 1u);
    printf("takes: chords voiced in another way in 16 takes: %08x, %d of the last 16\n", (unsigned)moved, late);
    CHECK(late >= 12);
}

static void test_loop(const char *style, uint8_t engine, uint32_t rate, float bpm)
{
    sc_song s;
    make(&s, style, engine, SC_MAX_CHORDS, bpm);
    sc_song_set_take(&s, 3);
    const size_t L = (size_t)sc_song_loop_frames(&s, rate);
    CHECK(L == (size_t)(32.0 * 4.0 * 60.0 * rate / (double)bpm + 0.5));
    sheet b = blank(3 * L);
    test_engine t = te_make(rate, 512u);
    te_post_song(&t, &s);
    te_post(&t, SC_CMD_PLAY);
    for (b.n = 0; b.n < 3 * L;) {
        const size_t n = 3 * L - b.n < 512 ? 3 * L - b.n : 512;
        sc_engine_render(t.e, b.x + 2 * b.n, (uint32_t)n);
        b.n += n;
    }
    sc_stats st;
    sc_engine_stats(t.e, &st);
    CHECK(st.bar == 0 && st.beat == 0); /* a loop ends on this very frame */
    CHECK_MSG(!memcmp(b.x + 2 * L, b.x + 4 * L, 2 * L * sizeof(float)), "%s: the loop does not repeat", style);
    te_free(&t);

    /* another last chord is heard in the last bar and, but for its push and what leads to it, not before */
    sc_song other = s;
    other.chords[SC_MAX_CHORDS - 1] = chord_of(0);
    sc_song_compile(&other);
    t = te_make(rate, 512u);
    te_post_song(&t, &other);
    te_post(&t, SC_CMD_PLAY);
    float *x = te_render(&t, L, 512);
    size_t at = 0;
    while (at < 2 * L && x[at] == b.x[at])
        ++at;
    CHECK_MSG(at / 2 > L / 32 * 29 && at < 2 * L, "differs from bar %.2f on", (double)(at / 2) * 32.0 / (double)L + 1.0);
    free(x);
    te_free(&t);
    free(b.x);
}

/* 32 regions, one per chord: equal, on the bar lines, the file as long as they are. */
static void test_chops(void)
{
    sc_song s;
    sc_print p;
    sc_print_plan q;
    make(&s, "soul", SC_ENGINE_FM, SC_MAX_CHORDS, 233.3f);
    sc_print_chops(&p, 32);
    CHECK(sc_print_plan_make(&s, &p, 32000u, &q));
    CHECK(q.regions_equal && q.regions_on_beat && q.loop_16ths == 512 && q.region_frames * 32u == q.loop_frames);
    sheet b = blank(q.frames);
    test_engine t = te_make(32000u, 256u);
    CHECK(sc_print_render(t.e, &s, &p, take_in, &b) == q.frames && b.n == q.frames);
    te_free(&t);
    free(b.x);
}

static void test_shots(int chords, uint32_t slices)
{
    const uint32_t rate = 32000u;
    sc_song s;
    sc_shots_plan q;
    make(&s, "soul", SC_ENGINE_CHIP, chords, 240.0f);
    s.seats[0].richness = 0;
    /* once more from the top: chords that were there already get no slice */
    for (int i = chords; i < SC_MAX_CHORDS; ++i)
        s.chords[i] = s.chords[i - chords];
    s.seats[0].feel.pattern = 0;
    sc_song_compile(&s);
    CHECK(sc_shots_plan_make(&s, SC_SHOTS_CHORDS, rate, &q));
    CHECK_MSG(q.slices == slices && q.hits == (uint32_t)chords, "%d chords: %u slices, %u hits", chords,
              (unsigned)q.slices, (unsigned)q.hits);
    CHECK(q.frames == q.slices * q.slice_frames);
    sheet b = blank(q.frames);
    test_engine t = te_make(rate, 256u);
    CHECK(sc_shots_render(t.e, &s, SC_SHOTS_CHORDS, take_in, &b) == q.frames && b.n == q.frames);
    te_free(&t);
    const size_t R = (size_t)q.slice_frames;
    for (size_t k = 0; k < q.slices && b.n == q.frames; ++k) {
        const float *x = b.x + 2 * R * k;
        const float loud = buf_peak(x, 400);
        CHECK_MSG(k < (size_t)chords ? loud > 0.01f : buf_peak(x, 2 * R) == 0.0f, "slice %zu of %d chords", k + 1, chords);
        CHECK(x[2 * R - 1] == 0.0f);
        for (size_t j = 0; j < k && k < (size_t)chords; ++j)
            CHECK_MSG(memcmp(x, b.x + 2 * R * j, 2 * R * sizeof(float)), "slices %zu and %zu are the same", j + 1, k + 1);
    }
    free(b.x);

    /* the file says how many slices there are */
    sc_print_name n;
    char name[SC_PRINT_NAME_MAX];
    memset(&n, 0, sizeof n);
    n.style = "western_swing";
    n.tempo_bpm = 240.0f;
    n.slices = q.slices;
    n.seat = "chrd";
    n.take = -1;
    sc_print_name_make(name, &n);
    CHECK_MSG(strstr(name, slices == 32 ? "_32sl_" : "_16sl_") != NULL, "%s", name);
}

int main(void)
{
    test_compile();
    test_takes();
    test_loop("soul", SC_ENGINE_CHIP, 48000u, 240.0f);
    test_loop("jazz", SC_ENGINE_QUAD, 32000u, 231.7f); /* a walking bass; bars are no whole frames */
    test_chops();
    test_shots(16, 16);
    test_shots(17, 32);
    test_shots(32, 32);
    return test_finish("test_many_chords");
}
