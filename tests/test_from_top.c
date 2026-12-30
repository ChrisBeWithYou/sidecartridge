/* SC_CMD_SONG with from_top: at the bar line the new song starts from its first chord, and from
 * then on it is the song a fresh engine plays. */
#include "sc_internal.h"
#include "sc/sc_events.h"
#include "test_util.h"

#define BLOCK 256u

/* Everything, which "all" asks for. Without it a sample, for an emulator: every kind of check, but not
 * each of them on every engine and in every style. */
static bool g_all;
#define STYLE_FIRST (g_all ? 0 : 4) /* two of these hold notes over the line */
#define STYLE_STEP  (g_all ? 1 : 8)

static bool post(test_engine *t, const sc_song *s, bool from_top)
{
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_SONG;
    c.from_top = from_top;
    c.u.song = s;
    return sc_engine_post(t->e, &c);
}

static size_t frames_of(const sc_song *s, uint32_t rate, int64_t ticks)
{
    return (size_t)sc__tick_frames(s, rate, ticks);
}

static size_t bars_of(const sc_song *s, uint32_t rate, int bars)
{
    return frames_of(s, rate, (int64_t)bars * SC_TICKS_PER_BAR);
}

static size_t loop_of(const sc_song *s, uint32_t rate) { return (size_t)sc_song_loop_frames(s, rate); }

/* `song` from its first bar on, as PLAY plays it. */
static float *cold(const sc_song *song, uint32_t rate, size_t frames)
{
    test_engine t = te_make(rate, 1024u);
    te_post_song(&t, song);
    te_post(&t, SC_CMD_PLAY);
    float *b = te_render(&t, frames, BLOCK);
    te_free(&t);
    return b;
}

/* First sample that differs, or n. */
static size_t differ(const float *a, const float *b, size_t n)
{
    size_t i = 0;
    while (i < n && a[i] == b[i])
        ++i;
    return i;
}

static void style_song(sc_song *s, int style, int engine)
{
    const int feel = sc_style_default_feel(style, false);
    sc_song_demo(s);
    sc_song_apply_style_prog(s, sc_style_prog_opening(style, feel), true);
    sc_song_apply_style(s, style, feel, SC_TIER_GROOVE, false);
    sc_song_set_engine(s, (uint8_t)engine);
    sc_song_apply_style_sounds(s, style);
}

/* The sample plays two bars at most. */
static void trim(sc_song *s)
{
    if (g_all)
        return;
    if (s->chord_count > 2)
        s->chord_count = 2;
    for (int i = 0; i < s->chord_count; ++i)
        s->chords[i].length_16ths = 16;
    sc_song_compile(s);
}

/* Which kind of pass the sample tries on this engine. */
static bool tries(int engine, int kind) { return g_all || engine % 4 == kind; }

static int style_of(const char *id)
{
    int i = 0;
    while (strcmp(sc_style_id(i), id))
        ++i;
    return i;
}

/* ---- The central one: a pass is what a fresh start plays ---------------------------------- */

/* A plays, B is posted in A's bar `at` (from 0). Compares B's passes after the line with the same
 * passes from a fresh engine, from pass `from` on (0 = the first). */
static void check_passes(const char *what, const sc_song *a, const sc_song *b, int at, int from, int passes,
                         uint32_t rate, uint32_t block)
{
    test_engine t = te_make(rate, 1024u);
    const size_t line = bars_of(a, rate, at + 1), early = line - bars_of(a, rate, 1) / 2;
    const size_t loop = loop_of(b, rate), n = loop * (size_t)passes;
    te_post_song(&t, a);
    te_post(&t, SC_CMD_PLAY);
    free(te_render(&t, early, block));
    CHECK(post(&t, b, true));
    free(te_render(&t, line - early, block));
    float *warm = te_render(&t, n, block), *fresh = cold(b, rate, n);
    const size_t skip = 2 * loop * (size_t)from, first = differ(warm + skip, fresh + skip, 2 * n - skip);
    CHECK_MSG(first == 2 * n - skip, "%s: pass %d differs at frame %u of %u", what,
              (int)((skip + first) / 2 / loop) + 1, (unsigned)((skip + first) / 2 % loop), (unsigned)loop);
    CHECK_MSG(buf_peak(warm + 2 * loop * (size_t)(passes - 1), 2 * loop) > 0.02f, "%s is silent", what);
    free(warm);
    free(fresh);
    te_free(&t);
}

