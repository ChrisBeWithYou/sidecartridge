/* With nothing playing, output is exactly zero. */
#include "test_util.h"

int main(void)
{
    test_engine t = te_make(48000u, 512u);
    const size_t frames = 48000;

    float *a = te_render(&t, frames, 512);
    size_t nonzero = 0;
    for (size_t i = 0; i < frames * 2; ++i)
        if (a[i] != 0.0f) ++nonzero;
    CHECK_MSG(nonzero == 0, "%zu non-zero samples with no song", nonzero);
    free(a);

    /* A loaded but stopped song is still silent. */
    sc_song s;
    sc_song_demo(&s);
    CHECK(te_post_song(&t, &s));
    float *b = te_render(&t, frames, 512);
    nonzero = 0;
    for (size_t i = 0; i < frames * 2; ++i)
        if (b[i] != 0.0f) ++nonzero;
    CHECK_MSG(nonzero == 0, "%zu non-zero samples while stopped", nonzero);
    free(b);

    sc_stats st;
    sc_engine_stats(t.e, &st);
    CHECK(st.playing == 0);
    CHECK(st.song_serial == 1);
    CHECK(st.peak[0] == 0.0f && st.peak[1] == 0.0f);
    CHECK(st.frames_rendered == 2 * frames);

    te_free(&t);
    return test_finish("test_silence");
}
