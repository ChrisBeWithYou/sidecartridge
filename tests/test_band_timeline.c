/* Chord windows: reference windows, circular pushes, the push limit, the loop limit. */
#include "test_util.h"

#include "band_timeline.h"

typedef struct vec_window { uint16_t length_16ths; uint8_t push; int32_t slot, start, end; } vec_window;
typedef struct vec_timeline { int first, count; } vec_timeline;
#include "vectors/timeline_vectors.inc"

static void add(sc_song *s, int length_16ths, uint8_t push)
{
    s->chords[s->chord_count].length_16ths = (uint16_t)length_16ths;
    s->chords[s->chord_count].push = push;
    s->chord_count++;
}

/* True for any timeline: windows touch, cover the loop, and every slot sounds. */
static void check_cover(const sc_band_timeline *tl)
{
    int32_t t = 0;
    for (int i = 0; i < tl->count; ++i) {
        const sc_band_window *w = &tl->win[i];
        CHECK(w->start == t && w->end > w->start);
        CHECK(w->start <= w->slot_start || (w->flags & SC_BAND_WIN_CONTINUES));
        CHECK(sc_band_window_at(tl, w->start) == i && sc_band_window_at(tl, w->end - 1) == i);
        t = w->end;
    }
    CHECK(t == tl->total_ticks);
    CHECK(sc_band_window_at(tl, -1) == -1 && sc_band_window_at(tl, t) == -1);
}

static void test_vectors(void)
{
    int cases = (int)(sizeof vec_timelines / sizeof vec_timelines[0]);
    for (int c = 0; c < cases; ++c) {
        const vec_timeline *v = &vec_timelines[c];
        const vec_window *w = &vec_windows[v->first];
        sc_song s = { 0 };
        for (int i = 0; i < v->count; ++i)
            /* The source clamps a push on chord 0 to the loop start, which is the same as
             * no push; the circular version is checked below. */
            add(&s, w[i].length_16ths, i == 0 ? (uint8_t)SC_PUSH_NONE : w[i].push);
        sc_band_timeline tl;
        sc_band_timeline_build(&tl, &s);
        CHECK(tl.count == v->count);
        check_cover(&tl);
        for (int i = 0; i < v->count && i < tl.count; ++i)
            CHECK_MSG(tl.win[i].slot == i && tl.win[i].slot_start == w[i].slot &&
                      tl.win[i].start == w[i].start && tl.win[i].end == w[i].end,
                      "case %d window %d", c, i);
        if (w[0].push == SC_PUSH_NONE)
            continue;
        int32_t push = sc_push_ticks(w[0].push), total = tl.total_ticks;
        s.chords[0].push = w[0].push;
        sc_band_timeline_build(&tl, &s);
        check_cover(&tl);
        CHECK(tl.count == v->count + 1);
        CHECK(tl.win[v->count - 1].end == total - push);
        CHECK(tl.win[v->count].start == total - push && tl.win[v->count].slot == 0);
    }
    printf("timeline vectors: %d cases\n", cases);
}

static void test_wrap(void)
{
    sc_song s = { 0 };
    sc_band_timeline tl;
    add(&s, 16, SC_PUSH_8TH);
    add(&s, 16, SC_PUSH_NONE);
    sc_band_timeline_build(&tl, &s);
    check_cover(&tl);
    CHECK(tl.count == 3 && tl.total_ticks == 7680);
    CHECK(tl.win[0].start == 0 && tl.win[0].end == 3840);
    CHECK(tl.win[0].flags == SC_BAND_WIN_CONTINUES);
    CHECK(tl.win[1].start == 3840 && tl.win[1].end == 7200 && tl.win[1].flags == 0);
    CHECK(tl.win[2].start == 7200 && tl.win[2].end == 7680 && tl.win[2].slot == 0);
    CHECK(tl.win[2].slot_start == 7680 && tl.win[2].slot_end == 11520);
    CHECK(tl.win[2].flags == (SC_BAND_WIN_PUSHED | SC_BAND_WIN_WRAPPED));

    /* One chord pushed into its own tail. */
    memset(&s, 0, sizeof s);
    add(&s, 16, SC_PUSH_QUARTER);
    sc_band_timeline_build(&tl, &s);
    check_cover(&tl);
    CHECK(tl.count == 2 && tl.win[0].end == 2880 && tl.win[1].start == 2880);

    /* Every slot used and chord 0 pushed: the extra window still fits. */
    memset(&s, 0, sizeof s);
    for (int i = 0; i < SC_MAX_CHORDS; ++i)
        add(&s, 8, SC_PUSH_16TH);
    sc_band_timeline_build(&tl, &s);
    check_cover(&tl);
    CHECK(tl.count == SC_BAND_MAX_WINDOWS);
}

