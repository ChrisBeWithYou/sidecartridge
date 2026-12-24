/* The command ring rejects posts when full and recovers once drained. */
#include "test_util.h"

int main(void)
{
    test_engine t = te_make(48000u, 256u);
    int accepted = 0;
    for (int i = 0; i < 1000; ++i)
        if (te_post(&t, SC_CMD_STOP)) ++accepted;
        else break;
    CHECK_MSG(accepted == 256, "accepted %d", accepted);
    CHECK(!te_post(&t, SC_CMD_STOP));
    CHECK(!te_post(&t, SC_CMD_STOP)); /* three rejected posts in total */

    free(te_render(&t, 64, 64));
    sc_stats st;
    sc_engine_stats(t.e, &st);
    CHECK_MSG(st.commands_dropped == 3, "dropped %u", st.commands_dropped);

    /* drained: accepts again, and in order */
    CHECK(te_post(&t, SC_CMD_STOP));
    CHECK(te_post_note(&t, SC_CMD_NOTE_ON, 0, 60, 50000));
    float *b = te_render(&t, 64, 64);
    CHECK(buf_peak(b, 128) > 0.0f);
    free(b);

    /* wrap-around: many fill/drain cycles past the index range of one lap */
    int ok = 1;
    for (int lap = 0; lap < 40; ++lap) {
        for (int i = 0; i < 200; ++i)
            ok &= te_post(&t, SC_CMD_ALL_NOTES_OFF);
        free(te_render(&t, 16, 16));
    }
    CHECK(ok);

    /* stats snapshot: a second read with nothing new reports zero peak */
    sc_engine_stats(t.e, &st);
    sc_engine_stats(t.e, &st);
    CHECK(st.peak[0] == 0.0f);

    te_free(&t);
    return test_finish("test_ring");
}