static void test_passes(void)
{
    sc_song a, b, rest;
    const int passes = g_all ? 3 : 2;
    const int soul = style_of("soul"), disco = style_of("disco"), jazz = style_of("jazz");
    for (int engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        style_song(&a, soul, engine);
        style_song(&b, disco, (engine + 1) % SC_ENGINE_COUNT);
        trim(&b);
        if (tries(engine, 0))
            check_passes("another style", &a, &b, 2, 1, passes, 32000u, 256u);
        /* with everything on that follows the loop */
        b.tape = b.vinyl = 80;
        b.width = 100;
        for (int i = 0; i < SC_MAX_SEATS; ++i) {
            b.seats[i].tone = 60;
            b.seats[i].sweep = 2;
            b.seats[i].room = 40;
            b.seats[i].echo = 40;
            b.seats[i].patch.ensemble = 70;
        }
        if (tries(engine, 1))
            check_passes("every effect", &a, &b, 1, 1, passes, 32000u, 256u);
        a.tape = a.vinyl = 100;
        if (tries(engine, 2))
            check_passes("every effect, from tape to tape", &a, &b, 1, 1, passes, 32000u, 333u);

        /* Nothing sounds and nobody's level moves before the line: then the first pass too. */
        style_song(&b, jazz, engine);
        trim(&b);
        rest = b;
        rest.chord_count = 0;
        rest.tempo_bpm = 97.3f;
        sc_song_compile(&rest);
        if (tries(engine, 3))
            check_passes("after silence", &rest, &b, 3, 0, g_all ? 2 : 1, 44100u, 97u);
    }
    /* the chords alone change, tempo and band stay: what the list of progressions does */
    style_song(&a, soul, SC_ENGINE_FM);
    b = a;
    sc_song_apply_style_prog(&b, sc_style_prog_at(jazz, 0), false);
    trim(&b);
    for (int at = g_all ? 0 : 2; at < (g_all ? 5 : 3); ++at)
        check_passes("other chords", &a, &b, at, 1, passes, 32000u, 256u);
    sc_song_demo(&a); /* the placeholders, and the same song again */
    check_passes("the demo again", &a, &a, 1, 1, passes, 48000u, 256u);
}

/* ---- The line itself ------------------------------------------------------------------------- */

typedef struct seen { sc_ui_event ev[4096]; int n; } seen;

static void drain(sc_ui_ring *r, seen *s)
{
    sc_ui_event ev;
    while (sc_ui_ring_pop(r, &ev))
        if (s->n < (int)(sizeof s->ev / sizeof s->ev[0]))
            s->ev[s->n++] = ev;
}

static void run_seen(test_engine *t, sc_ui_ring *r, seen *s, size_t frames)
{
    float b[2 * BLOCK];
    while (frames) {
        const uint32_t n = frames < BLOCK ? (uint32_t)frames : BLOCK;
        sc_engine_render(t->e, b, n);
        drain(r, s);
        frames -= n;
    }
}

/* Note-ons from frame `from` on, relative to it, for `frames`. */
static int onsets(const seen *s, uint64_t from, uint64_t frames, sc_ui_event *out, int max)
{
    int n = 0;
    for (int i = 0; i < s->n && n < max; ++i)
        if (s->ev[i].type == SC_UI_NOTE_ON && (uint64_t)s->ev[i].frame >= from &&
            (uint64_t)s->ev[i].frame < from + frames) {
            out[n] = s->ev[i];
            out[n++].frame -= from;
        }
    return n;
}

/* The ring lies somewhere in `*mem`, which the caller frees. */
static sc_ui_ring *ring_make(test_engine *t, void **mem)
{
    *mem = malloc(sc_ui_ring_size());
    sc_ui_ring *r = *mem ? sc_ui_ring_init(*mem, sc_ui_ring_size()) : NULL;
    if (!r) exit(2);
    sc_engine_set_ui_ring(t->e, r);
    return r;
}

