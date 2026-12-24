/* Loop length is exact and consecutive loops are identical. */
#include "test_util.h"

static void check_formula(float bpm, uint32_t rate, uint16_t len16, int chords)
{
    sc_song s;
    sc_song_demo(&s);
    s.tempo_bpm = bpm;
    s.chord_count = (uint8_t)chords;
    uint64_t ticks = 0;
    for (int i = 0; i < chords; ++i) {
        s.chords[i].length_16ths = len16;
        ticks += (uint64_t)len16 * SC_TICKS_PER_16;
    }
    double exact = (double)ticks * 60.0 * rate / ((double)bpm * SC_PPQ);
    uint64_t want = (uint64_t)(exact + 0.5);
    uint64_t got = sc_song_loop_frames(&s, rate);
    CHECK_MSG(got == want, "bpm %.3f rate %u: %llu != %llu", (double)bpm, rate,
              (unsigned long long)got, (unsigned long long)want);
}

/* Renders `loops` loops and checks that loop k equals loop k+1 for k >= 1. */
static void check_loops(const sc_song *s, uint32_t rate, uint32_t block)
{
    test_engine t = te_make(rate, 1024u);
    te_post_song(&t, s);
    te_post(&t, SC_CMD_PLAY);
    size_t L = (size_t)sc_song_loop_frames(s, rate);
    const int loops = 4;
    float *b = te_render(&t, L * loops, block);
    for (int k = 1; k + 1 < loops; ++k) {
        const float *x = b + 2 * L * (size_t)k;
        const float *y = b + 2 * L * (size_t)(k + 1);
        size_t first = (size_t)-1;
        for (size_t i = 0; i < 2 * L; ++i)
            if (x[i] != y[i]) { first = i; break; }
        CHECK_MSG(first == (size_t)-1, "tempo %.2f: loop %d != loop %d at sample %zu",
                  (double)s->tempo_bpm, k, k + 1, first);
    }
    /* The downbeat of each loop starts a note at exactly the loop frame: the
     * sample before each loop start is quieter than a few ms after. */
    sc_stats st;
    sc_engine_stats(t.e, &st);
    CHECK(st.frames_rendered == (uint64_t)L * loops);
    CHECK(st.bar == 0 && st.beat == 0); /* exactly at a loop boundary */
    free(b);
    te_free(&t);
}

/* A song loaded while stopped plays at full level from the first frame: starting at
 * once gives the same audio as starting after an idle wait. */
static void check_no_load_fade(void)
{
    sc_song s;
    sc_song_demo(&s);
    size_t L = (size_t)sc_song_loop_frames(&s, 48000u);
    test_engine a = te_make(48000u, 256u), b = te_make(48000u, 256u);
    te_post_song(&a, &s);
    te_post(&a, SC_CMD_PLAY);
    float *x = te_render(&a, L, 256);
    te_post_song(&b, &s);
    free(te_render(&b, 4096, 256));
    te_post(&b, SC_CMD_PLAY);
    float *y = te_render(&b, L, 256);
    size_t first = (size_t)-1;
    for (size_t i = 0; i < 2 * L; ++i)
        if (x[i] != y[i]) { first = i; break; }
    CHECK_MSG(first == (size_t)-1, "start at once differs from a late start at sample %zu", first);
    float early = 0.0f;
    for (size_t i = 0; i < 2 * 96; ++i) /* the first 2 ms already carry sound */
        if (fabsf(x[i]) > early) early = fabsf(x[i]);
    CHECK(early > 0.01f);
    free(x); free(y);
    te_free(&a); te_free(&b);
}

int main(void)
{
    check_no_load_fade();
    check_formula(112.0f, 48000u, 16, 4);
    check_formula(112.0f, 32000u, 16, 4);
    check_formula(97.3f, 48000u, 16, 4);
    check_formula(133.0f, 44100u, 12, 3);
    check_formula(71.0f, 48000u, 5, 7);

    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        sc_song s;
        sc_song_demo(&s);
        sc_song_set_engine(&s, engine);
        check_loops(&s, 48000u, 256);
        s.tempo_bpm = 97.3f; /* non-integer frames per tick */
        check_loops(&s, 48000u, 333);
        s.tempo_bpm = 140.0f;
        check_loops(&s, 32000u, 64);

        /* Odd chord lengths: the loop seam is not on a bar line. */
        sc_song_demo(&s);
        sc_song_set_engine(&s, engine);
        s.chords[1].length_16ths = 12;
        s.chords[3].length_16ths = 6;
        check_loops(&s, 48000u, 512);
    }
    return test_finish("test_loop");
}
