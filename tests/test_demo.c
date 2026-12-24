/* The demo song renders audible, finite audio that stays below full scale. */
#include "test_util.h"

static void run(uint32_t rate)
{
    test_engine t = te_make(rate, 512u);
    sc_song s;
    sc_song_demo(&s);
    CHECK(te_post_song(&t, &s));
    CHECK(te_post(&t, SC_CMD_PLAY));

    size_t frames = (size_t)sc_song_loop_frames(&s, rate) * 2;
    float *b = te_render(&t, frames, 512);
    float peak = buf_peak(b, frames * 2);
    CHECK(buf_finite(b, frames * 2));
    CHECK_MSG(peak > 0.05f, "peak %f too quiet", (double)peak);
    CHECK_MSG(peak < 1.0f, "peak %f reaches full scale", (double)peak);

    /* every quarter of the loop has sound (no dead chords) */
    size_t q = frames / 8;
    for (int k = 0; k < 8; ++k)
        CHECK_MSG(buf_peak(b + 2 * q * (size_t)k, 2 * q) > 0.01f, "segment %d silent", k);

    /* left equals right: everything is centred */
    bool centred = true;
    for (size_t i = 0; i < frames; ++i)
        if (b[2 * i] != b[2 * i + 1]) centred = false;
    CHECK(centred);

    sc_stats st;
    sc_engine_stats(t.e, &st);
    CHECK(st.playing == 1);
    CHECK(st.frames_rendered == frames);
    CHECK(st.peak[0] > 0.0f && st.peak[0] <= peak + 1e-6f);
    CHECK(st.voices_stolen == 0);
    CHECK(st.commands_dropped == 0);
    printf("rate %u: peak %.4f, voices active at end %u, bar %u beat %u\n", rate,
           (double)peak, st.voices_active, st.bar, st.beat);
    free(b);
    te_free(&t);
}

/* Parts driven far too hot: the safety limiter keeps every sample below full scale. */
static void limiter(void)
{
    test_engine t = te_make(48000u, 256u);
    sc_song s;
    sc_song_demo(&s);
    for (int p = 0; p < SC_MAX_SEATS; ++p) {
        s.seats[p].level = 4.0f;
        s.seats[p].muted = 0;
    }
    te_post_song(&t, &s);
    te_post(&t, SC_CMD_PLAY);
    for (int k = 0; k < 12; ++k) /* extra live voices on top */
        te_post_note(&t, SC_CMD_NOTE_ON, SC_SEAT_LEAD, (uint8_t)(60 + k), 65535);
    size_t frames = (size_t)sc_song_loop_frames(&s, 48000u);
    float *b = te_render(&t, frames, 256);
    float peak = buf_peak(b, frames * 2);
    CHECK(buf_finite(b, frames * 2));
    CHECK_MSG(peak <= 0.95f, "limited peak %f", (double)peak);
    CHECK(peak > 0.9f);
    printf("limiter: hot mix peak %.4f\n", (double)peak);
    free(b);
    te_free(&t);
}

int main(void)
{
    run(48000u);
    run(32000u);
    limiter();
    return test_finish("test_demo");
}