static void test_line(void)
{
    static seen s, fresh;
    static sc_ui_event x[1024], y[1024];
    const uint32_t rate = 48000u;
    sc_song a, b;
    int held_over = 0, styles = 0;
    for (int style = STYLE_FIRST; style < sc_style_count(); style += STYLE_STEP, ++styles) {
        style_song(&a, (style + 7) % sc_style_count(), style % SC_ENGINE_COUNT);
        a.chord_count = 2; /* chords that go on past the line: two of a bar and a half */
        a.chords[0].length_16ths = a.chords[1].length_16ths = 24;
        sc_song_compile(&a);
        style_song(&b, style, style % SC_ENGINE_COUNT);
        trim(&b);
        const size_t line = bars_of(&a, rate, 2), early = bars_of(&a, rate, 1) + 1000u;
        const size_t loop = loop_of(&b, rate);

        test_engine t = te_make(rate, BLOCK), c = te_make(rate, BLOCK);
        void *mem, *mem_c;
        sc_ui_ring *r = ring_make(&t, &mem), *q = ring_make(&c, &mem_c);
        s.n = fresh.n = 0;
        te_post_song(&t, &a);
        te_post(&t, SC_CMD_PLAY);
        run_seen(&t, r, &s, early);
        CHECK(post(&t, &b, true));
        run_seen(&t, r, &s, line - early);
        sc_stats st;
        sc_engine_stats(t.e, &st);
        CHECK(st.song_serial == 1);
        run_seen(&t, r, &s, 1);
        sc_engine_stats(t.e, &st);
        CHECK_MSG(st.song_serial == 2 && st.bar == 0 && st.beat == 0 && st.tick_in_beat == 0, "%s: bar %u beat %u",
                  sc_style_id(style), st.bar, st.beat);
        int held = 0; /* what the old song held is let go: only the new one's notes are */
        for (int i = 0; i < SC_MAX_VOICES; ++i) {
            const sc_voice *v = &t.e->pool.voices[i];
            held += v->active && !v->released;
        }
        CHECK_MSG(held == onsets(&s, line, 1, x, 1024), "%s: %d held", sc_style_id(style), held);
        run_seen(&t, r, &s, loop - 1);

        te_post_song(&c, &b);
        te_post(&c, SC_CMD_PLAY);
        run_seen(&c, q, &fresh, loop);

        /* the first pass has the notes of a fresh start on the same frames, none of the old song */
        const int n = onsets(&s, line, loop, x, 1024), m = onsets(&fresh, 0, loop, y, 1024);
        CHECK_MSG(n == m && n > 0, "%s: %d notes, a fresh start has %d", sc_style_id(style), n, m);
        for (int i = 0; i < n && i < m; ++i)
            CHECK_MSG(x[i].frame == y[i].frame && x[i].seat == y[i].seat && x[i].pitch == y[i].pitch &&
                          x[i].velocity == y[i].velocity,
                      "%s: note %d", sc_style_id(style), i);

        /* what the interface is told: the song on the line, one downbeat of bar 1 there, then on */
        int songs = 0, beats = 0, offs = 0;
        for (int i = 0; i < s.n; ++i) {
            const sc_ui_event *ev = &s.ev[i];
            if (ev->type == SC_UI_SONG && ev->serial == 2) {
                ++songs;
                CHECK((uint64_t)ev->frame == line);
            }
            if (ev->type == SC_UI_NOTE_OFF && (uint64_t)ev->frame == line)
                ++offs;
            if (ev->type == SC_UI_BEAT && (uint64_t)ev->frame >= line) {
                const int64_t tick = (int64_t)beats++ * SC_PPQ;
                if (tick < b.chord_count * (int64_t)SC_TICKS_PER_BAR && tick < 4 * SC_TICKS_PER_BAR &&
                    tick < sc__song_total_ticks(&b))
                    CHECK_MSG(ev->bar == tick / SC_TICKS_PER_BAR && ev->beat == tick % SC_TICKS_PER_BAR / SC_PPQ &&
                                  (uint64_t)ev->frame == line + frames_of(&b, rate, tick),
                              "%s: beat %d is %u.%u", sc_style_id(style), beats, ev->bar, ev->beat);
            }
        }
        held_over += offs > 0;
        CHECK(songs == 1 && beats > 0);
        CHECK(sc_ui_ring_dropped(r) == 0 && t.e->queue.dropped == 0);
        free(mem);
        free(mem_c);
        te_free(&t);
        te_free(&c);
    }
    printf("notes let go on the line in %d of %d styles\n", held_over, styles);
    CHECK(held_over > 0);
}