static void test_push_limit(void)
{
    static const struct { int prev_len; uint8_t push; int32_t moved; } T[] = {
        { 1, SC_PUSH_16TH, 0 },     { 1, SC_PUSH_QUARTER, 0 }, { 2, SC_PUSH_16TH, 240 },
        { 2, SC_PUSH_8TH, 240 },    { 3, SC_PUSH_8TH, 480 },   { 3, SC_PUSH_QUARTER, 480 }, { 4, SC_PUSH_QUARTER, 480 },
        { 5, SC_PUSH_QUARTER, 960 }, { 16, SC_PUSH_QUARTER, 960 },
    };
    for (size_t i = 0; i < sizeof T / sizeof T[0]; ++i) {
        sc_song s = { 0 };
        sc_band_timeline tl;
        add(&s, T[i].prev_len, SC_PUSH_NONE);
        add(&s, 16, T[i].push);
        sc_band_timeline_build(&tl, &s);
        check_cover(&tl);
        CHECK(tl.count == 2 && tl.win[1].slot_start - tl.win[1].start == T[i].moved);
        CHECK(tl.win[0].end - tl.win[0].start >= SC_TICKS_PER_16);

        /* The same limit across the seam. */
        memset(&s, 0, sizeof s);
        add(&s, 16, T[i].push);
        add(&s, T[i].prev_len, SC_PUSH_NONE);
        sc_band_timeline_build(&tl, &s);
        check_cover(&tl);
        CHECK(tl.win[1].end == tl.total_ticks - T[i].moved);
        CHECK(tl.count == (T[i].moved ? 3 : 2));
    }
}

static void test_limits(void)
{
    sc_song s = { 0 };
    sc_band_timeline tl;
    sc_band_timeline_build(&tl, &s);
    CHECK(tl.count == 0 && tl.total_ticks == SC_TICKS_PER_BAR_44);
    CHECK(sc_band_window_at(&tl, 0) == -1);

    /* Empty slots are skipped and indices still name the song's slots. */
    add(&s, 0, SC_PUSH_8TH);
    add(&s, 16, SC_PUSH_NONE);
    add(&s, 0, SC_PUSH_NONE);
    add(&s, 16, SC_PUSH_16TH);
    sc_band_timeline_build(&tl, &s);
    check_cover(&tl);
    CHECK(tl.count == 2 && tl.win[0].slot == 1 && tl.win[1].slot == 3);
    CHECK(tl.win[1].start == 3840 - 240);

    /* 20 + 20 bars: the second slot is cut at bar 32 and the third is dropped. */
    memset(&s, 0, sizeof s);
    add(&s, 320, SC_PUSH_8TH);
    add(&s, 320, SC_PUSH_NONE);
    add(&s, 16, SC_PUSH_NONE);
    sc_band_timeline_build(&tl, &s);
    check_cover(&tl);
    CHECK(tl.total_ticks == SC_MAX_LOOP_BARS * SC_TICKS_PER_BAR_44);
    CHECK(tl.count == 3 && tl.win[1].slot == 1 && tl.win[2].slot == 0);

    memset(&s, 0, sizeof s);
    add(&s, 65535, SC_PUSH_NONE);
    sc_band_timeline_build(&tl, &s);
    check_cover(&tl);
    CHECK(tl.count == 1);
}

int main(void)
{
    test_vectors();
    test_wrap();
    test_push_limit();
    test_limits();
    return test_finish("test_band_timeline");
}
