/* A note with a negative offset at bar one wraps to the end of the loop. */
#include "test_util.h"
#include "sc_internal.h"

static void make_song(sc_song *s)
{
    sc_song_demo(s);
    s->tempo_bpm = 120.0f; /* one bar = 2 s = 96000 frames at 48 kHz */
    s->chord_count = 1;
    memset(s->chords[0].h, 0, sizeof s->chords[0].h); /* tonic triad: C major */
    s->chords[0].length_16ths = 16;
    for (int p = 0; p < SC_MAX_SEATS; ++p)
        s->seats[p].muted = 1;
    s->seats[SC_SEAT_BASS].muted = 0;
    s->seats[SC_SEAT_BASS].level = 0.8f;
    s->seats[SC_SEAT_BASS].patch.character = SC_CHAR_CLEAN; /* exact zeros when idle */
    s->seats[SC_SEAT_BASS].feel.length_pct = 25;
    sc_song_compile(s);
}

static size_t first_nonzero(const float *b, size_t from, size_t to)
{
    for (size_t i = from; i < to; ++i)
        if (b[2 * i] != 0.0f) return i;
    return (size_t)-1;
}

static void check_engine(uint8_t engine)
{
    const uint32_t rate = 48000u;
    const int32_t early = 2000; /* frames, well inside the look-ahead */
    sc_song s;
    make_song(&s);
    sc_song_set_engine(&s, engine);
    size_t L = (size_t)sc_song_loop_frames(&s, rate);
    CHECK(L == 96000);
    CHECK((uint32_t)early < rate * SC_LOOKAHEAD_MS / 1000u);

    size_t lag = 0;
    /* Reference: no offset, so the end of the loop is exactly silent. */
    {
        test_engine t = te_make(rate, 256u);
        te_post_song(&t, &s);
        te_post(&t, SC_CMD_PLAY);
        float *b = te_render(&t, 2 * L, 256);
        /* A recording begins on a zero, or on what rounds to one: the sound is there a frame later, always.
         * The two-operator engine climbs out of 96 dB of nothing in its first tick. */
        lag = first_nonzero(b, 0, L);
        CHECK(lag == 0 || ((engine == SC_ENGINE_SAMPLER || engine == SC_ENGINE_DISC) && lag <= 2) ||
              (engine == SC_ENGINE_CART && lag <= 8) || /* and at half the rate, and in fewer bits */
              (engine == SC_ENGINE_OPL && lag <= 6));
        CHECK_MSG(first_nonzero(b, L - 20000, L) == (size_t)-1, "loop tail not silent");
        CHECK(first_nonzero(b, L, 2 * L) == L + lag);
        free(b);
        te_free(&t);
    }

    /* Bass pushed early by `early` frames on every note, including bar one. */
    {
        test_engine t = te_make(rate, 256u);
        sc__engine_debug_offset(t.e, SC_SEAT_BASS, -early);
        te_post_song(&t, &s);
        te_post(&t, SC_CMD_PLAY);
        float *b = te_render(&t, 3 * L, 256);
        /* first iteration: bar one cannot sound before play, so it starts at 0 */
        CHECK(first_nonzero(b, 0, 10) == lag);
        /* beat three arrives early */
        size_t half = L / 2;
        CHECK_MSG(first_nonzero(b, half - 20000, half) == half - (size_t)early + lag,
                  "beat three at %zu", first_nonzero(b, half - 20000, half));
        /* bar one of the next loop sounds at the end of this one */
        for (int k = 1; k <= 2; ++k) {
            size_t seam = L * (size_t)k;
            size_t at = first_nonzero(b, seam - 20000, seam);
            CHECK_MSG(at == seam - (size_t)early + lag, "loop %d seam note at %zu, want %zu", k,
                      at, seam - (size_t)early);
        }
        free(b);
        te_free(&t);
    }
}

int main(void)
{
    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine)
        check_engine(engine);
    return test_finish("test_seam");
}