/* A late note of the old song and an early one of the new: pushed there by the test hook. */
static void test_across_the_line(void)
{
    static seen s;
    static sc_ui_event x[64];
    const uint32_t rate = 48000u;
    sc_song a, b;
    sc_song_demo(&a);
    sc_song_demo(&b);
    a.key_root = 6; /* no pitch of one is in the other's first chord */
    a.tempo_bpm = b.tempo_bpm = 400.0f; /* the last notes before the line are late enough to cross it */
    sc_song_compile(&a);
    sc_song_compile(&b);
    for (int late = 0; late < 2; ++late) {
        test_engine t = te_make(rate, BLOCK);
        void *mem;
        sc_ui_ring *r = ring_make(&t, &mem);
        const size_t line = bars_of(&a, rate, 2);
        const int32_t off = late ? 3800 : -3000;
        s.n = 0;
        for (uint8_t p = 0; late && p < SC_MAX_SEATS; ++p)
            sc__engine_debug_offset(t.e, p, off);
        te_post_song(&t, &a);
        te_post(&t, SC_CMD_PLAY);
        run_seen(&t, r, &s, line - rate / 4u);
        CHECK(post(&t, &b, true));
        if (!late) /* the generator is still short of the line */
            for (uint8_t p = 0; p < SC_MAX_SEATS; ++p)
                sc__engine_debug_offset(t.e, p, off);
        run_seen(&t, r, &s, rate / 4u + 1u);
        const int at_line = onsets(&s, line, 1, x, 64);
        if (!late)
            CHECK_MSG(at_line > 0, "the early downbeat was lost");
        for (int i = 0; i < SC_MAX_VOICES; ++i) {
            const sc_voice *v = &t.e->pool.voices[i];
            CHECK(!v->active || v->released || v->pitch % 12 != 6 || late == 0);
        }
        run_seen(&t, r, &s, 3700u); /* before anything of the new song is due if it is late */
        CHECK_MSG(!late || onsets(&s, line, 3701, x, 64) == 0, "a late note of the old song");
        free(mem);
        te_free(&t);
    }
}

/* A chord that came early stays in the pass before it, here as after PLAY. */
static void test_push(void)
{
    static seen s, fresh;
    static sc_ui_event x[1024], y[1024];
    const uint32_t rate = 48000u;
    sc_song a, b;
    style_song(&a, style_of("soul"), SC_ENGINE_CHIP);
    int struck = 0, heard = 0, styles = 0;
    for (int style = STYLE_FIRST; style < sc_style_count(); style += STYLE_STEP, ++styles) {
        style_song(&b, style, SC_ENGINE_CHIP);
        trim(&b);
        b.chords[0].push = SC_PUSH_8TH;
        sc_song_compile(&b);
        const size_t line = bars_of(&a, rate, 1), loop = loop_of(&b, rate);
        test_engine t = te_make(rate, BLOCK), c = te_make(rate, BLOCK);
        void *mem, *mem_c;
        sc_ui_ring *r = ring_make(&t, &mem), *q = ring_make(&c, &mem_c);
        s.n = fresh.n = 0;
        te_post_song(&t, &a);
        te_post(&t, SC_CMD_PLAY);
        run_seen(&t, r, &s, line / 2);
        CHECK(post(&t, &b, true));
        run_seen(&t, r, &s, line - line / 2 + loop);
        te_post_song(&c, &b);
        te_post(&c, SC_CMD_PLAY);
        run_seen(&c, q, &fresh, loop);
        const int n = onsets(&s, line, loop, x, 1024), m = onsets(&fresh, 0, loop, y, 1024);
        CHECK_MSG(n == m, "%s: %d notes, after PLAY %d", sc_style_id(style), n, m);
        for (int i = 0; i < n && i < m; ++i)
            CHECK(x[i].frame == y[i].frame && x[i].pitch == y[i].pitch && x[i].seat == y[i].seat);
        bool chord = false, any = false;
        for (int i = 0; i < n; ++i) {
            const uint8_t role = b.seats[x[i].seat].role;
            const bool down = (size_t)x[i].frame < frames_of(&b, rate, SC_TICKS_PER_16 / 2);
            chord = chord || (down && (role == SC_SEAT_CHORDS || role == SC_SEAT_SECTION));
            any = any || (down && role != SC_SEAT_DRUMS);
        }
        struck += chord;
        heard += any;
        free(mem);
        free(mem_c);
        te_free(&t);
        te_free(&c);
    }
    printf("first chord pushed: chords struck on the first downbeat in %d of %d styles, any pitch in %d\n",
           struck, styles, heard);
}

