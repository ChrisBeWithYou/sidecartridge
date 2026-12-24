/* A posted song takes effect exactly at the next bar line. */
#include "test_util.h"

int main(void)
{
    const uint32_t rate = 48000u;
    test_engine t = te_make(rate, 256u);
    sc_song a, b;
    sc_song_demo(&a);
    sc_song_demo(&b);
    b.tempo_bpm = 90.0f;
    for (int i = 0; i < 4; ++i) /* E minor everywhere (iii in C) */
        sc_slot_from_legacy(b.chords[i].h, b.key_root, 4, SC_Q_MINOR, SC_EXT_NONE);
    sc_song_compile(&b);

    te_post_song(&t, &a);
    te_post(&t, SC_CMD_PLAY);
    size_t bar = (size_t)(sc_song_loop_frames(&a, rate) / 4); /* 4 one-bar chords */

    free(te_render(&t, bar / 2, 256));
    sc_stats st;
    sc_engine_stats(t.e, &st);
    CHECK(st.song_serial == 1);

    te_post_song(&t, &b);
    free(te_render(&t, bar - bar / 2, 100)); /* exactly up to the bar line */
    sc_engine_stats(t.e, &st);
    CHECK_MSG(st.song_serial == 1, "serial %u before the bar line", st.song_serial);
    CHECK(st.bar == 0 || (st.bar == 1 && st.beat == 0 && st.tick_in_beat == 0));

    free(te_render(&t, 1, 1));
    sc_engine_stats(t.e, &st);
    CHECK_MSG(st.song_serial == 2, "serial %u after the bar line", st.song_serial);
    CHECK(st.bar == 1 && st.beat == 0);

    /* the new tempo holds: one bar of song b later we are at bar 2 */
    size_t bar_b = (size_t)(sc_song_loop_frames(&b, rate) / 4);
    free(te_render(&t, bar_b - 1, 256));
    sc_engine_stats(t.e, &st);
    CHECK_MSG(st.bar == 2 && st.beat == 0, "bar %u beat %u tick %u", st.bar, st.beat,
              st.tick_in_beat);

    /* while stopped, a song takes effect at once */
    te_post(&t, SC_CMD_STOP);
    te_post_song(&t, &a);
    free(te_render(&t, 64, 64));
    sc_engine_stats(t.e, &st);
    CHECK(st.song_serial == 3);
    CHECK(st.playing == 0);

    te_free(&t);
    return test_finish("test_swap");
}
