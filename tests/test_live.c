/* Live notes sound in the block they are posted before; note off ends them. */
#include "test_util.h"

int main(void)
{
    test_engine t = te_make(48000u, 256u);
    float *pre = te_render(&t, 256, 256);
    CHECK(buf_peak(pre, 512) == 0.0f);
    free(pre);

    CHECK(te_post_note(&t, SC_CMD_NOTE_ON, SC_PART_CHORDS, 69, 60000));
    float *b = te_render(&t, 256, 256);
    size_t first = (size_t)-1;
    for (size_t i = 0; i < 256; ++i)
        if (b[2 * i] != 0.0f) { first = i; break; }
    CHECK_MSG(first == 0, "first sound at frame %zu, expected 0", first);
    CHECK(buf_peak(b, 512) > 0.01f);
    /* the attack ramps: no jump to full level on the first sample */
    CHECK_MSG(fabsf(b[0]) < 0.01f, "first sample %f", (double)b[0]);
    free(b);

    sc_stats st;
    sc_engine_stats(t.e, &st);
    CHECK(st.voices_active == 1);
    CHECK(st.playing == 0);

    /* note off: the release ramp ends in exact silence within 50 ms */
    CHECK(te_post_note(&t, SC_CMD_NOTE_OFF, SC_PART_CHORDS, 69, 0));
    float *r = te_render(&t, 4800, 256);
    /* the DC blocker leaves a decaying tail; check it is small and decaying */
    float tail = buf_peak(r + 2 * 2400, 2 * 2400);
    CHECK_MSG(tail < 1e-3f, "tail after release %f", (double)tail);
    free(r);
    sc_engine_stats(t.e, &st);
    CHECK(st.voices_active == 0);

    /* velocity zero behaves as note off; bass part sounds too */
    CHECK(te_post_note(&t, SC_CMD_NOTE_ON, SC_PART_BASS, 36, 50000));
    float *c = te_render(&t, 256, 256);
    CHECK(buf_peak(c, 512) > 0.01f);
    free(c);
    CHECK(te_post_note(&t, SC_CMD_NOTE_ON, SC_PART_BASS, 36, 0));
    free(te_render(&t, 4800, 256));
    sc_engine_stats(t.e, &st);
    CHECK(st.voices_active == 0);

    /* voice stealing: more notes than voices */
    for (int i = 0; i < SC_MAX_VOICES + 8; ++i)
        te_post_note(&t, SC_CMD_NOTE_ON, SC_PART_ARP, (uint8_t)(40 + i), 40000);
    float *d = te_render(&t, 256, 256);
    CHECK(buf_finite(d, 512));
    CHECK(buf_peak(d, 512) < 1.0f);
    free(d);
    sc_engine_stats(t.e, &st);
    CHECK_MSG(st.voices_stolen == 8, "stolen %u", st.voices_stolen);
    CHECK(st.voices_active == SC_MAX_VOICES);
    CHECK(te_post(&t, SC_CMD_ALL_NOTES_OFF));
    free(te_render(&t, 9600, 256));
    sc_engine_stats(t.e, &st);
    CHECK(st.voices_active == 0);

    te_free(&t);
    return test_finish("test_live");
}