/* ---- Moves over the line ---------------------------------------------------------------------- */

static void test_moves(void)
{
    static seen s;
    static sc_ui_event x[1024];
    const uint32_t rate = 48000u;
    sc_song a, b;
    style_song(&a, style_of("soul"), SC_ENGINE_CHIP);
    style_song(&b, style_of("disco"), SC_ENGINE_CHIP);
    const size_t line = bars_of(&a, rate, 3), bar = bars_of(&a, rate, 1);
    const int drums = sc_song_find_seat(&b, SC_SEAT_DRUMS), bass = sc_song_find_seat(&b, SC_SEAT_BASS);
    test_engine t = te_make(rate, BLOCK);
    void *mem;
    sc_ui_ring *r = ring_make(&t, &mem);
    sc_cmd c;
    s.n = 0;
    te_post_song(&t, &a);
    te_post(&t, SC_CMD_PLAY);
    run_seen(&t, r, &s, line - bar / 2);
    CHECK(post(&t, &b, true));
    memset(&c, 0, sizeof c); /* the bass out at the bar line, a fill up to it and another bar of one */
    c.type = SC_CMD_SEAT_MUTE;
    c.u.mute.seat = (uint8_t)bass;
    c.u.mute.on = 1;
    c.u.mute.quantize = SC_QUANT_BAR;
    CHECK(sc_engine_post(t.e, &c));
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_FILL;
    c.u.fill.length = SC_FILL_TO_BAR;
    c.u.fill.energy = 1;
    CHECK(sc_engine_post(t.e, &c));
    te_post_note(&t, SC_CMD_NOTE_ON, SC_SEAT_LEAD, 91, 40000);
    run_seen(&t, r, &s, 1000);
    c.u.fill.length = SC_FILL_ONE_BAR;
    CHECK(sc_engine_post(t.e, &c));
    run_seen(&t, r, &s, bar / 2 - 1000 + 1);

    int bassy = 0, hits[16] = { 0 };
    const int n = onsets(&s, line, 1, x, 1024);
    for (int i = 0; i < n; ++i) {
        bassy += x[i].seat == bass;
        if (x[i].seat == drums && x[i].pitch < 16)
            ++hits[x[i].pitch];
    }
    CHECK(bassy == 0);
    int most = 0, any = 0;
    for (int i = 0; i < 16; ++i) {
        most = hits[i] > most ? hits[i] : most;
        any += hits[i];
    }
    CHECK_MSG(any > 0 && most == 1, "the fill's landing: %d hits, %d on one drum", any, most);
    int live = 0;
    for (int i = 0; i < SC_MAX_VOICES; ++i) {
        const sc_voice *v = &t.e->pool.voices[i];
        live += v->active && v->live && !v->released && v->pitch == 91;
        CHECK(!v->active || v->live || v->released || v->seat != bass);
    }
    CHECK(live == 1); /* what the player holds goes on */
    sc_stats st;
    sc_engine_stats(t.e, &st);
    CHECK(st.live_mutes == 1u << bass && st.live_fill == SC_FILL_PLAYING && st.bar == 0);
    run_seen(&t, r, &s, bars_of(&b, rate, 1)); /* the fill's bar is the new song's first */
    sc_engine_stats(t.e, &st);
    CHECK(st.live_fill == SC_FILL_NONE && st.bar == 1);
    uint64_t end = 0;
    for (int i = 0; i < s.n; ++i)
        if (s.ev[i].type == SC_UI_FILL && !s.ev[i].pitch)
            end = (uint64_t)s.ev[i].frame;
    CHECK(end == line + bars_of(&b, rate, 1));
    free(mem);
    te_free(&t);
}

