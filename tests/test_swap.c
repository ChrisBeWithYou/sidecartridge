/* A posted song takes effect exactly at the next bar line. */
#include "sc_internal.h"
#include "test_util.h"

#define RATE 48000u

static void post(test_engine *t, const sc_song *s, bool from_top)
{
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_SONG;
    c.from_top = from_top;
    c.u.song = s;
    CHECK(sc_engine_post(t->e, &c));
}

static void songs(sc_song s[3])
{
    for (int i = 0; i < 3; ++i) {
        sc_song_demo(&s[i]);
        s[i].tempo_bpm = 120.0f - 13.0f * (float)i;
        s[i].key_root = (uint8_t)(3 * i);
        sc_song_compile(&s[i]);
    }
}

/* s[0] plays, s[1] is posted, and the engine is left where it has taken s[1] ahead of the line but
 * nobody hears it yet; or, not `taken`, where s[1] still waits. */
static test_engine before_the_line(const sc_song s[3], bool taken, bool from_top)
{
    test_engine t = te_make(RATE, 256u);
    const size_t line = (size_t)sc__tick_frames(&s[0], RATE, 2 * SC_TICKS_PER_BAR);
    te_post_song(&t, &s[0]);
    te_post(&t, SC_CMD_PLAY);
    free(te_render(&t, line - 20000u, 256u));
    post(&t, &s[1], from_top);
    free(te_render(&t, taken ? 18500u : 5000u, 256u));
    CHECK(t.e->marker_pending == taken && (t.e->pending != NULL) == !taken && t.e->song_serial == 1);
    return t;
}

/* What the engine plays from here on is `song` from its first bar: the first pass over what still
 * rings, the second to the sample. */
static void check_from_here(test_engine *t, const sc_song *song, uint32_t serial, const char *what)
{
    const size_t loop = (size_t)sc_song_loop_frames(song, RATE);
    test_engine c = te_make(RATE, 256u);
    te_post_song(&c, song);
    te_post(&c, SC_CMD_PLAY);
    float *f = te_render(&c, 2 * loop, 256u), *w = te_render(t, 1, 256u);
    sc_stats st;
    sc_engine_stats(t->e, &st);
    CHECK_MSG(st.playing && st.song_serial == serial && st.bar == 0 && st.beat == 0,
              "%s: serial %u, bar %u beat %u", what, st.song_serial, st.bar, st.beat);
    CHECK(!t->e->marker_pending && !t->e->pending);
    float *x = te_render(t, 2 * loop - 1, 256u);
    CHECK_MSG(!memcmp(f + 2 * loop, x + 2 * (loop - 1), loop * 2 * sizeof(float)),
              "%s: not the song posted last", what);
    sc_engine_stats(t->e, &st);
    CHECK(st.song_serial == serial);
    free(f);
    free(w);
    free(x);
    te_free(&c);
}

/* PLAY while playing starts the newest song the engine has from the top, wherever that song is. */
static void test_play_again(void)
{
    sc_song s[3];
    songs(s);
    for (int top = 0; top < 2; ++top) {
        test_engine t = before_the_line(s, true, top);
        te_post(&t, SC_CMD_PLAY);
        check_from_here(&t, &s[1], 2, "taken, then PLAY");
        /* a song after it finds everything as usual: in at a bar line, in its place */
        post(&t, &s[2], false);
        free(te_render(&t, (size_t)sc__tick_frames(&s[1], RATE, SC_TICKS_PER_BAR) + 1u, 256u));
        sc_stats st;
        sc_engine_stats(t.e, &st);
        CHECK(st.song_serial == 3 && st.bar == 1 && st.beat == 0);
        te_free(&t);

        t = before_the_line(s, true, top);
        post(&t, &s[2], false); /* and a newer one waits behind it */
        te_post(&t, SC_CMD_PLAY);
        check_from_here(&t, &s[2], 3, "taken, another posted, then PLAY");
        te_free(&t);

        t = before_the_line(s, false, top);
        te_post(&t, SC_CMD_PLAY);
        check_from_here(&t, &s[1], 2, "waiting, then PLAY");
        te_free(&t);
    }
}

/* A print asked for there is of the taken song, and PLAY in the middle of one starts that song too. */
static void test_print_there(void)
{
    sc_song s[3];
    songs(s);
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_PRINT;
    sc_print_default(&c.u.print);
    test_engine cold = te_make(RATE, 256u);
    te_post_song(&cold, &s[1]);
    CHECK(sc_engine_post(cold.e, &c));
    const size_t loop = (size_t)sc_song_loop_frames(&s[1], RATE), n = 2 * loop + RATE;
    float *want = te_render(&cold, n, 256u);
    CHECK(cold.e->print.done == 1);
    for (int top = 0; top < 2; ++top) {
        test_engine t = before_the_line(s, true, top);
        te_post_note(&t, SC_CMD_NOTE_ON, SC_SEAT_LEAD, 84, 40000); /* something that has to fade */
        free(te_render(&t, 256u, 256u));
        const int64_t asked = t.e->cursor;
        CHECK(sc_engine_post(t.e, &c));
        float *a = te_render(&t, RATE / 2u, 256u); /* the old sound has faded, the pre-roll runs */
        CHECK(t.e->print.phase == SC_PRINT_PREROLL && !t.e->print.fading && t.e->song_serial == 2);
        CHECK(t.e->print.start > asked);
        const size_t faded = (size_t)(t.e->print.start - asked), done = RATE / 2u - faded;
        float *b = te_render(&t, n - done, 256u);
        CHECK(t.e->print.done == 1);
        CHECK(!memcmp(want + 2 * done, b, (n - done) * 2 * sizeof(float)));
        free(a);
        free(b);
        te_free(&t);

        for (int late = 0; late < 2; ++late) { /* while the old sound fades, and in the pre-roll */
            t = before_the_line(s, true, top);
            te_post_note(&t, SC_CMD_NOTE_ON, SC_SEAT_LEAD, 84, 40000);
            free(te_render(&t, 256u, 256u));
            CHECK(sc_engine_post(t.e, &c));
            free(te_render(&t, late ? RATE / 2u : 64u, 256u));
            CHECK(sc__printing(t.e) && t.e->print.fading == !late);
            te_post(&t, SC_CMD_PLAY);
            check_from_here(&t, &s[1], 2, "a print given up for PLAY");
            te_free(&t);
        }
    }
    free(want);
    te_free(&cold);
}

int main(void)
{
    test_play_again();
    test_print_there();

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