/* ---- Which post counts --------------------------------------------------------------------- */

static void check_place(const char *what, uint32_t bar, bool first, bool second, int posts)
{
    const uint32_t rate = 48000u;
    sc_song a, b, d;
    sc_song_demo(&a);
    b = d = a;
    b.key_root = 2;
    d.key_root = 4;
    sc_song_compile(&b);
    sc_song_compile(&d);
    test_engine t = te_make(rate, BLOCK);
    const size_t line = bars_of(&a, rate, 2);
    te_post_song(&t, &a);
    te_post(&t, SC_CMD_PLAY);
    free(te_render(&t, line - 20000u, BLOCK));
    CHECK(post(&t, &b, first));
    free(te_render(&t, 5000u, BLOCK));
    if (posts > 1)
        CHECK(post(&t, &d, second));
    free(te_render(&t, 15001u, BLOCK));
    sc_stats st;
    sc_engine_stats(t.e, &st);
    CHECK_MSG(st.song_serial == 2 && st.bar == bar && st.beat == 0, "%s: bar %u", what, st.bar);
    /* the song after it is on its own again */
    CHECK(post(&t, &a, false));
    free(te_render(&t, bars_of(&a, rate, 1), BLOCK));
    sc_engine_stats(t.e, &st);
    CHECK_MSG(st.song_serial == 3 && st.bar == bar + 1, "%s, then another: bar %u", what, st.bar);
    te_free(&t);
}

static void test_posts(void)
{
    check_place("without it", 2, false, false, 1);
    check_place("with it", 0, true, false, 1);
    check_place("replaced by an edit", 0, true, false, 2);
    check_place("replacing one", 0, false, true, 2);
    check_place("neither", 2, false, false, 2);
}

/* Without the option nothing depends on the byte being there; with it, not on the block size. */
static void test_blocks(void)
{
    sc_song a, b;
    float *one = NULL;
    const uint32_t blocks[] = { 256u, 64u, 1000u, 37u };
    style_song(&a, style_of("funk"), SC_ENGINE_WAVE);
    style_song(&b, style_of("soul"), SC_ENGINE_FM);
    trim(&b);
    const size_t line = bars_of(&a, 32000u, 1), from = line / 2, n = line + loop_of(&b, 32000u);
    for (size_t k = 0; k < sizeof blocks / sizeof blocks[0]; k += g_all ? 1 : 3) {
        test_engine t = te_make(32000u, 1024u);
        te_post_song(&t, &a);
        te_post(&t, SC_CMD_PLAY);
        free(te_render(&t, from, blocks[k]));
        CHECK(post(&t, &b, true));
        float *x = te_render(&t, n - from, blocks[k]);
        if (one) {
            CHECK_MSG(differ(one, x, 2 * (n - from)) == 2 * (n - from), "blocks of %u", blocks[k]);
            free(x);
        } else {
            one = x;
        }
        te_free(&t);
    }
    free(one);
}

/* No click: what the old song holds over the line is released there. No step after it is much larger
 * than those the song made before, and it is not cut off either. */
static void test_no_click(void)
{
    const size_t half = 24000u, tail = 200u; /* frames */
    for (int engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        int held_in = 0;
        for (int style = g_all ? 0 : style_of("jazz"); style < sc_style_count() && held_in < (g_all ? 2 : 1); ++style) {
            sc_song a, b;
            style_song(&a, style, engine);
            a.chord_count = 2;
            a.chords[0].length_16ths = a.chords[1].length_16ths = 24;
            a.width = 0;
            for (int i = 0; i < SC_MAX_SEATS; ++i)
                if (a.seats[i].role == SC_SEAT_DRUMS)
                    a.seats[i].enabled = 0;
            sc_song_compile(&a);
            b = a;
            b.chord_count = 0; /* nothing after the line but what is left of the old song */
            sc_song_compile(&b);
            const size_t line = bars_of(&a, 48000u, 1);
            test_engine t = te_make(48000u, BLOCK);
            te_post_song(&t, &a);
            te_post(&t, SC_CMD_PLAY);
            free(te_render(&t, line - half, BLOCK));
            CHECK(post(&t, &b, true));
            float *x = te_render(&t, half, BLOCK);
            int held = 0;
            for (int i = 0; i < SC_MAX_VOICES; ++i) {
                const sc_voice *v = &t.e->pool.voices[i];
                held += v->active && !v->released && v->off_frame > (int64_t)line + 4800;
            }
            if (held) {
                float *y = te_render(&t, half, BLOCK);
                float before = 0.0f, after = fabsf(y[0] - x[2 * half - 2]);
                for (size_t i = 1; i < half; ++i) {
                    before = fmaxf(before, fabsf(x[2 * i] - x[2 * i - 2]));
                    after = fmaxf(after, fabsf(y[2 * i] - y[2 * i - 2]));
                }
                printf("%s, %s: %d held, largest step %.4f before the line, %.4f after\n",
                       sc_engine_label((uint8_t)engine), sc_style_id(style), held, (double)before, (double)after);
                CHECK_MSG(after <= before * 1.05f + 1e-4f, "%s in %s: a click", sc_engine_label((uint8_t)engine),
                          sc_style_id(style));
                CHECK(buf_peak(y, 2 * tail) > 0.0f);
                ++held_in;
                free(y);
            }
            free(x);
            te_free(&t);
        }
        CHECK_MSG(held_in > 0, "%s: nothing held", sc_engine_label((uint8_t)engine));
    }
}

/* ---- Prints ------------------------------------------------------------------------------------- */

/* Posted during a print it waits, the print is what it would have been, and PLAY starts the new one. */
static void test_print(void)
{
    const uint32_t rate = 32000u;
    sc_song a, b;
    style_song(&a, style_of("soul"), SC_ENGINE_FM);
    style_song(&b, style_of("disco"), SC_ENGINE_CHIP);
    trim(&a);
    trim(&b);
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_PRINT;
    sc_print_default(&c.u.print);
    sc_print_plan plan;
    CHECK(sc_print_plan_make(&a, &c.u.print, rate, &plan));
    const size_t n = (size_t)(plan.preroll_frames + plan.frames);
    float *was = NULL;
    for (int with = 0; with < 2; ++with) {
        test_engine t = te_make(rate, BLOCK);
        te_post_song(&t, &a);
        CHECK(sc_engine_post(t.e, &c));
        float *x = te_render(&t, n / 2, BLOCK), *y;
        if (with)
            CHECK(post(&t, &b, true));
        y = te_render(&t, n - n / 2 + 1000, BLOCK);
        sc_stats st;
        sc_engine_stats(t.e, &st);
        CHECK(st.prints_done == 1 && !st.playing && st.song_serial == (with ? 2u : 1u));
        if (with) {
            CHECK(differ(was, y, 2 * (n - n / 2 + 1000)) == 2 * (n - n / 2 + 1000));
            te_post(&t, SC_CMD_PLAY);
            float *p = te_render(&t, loop_of(&b, rate), BLOCK), *f = cold(&b, rate, loop_of(&b, rate));
            CHECK(differ(p, f, 2 * loop_of(&b, rate)) == 2 * loop_of(&b, rate));
            free(p);
            free(f);
            free(y);
        } else {
            was = y;
        }
        free(x);
        te_free(&t);
    }
    free(was);
}

int main(int argc, char **argv)
{
    g_all = argc > 1 && !strcmp(argv[1], "all");
    test_posts();
    test_passes();
    test_line();
    test_across_the_line();
    test_push();
    test_moves();
    test_blocks();
    test_no_click();
    test_print();
    return test_finish("test_from_top");
}
