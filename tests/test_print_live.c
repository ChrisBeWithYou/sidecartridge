/* Notes played during a live print: the print is what the same notes give in playback, sample for
 * sample, and a print nobody plays in does not change. */
#include "test_util.h"
#include "sc_internal.h"
#include "sc/sc_events.h"

#define RATE 44100u /* with 90 BPM the tempo of a print is the song's own: 29400 frames a beat */
#define BEAT 29400
#define LEAD SC_SEAT_LEAD
#define CUT  (-1)   /* a move that never comes */

typedef struct move { int64_t at; sc_cmd cmd; } move; /* `at` counts from the downbeat */

static move note(int64_t at, int on, int seat, int pitch)
{
    move m;
    memset(&m, 0, sizeof m);
    m.at = at;
    m.cmd.type = on ? SC_CMD_NOTE_ON : SC_CMD_NOTE_OFF;
    m.cmd.u.live.seat = (uint8_t)seat;
    m.cmd.u.live.pitch = (uint8_t)pitch;
    m.cmd.u.live.velocity = on ? 52000 : 0;
    return m;
}

static move quantized(int64_t at, int seat, int pitch, int quantize, int length)
{
    move m = note(at, 1, seat, pitch);
    m.cmd.u.live.quantize = (uint8_t)quantize;
    m.cmd.u.live.length_16ths = (uint8_t)length;
    return m;
}

/* Renders from `from` to `to` (frames from the downbeat) and gives every command at its frame. */
static float *run(test_engine *t, int64_t from, int64_t to, const move *m, int n, uint32_t block)
{
    float *x = malloc(sizeof(float) * 2 * (size_t)(to - from));
    if (!x) exit(2);
    for (int64_t at = from; at < to;) {
        int64_t next = at + block < to ? at + block : to;
        for (int i = 0; i < n; ++i) {
            if (m[i].at == at)
                CHECK(sc_engine_post(t->e, &m[i].cmd));
            else if (m[i].at > at && m[i].at < next)
                next = m[i].at;
        }
        sc_engine_render(t->e, x + 2 * (at - from), (uint32_t)(next - at));
        at = next;
    }
    return x;
}

static void post_print(test_engine *t, const sc_print *p)
{
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_PRINT;
    c.u.print = *p;
    CHECK(sc_engine_post(t->e, &c));
}

typedef struct take { float *x; int64_t pre, len, after; sc_stats st; } take; /* x: from the start */

#define AFTER 6000

static int g_all; /* 0: under an emulator, a sample on two bars instead of four */

static take print_live(const sc_song *s, const sc_print *p, const move *m, int n, uint32_t block)
{
    take k;
    sc_print_plan q;
    CHECK(sc_print_plan_make(s, p, RATE, &q));
    k.pre = (int64_t)q.preroll_frames;
    k.len = (int64_t)q.frames;
    k.after = AFTER + (int64_t)q.tail_max;
    test_engine t = te_make(RATE, 512u);
    te_post_song(&t, s);
    post_print(&t, p);
    k.x = run(&t, -k.pre, k.len + k.after, m, n, block);
    sc_engine_stats(t.e, &k.st);
    CHECK(k.st.prints_done == 1 && k.st.print_downbeat == (uint64_t)k.pre);
    te_free(&t);
    return k;
}

static int64_t first_diff(const float *a, const float *b, int64_t frames)
{
    for (int64_t i = 0; i < 2 * frames; ++i)
        if (a[i] != b[i]) return i / 2;
    return -1;
}

static int64_t first_sound(const float *x, int64_t from, int64_t to)
{
    for (int64_t i = from; i < to; ++i)
        if (x[2 * i] != 0.0f || x[2 * i + 1] != 0.0f) return i;
    return -1;
}

/* A band at 90 BPM with a lead that has every effect on it, as heavy as a style may make it. */
static void band(sc_song *s, const char *style, uint8_t engine)
{
    sc_song_demo(s);
    int id = 0;
    while (id < sc_style_count() && strcmp(style, sc_style_id(id))) ++id;
    CHECK(sc_song_apply_style(s, id, 0, 1, false));
    sc_song_set_engine(s, engine);
    CHECK(sc_song_apply_style_sounds(s, id));
    s->tempo_bpm = 90.0f;
    if (!g_all)
        s->chord_count = 2;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (s->seats[i].role == SC_SEAT_DRUMS) s->seats[i].print = 1;
    sc_seat *l = &s->seats[LEAD];
    sc_seat_default(l, SC_SEAT_LEAD); /* the demo's is muted */
    l->patch.engine = engine;
    l->level = 0.3f;
    l->echo = l->room = 60;
    l->patch.ensemble = 60;
    l->tone = 40;
    l->pan = 20;
    sc_song_compile(s);
}

#define MELODY 13
/* What somebody plays: legato, a chord, the same note again, one on the next beat for its own
 * length, one over the loop point and one never let go. `L`: frames in a loop. */
static void melody(move m[MELODY], int seat, int64_t L)
{
    const move k[MELODY] = {
        note(5003, 1, seat, 72),          note(17011, 1, seat, 76),
        note(18000, 0, seat, 72),         note(29400, 1, seat, 79),
        note(29400, 1, seat, 84),         note(40001, 1, seat, 76),
        note(61234, 0, seat, 76),         note(61234, 0, seat, 79),
        note(70000, 0, seat, 84),         quantized(90000, seat, 81, SC_QUANT_BEAT, 3),
        note(L - 7001, 1, seat, 74),      note(L + 9001, 0, seat, 74),
        note(2 * L - 12345, 1, seat, 77),
    };
    memcpy(m, k, sizeof k);
}

/* ---- The print is playback -------------------------------------------------------------------- */

static void check_playback(const char *style, uint8_t engine)
{
    sc_song s;
    sc_print p;
    band(&s, style, engine);
    sc_print_default(&p);
    p.start = SC_PRINT_START_CLEAN;
    p.loops = 2;
    const int64_t L = (int64_t)sc_song_loop_frames(&s, RATE);
    move m[MELODY + 1], h[MELODY + 1];
    melody(m, LEAD, L);
    melody(h, LEAD, L);
    m[MELODY] = note(-2000, 1, LEAD, 69);                       /* held into the downbeat */
    h[MELODY] = quantized(0, LEAD, 69, SC_QUANT_BEAT, 0);       /* playback: on the one */

    static const uint32_t blocks[] = { 64u, 256u, 333u };
    test_engine t = te_make(RATE, 512u);
    te_post_song(&t, &s);
    te_post(&t, SC_CMD_PLAY);
    float *want = run(&t, 0, 2 * L, h, MELODY + 1, 256);
    te_free(&t);
    take none = print_live(&s, &p, NULL, 0, 256);
    for (int left_out = 0; left_out < 2; ++left_out) { /* the seat is in the print, or its flag is off */
        s.seats[LEAD].print = (uint8_t)!left_out;
        for (int i = g_all && !left_out ? 0 : 2; i < 3; ++i) {
            take k = print_live(&s, &p, m, MELODY + 1, blocks[i]);
            const int64_t d = first_diff(k.x + 2 * k.pre, want, k.len);
            CHECK(k.len == 2 * L);
            CHECK_MSG(d < 0, "%s engine %u block %u out %d: differs at %lld", style, engine, blocks[i],
                      left_out, (long long)d);
            CHECK(first_sound(k.x, 0, k.pre) < 0);
            CHECK(first_sound(k.x, k.pre + k.len, k.pre + k.len + k.after) < 0);
            CHECK(first_diff(k.x, none.x, k.pre + k.len) >= k.pre);
            free(k.x);
        }
    }

    /* A wrapped print is the second pass of playback, notes included. */
    s.seats[LEAD].print = 1;
    p.start = SC_PRINT_START_WRAP;
    p.loops = 1;
    move w[MELODY];
    for (int i = 0; i < MELODY; ++i) {
        w[i] = m[i];
        w[i].at = m[i].at < L ? m[i].at + L : CUT;
    }
    t = te_make(RATE, 512u);
    te_post_song(&t, &s);
    te_post(&t, SC_CMD_PLAY);
    float *second = run(&t, 0, 2 * L, w, MELODY, 256);
    te_free(&t);
    take k = print_live(&s, &p, m, 11, 333);
    const int64_t d = first_diff(k.x + 2 * k.pre, second + 2 * L, L);
    CHECK_MSG(d < 0, "%s engine %u: wrapped differs at %lld", style, engine, (long long)d);
    free(k.x);
    free(second);
    free(none.x);
    free(want);
}

/* The instrument of a player who is muted: his part stays out, what is played on it is in. */
static void check_muted_player(uint8_t engine)
{
    sc_song s, out;
    sc_print p;
    band(&s, "soul", engine);
    sc_print_default(&p);
    p.start = SC_PRINT_START_CLEAN;
    out = s;
    out.seats[SC_SEAT_BASS].print = 0;
    const move m[] = { note(30001, 1, SC_SEAT_BASS, 40), note(50000, 0, SC_SEAT_BASS, 40),
                       note(100000, 1, SC_SEAT_BASS, 43) };
    test_engine t = te_make(RATE, 512u);
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_SEAT_MUTE;
    c.u.mute.seat = SC_SEAT_BASS;
    c.u.mute.on = 1;
    CHECK(sc_engine_post(t.e, &c));
    te_post_song(&t, &s);
    te_post(&t, SC_CMD_PLAY);
    const int64_t L = (int64_t)sc_song_loop_frames(&s, RATE);
    float *want = run(&t, 0, L, m, 3, 256);
    te_free(&t);
    take k = print_live(&out, &p, m, 3, 333), none = print_live(&out, &p, NULL, 0, 256);
    const int64_t d = first_diff(k.x + 2 * k.pre, want, L);
    CHECK_MSG(d < 0, "engine %u: muted player differs at %lld", engine, (long long)d);
    const int64_t from = first_diff(k.x, none.x, k.pre + L) - k.pre;
    CHECK_MSG(from >= 30001 && from < 30001 + 400, "engine %u: heard at %lld", engine, (long long)from);
    free(k.x);
    free(none.x);
    free(want);
}

/* ---- Start, count-in, end ------------------------------------------------------------------------ */

static void check_start(void)
{
    sc_song s;
    sc_print p;
    band(&s, "soul", SC_ENGINE_CHIP);
    sc_print_default(&p);
    p.count_in = 1;
    take none = print_live(&s, &p, NULL, 0, 256);
    const int64_t pre = none.pre, all = none.pre + none.len + none.after;

    /* Struck in the count-in and let go before the downbeat: not there at all. */
    const move gone[] = { note(-pre, 1, LEAD, 72), note(-pre + 9000, 0, LEAD, 72),
                          note(-3 * BEAT, 1, LEAD, 76), note(-1, 0, LEAD, 76) };
    take k = print_live(&s, &p, gone, 4, 333);
    CHECK(first_diff(k.x, none.x, all) < 0);
    free(k.x);

    /* Held: the clicks and the silence stay, the note opens the print. */
    const move held[] = { note(-pre + 100, 1, LEAD, 72), note(-50, 1, LEAD, 76), note(BEAT, 0, LEAD, 72) };
    k = print_live(&s, &p, held, 3, 333);
    CHECK(first_diff(k.x, none.x, all) >= pre && first_diff(k.x, none.x, all) < pre + 400);
    free(k.x);
    free(none.x);

    /* Alone, with neither character nor filter, it sounds on the exact frame, whatever the block, and just the
     * same however long it has been held. */
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (i != LEAD) s.seats[i].muted = 1;
    s.seats[LEAD].patch.character = SC_CHAR_CLEAN;
    s.seats[LEAD].tone = s.seats[LEAD].patch.ensemble = 0; /* a filter opens a few frames later */
    take a = print_live(&s, &p, held, 1, 512), b = print_live(&s, &p, held, 1, 77);
    move late = held[0];
    late.at = -1;
    take c = print_live(&s, &p, &late, 1, 512);
    CHECK_MSG(first_sound(a.x + 2 * (pre - 4 * BEAT), 0, 4 * BEAT + a.len) == 4 * BEAT, "at %lld",
              (long long)first_sound(a.x + 2 * (pre - 4 * BEAT), 0, 4 * BEAT + a.len));
    CHECK(first_diff(a.x, b.x, all) < 0 && first_diff(a.x, c.x, all) < 0);
    free(a.x);
    free(b.x);
    free(c.x);

    /* What was held before the print does not come back, also while the old sound fades. */
    test_engine t = te_make(RATE, 512u);
    te_post_song(&t, &s);
    CHECK(sc_engine_post(t.e, &held[0].cmd));
    free(te_render(&t, 3000, 512));
    p.count_in = 0;
    post_print(&t, &p);
    float *x = te_render(&t, 400000, 512);
    CHECK(first_sound(x, RATE / 200, 400000) < 0);
    free(x);
    te_free(&t);

    /* No pre-roll at all: the downbeat is now. */
    t = te_make(RATE, 512u);
    p.preroll_ms = 0;
    p.preroll_bars = 0;
    te_post_song(&t, &s);
    post_print(&t, &p);
    CHECK(sc_engine_post(t.e, &held[0].cmd));
    x = te_render(&t, 2000, 512);
    CHECK(first_sound(x, 0, 2000) == 0);
    free(x);
    te_free(&t);
}

static void check_end(void)
{
    sc_song s;
    sc_print p;
    band(&s, "soul", SC_ENGINE_CHIP);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (i != LEAD) s.seats[i].muted = 1;
    sc_print_default(&p);
    const int64_t L = (int64_t)sc_song_loop_frames(&s, RATE);
    const move m[] = { note(L - 5000, 1, LEAD, 72), note(L + 600, 1, LEAD, 79),
                       quantized(L - 3000, LEAD, 84, SC_QUANT_BAR, 4) }; /* its line is the end */
    take stop = print_live(&s, &p, m, 1, 256), more = print_live(&s, &p, m + 2, 1, 256);
    CHECK(first_sound(stop.x, 0, stop.pre + L) >= stop.pre + L - 5000);
    CHECK(first_sound(stop.x, stop.pre + L, stop.pre + L + stop.after) < 0);
    CHECK(first_sound(more.x, 0, more.pre + L + more.after) < 0);
    p.end = SC_PRINT_END_RING;
    take ring = print_live(&s, &p, m, 1, 256), late = print_live(&s, &p, m, 3, 256);
    CHECK(first_diff(stop.x, ring.x, stop.pre + L) < 0);
    CHECK(first_sound(ring.x, ring.pre + L, ring.pre + L + 100) == ring.pre + L);
    CHECK(ring.st.print_phase == SC_PRINT_DONE && ring.st.voices_active == 0);
    const move over = note(L + 2000, 1, LEAD, 72); /* the print is over, a sampler may still run */
    take quiet = print_live(&s, (sc_print[]){ { .loops = 1, .preroll_bars = 1 } }, &over, 1, 256);
    CHECK(first_sound(quiet.x, 0, quiet.pre + L + quiet.after) < 0);
    free(quiet.x);
    CHECK(first_sound(ring.x, ring.pre + L + ring.after - AFTER, ring.pre + L + ring.after) < 0);
    CHECK(first_diff(ring.x, late.x, ring.pre + L + ring.after) < 0); /* nothing begins in the tail */
    free(stop.x);
    free(more.x);
    free(ring.x);
    free(late.x);
}

/* ---- Chops, stems, commands, events ----------------------------------------------------------------- */

static void check_chops(void)
{
    sc_song s;
    sc_print p;
    sc_print_plan q;
    band(&s, "soul", SC_ENGINE_CHIP);
    sc_print_chops(&p, 16);
    CHECK(sc_print_plan_make(&s, &p, RATE, &q) && q.regions_equal);
    const int64_t R = (int64_t)q.region_frames, at = 5 * R - 40; /* early for region 5, over its line */
    const move m[] = { note(at, 1, LEAD, 72), note(5 * R + 4000, 0, LEAD, 72) };
    take none = print_live(&s, &p, NULL, 0, 256), k = print_live(&s, &p, m, 2, 256);
    const int64_t from = first_diff(k.x, none.x, k.pre + k.len) - k.pre;
    CHECK_MSG(from >= at && from < at + 400, "at %lld, want %lld", (long long)from, (long long)at);
    CHECK(k.len == 16 * R && first_sound(k.x, k.pre + k.len, k.pre + k.len + k.after) < 0);
    free(none.x);
    free(k.x);
}

static void check_stems(void)
{
    sc_song s;
    sc_print p;
    move m[MELODY];
    band(&s, "disco", SC_ENGINE_FM);
    s.seats[LEAD].print = 0;
    s.tape = 40; /* its hiss has to go into one stem */
    sc_print_default(&p);
    const int64_t L = (int64_t)sc_song_loop_frames(&s, RATE);
    melody(m, LEAD, L);
    take mix = print_live(&s, &p, m, 11, 256);
    float *sum = calloc((size_t)(2 * L), sizeof(float));
    if (!sum) exit(2);
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        if (!s.seats[i].enabled) continue;
        p.stem = (uint8_t)(1u << i);
        take k = print_live(&s, &p, m, 11, 256);
        if (i == LEAD) /* the notes are here; without them the stem is silent */
            CHECK(buf_peak(k.x + 2 * k.pre, (size_t)(2 * L)) > 0.01f);
        for (int64_t j = 0; j < 2 * L; ++j)
            sum[j] += k.x[2 * k.pre + j];
        free(k.x);
    }
    float worst = 0.0f;
    for (int64_t j = 0; j < 2 * L; ++j)
        worst = fmaxf(worst, fabsf(sum[j] - mix.x[2 * mix.pre + j]));
    CHECK_MSG(worst < 1.0e-6f, "stems miss the mix by %g", (double)worst);
    printf("stems with played notes: worst error %.2g\n", (double)worst);
    free(sum);
    free(mix.x);
}

/* ---- The played line as a file of its own ----------------------------------------------------------- */

typedef struct sink_buf { float *x; int64_t n, cap; } sink_buf;

static bool collect(void *user, const float *x, uint32_t n)
{
    sink_buf *b = user;
    if (b->n + n > b->cap)
        return false;
    memcpy(b->x + 2 * b->n, x, sizeof(float) * 2 * n);
    b->n += n;
    return true;
}

static float *replay(const sc_song *s, const sc_print *p, const sc_played *k, int n, int64_t len, bool used)
{
    sink_buf b = { malloc(sizeof(float) * 2 * (size_t)len), 0, len };
    if (!b.x) exit(2);
    test_engine t = te_make(RATE, 512u);
    if (used) { /* an engine that is in the middle of something else */
        static sc_song other;
        sc_song_demo(&other);
        te_post_song(&t, &other);
        te_post(&t, SC_CMD_PLAY);
        free(te_render(&t, 30000, 512));
    }
    CHECK(sc_print_replay(t.e, s, p, k, n, collect, &b) == (uint64_t)len && b.n == len);
    te_free(&t);
    return b.x;
}

/* tape, vinyl: 0, or both on. Returns how far mix less line is from the band alone. */
static float check_line(uint8_t engine, int wrap, int left_out, uint8_t medium)
{
    static sc_played log[SC_PLAYED_MAX];
    sc_song s;
    sc_print p;
    sc_print_plan q;
    move m[MELODY + 1];
    band(&s, "soul", engine);
    s.seats[LEAD].print = (uint8_t)!left_out;
    s.tape = s.vinyl = medium;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s.seats[i].level *= 0.5f; /* below the limiter, which goes by the whole mix */
    sc_print_default(&p);
    p.loops = 2;
    p.count_in = (uint8_t)wrap;
    p.start = (uint8_t)(wrap ? SC_PRINT_START_WRAP : SC_PRINT_START_CLEAN);
    CHECK(sc_print_plan_make(&s, &p, RATE, &q));
    const int64_t D = (int64_t)q.preroll_frames, N = (int64_t)q.frames;
    melody(m, LEAD, N / 2);
    m[MELODY] = note(-2000, 1, LEAD, 69);

    test_engine t = te_make(RATE, 512u);
    te_post_song(&t, &s);
    post_print(&t, &p);
    float *live = run(&t, -D, N + 100, m, MELODY + 1, 333);
    const int n = sc_engine_played(t.e, log, SC_PLAYED_MAX);
    CHECK(n == MELODY + 1 && log[0].at == -1 && log[0].pitch == 69 && log[1].at == 5003);
    CHECK(sc_engine_played(t.e, log, 3) == -1);
    CHECK(sc_played_seats(log, n) == 1u << LEAD && sc_played_line(&s, &p, log, n) == 1u << LEAD);
    te_free(&t);

    float *mix = replay(&s, &p, log, n, N, wrap != 0);
    const int64_t d = first_diff(mix, live + 2 * D, N);
    CHECK_MSG(d < 0, "engine %u wrap %d: the replay differs at %lld", engine, wrap, (long long)d);

    p.stem = sc_played_line(&s, &p, log, n);
    float *line = replay(&s, &p, log, n, N, false);
    p.stem = (uint8_t)~p.stem;
    float *rest = replay(&s, &p, log, n, N, false);
    p.stem = 0;
    float *alone = replay(&s, &p, NULL, 0, N, false);
    CHECK_MSG(first_sound(line, 0, N) >= 0 && first_sound(line, 0, N) < 400, "the line starts at %lld",
              (long long)first_sound(line, 0, N));
    CHECK(buf_peak(line, (size_t)(2 * N)) > 0.01f && buf_peak(mix, (size_t)(2 * N)) < 0.9f);
    float add = 0.0f, off = 0.0f;
    for (int64_t i = 0; i < 2 * N; ++i) {
        add = fmaxf(add, fabsf(mix[i] - line[i] - rest[i]));
        off = fmaxf(off, fabsf(mix[i] - line[i] - alone[i]));
    }
    CHECK_MSG(add < 1.0e-6f, "engine %u: line and band miss the mix by %g", engine, (double)add);
    if (!medium)
        CHECK_MSG(off < 1.0e-6f, "engine %u: without the line it is not the band, by %g", engine, (double)off);
    printf("line: engine %u wrap %d tape/record %u: mix - line - rest %.2g, mix - line - band alone %.2g "
           "(band peak %.2f)\n", engine, wrap, medium, (double)add, (double)off,
           (double)buf_peak(alone, (size_t)(2 * N)));
    free(live); free(mix); free(line); free(rest); free(alone);
    return off;
}

static void check_log(void)
{
    static sc_played log[SC_PLAYED_MAX];
    sc_song s;
    sc_print p;
    sc_print_plan q;
    band(&s, "soul", SC_ENGINE_CHIP);
    sc_print_default(&p);
    CHECK(sc_print_plan_make(&s, &p, RATE, &q));
    const int64_t D = (int64_t)q.preroll_frames, N = (int64_t)q.frames;
    test_engine t = te_make(RATE, 512u);
    te_post_song(&t, &s);

    /* A line on a seat whose player is in the print cannot be had alone. */
    const move bass[] = { note(1000, 1, SC_SEAT_BASS, 40), note(9000, 0, SC_SEAT_BASS, 40) };
    post_print(&t, &p);
    free(run(&t, -D, N, bass, 2, 256));
    int n = sc_engine_played(t.e, log, SC_PLAYED_MAX);
    CHECK(n == 2 && sc_played_line(&s, &p, log, n) == 0);
    s.seats[SC_SEAT_BASS].print = 0;
    CHECK(sc_played_line(&s, &p, log, n) == 1u << SC_SEAT_BASS);

    /* The next print begins with an empty log; what is let go before the downbeat is not in it. */
    const move gone[] = { note(-9000, 1, LEAD, 72), note(-8000, 0, LEAD, 72) };
    post_print(&t, &p);
    free(run(&t, -D, N, gone, 2, 256));
    CHECK(sc_engine_played(t.e, log, SC_PLAYED_MAX) == 0 && sc_played_seats(log, 0) == 0);

    /* More than it holds: said, not cut short. */
    post_print(&t, &p);
    free(run(&t, -D, 256, NULL, 0, 256));
    for (int i = 0; i < SC_PLAYED_MAX / 128 + 1; ++i) {
        for (int k = 0; k < 128; ++k)
            te_post_note(&t, SC_CMD_NOTE_OFF, LEAD, 72, 0);
        free(te_render(&t, 64, 64));
    }
    CHECK(sc_engine_played(t.e, log, SC_PLAYED_MAX) == -1);
    te_free(&t);
    printf("log of played notes %zu bytes\n", sizeof(sc_print_log));
}

/* The app gives the melody a seat nobody sees, with its print flag off. While nobody plays that
 * changes nothing, and neither does letting all notes go. */
static void check_nobody(void)
{
    for (int id = 0; id < sc_style_count(); id += g_all ? 1 : 11) { /* every style, the engines in turn */
        const uint8_t engine = (uint8_t)(id % SC_ENGINE_COUNT);
        sc_song s, bare;
        sc_print p;
        band(&s, sc_style_id(id), engine);
        sc_seat_default(&s.seats[LEAD], SC_SEAT_LEAD);
        s.seats[LEAD].patch.engine = engine;
        s.seats[LEAD].level = 0.3f;
        s.seats[LEAD].print = 0;
        bare = s;
        bare.seats[LEAD].enabled = 0;
        sc_song_compile(&s);
        sc_song_compile(&bare);
        sc_print_default(&p);
        move off = note(50000, 0, LEAD, 72);
        off.cmd.type = SC_CMD_ALL_NOTES_OFF;
        take a = print_live(&s, &p, &off, 1, 256), b = print_live(&bare, &p, NULL, 0, 256);
        CHECK(a.pre == b.pre && a.len == b.len);
        CHECK_MSG(first_diff(a.x, b.x, a.pre + a.len + a.after) < 0, "%s engine %u", sc_style_id(id),
                  engine);
        free(a.x);
        free(b.x);
    }
}

static void check_events(void)
{
    sc_song s;
    sc_print p;
    sc_print_plan q;
    band(&s, "soul", SC_ENGINE_CHIP);
    s.seats[LEAD].print = 0;
    sc_print_default(&p);
    CHECK(sc_print_plan_make(&s, &p, RATE, &q));
    void *mem = malloc(sc_ui_ring_size());
    sc_ui_ring *r = mem ? sc_ui_ring_init(mem, sc_ui_ring_size()) : NULL;
    if (!r) exit(2);
    test_engine t = te_make(RATE, 512u);
    sc_engine_set_ui_ring(t.e, r);
    te_post_song(&t, &s);
    post_print(&t, &p);
    const int64_t D = (int64_t)q.preroll_frames;
    const move m[] = { note(-9000, 1, LEAD, 72), note(-8000, 0, LEAD, 72), note(-700, 1, LEAD, 76),
                       note(7000, 0, LEAD, 76) };
    int on = 0, off = 0;
    for (int64_t at = -D; at < 20000; at += 1000) {
        move now[4];
        for (int i = 0; i < 4; ++i) now[i] = m[i];
        const int64_t to = at + 1000 < 20000 ? at + 1000 : 20000;
        free(run(&t, at, to, now, 4, 256));
        sc_ui_event ev;
        while (sc_ui_ring_pop(r, &ev)) {
            if (!(ev.flags & SC_UI_FLAG_LIVE)) continue;
            CHECK(ev.seat == LEAD && ev.pitch == 76);
            CHECK(ev.frame == (ev.type == SC_UI_NOTE_ON ? D : D + 7000));
            on += ev.type == SC_UI_NOTE_ON;
            off += ev.type == SC_UI_NOTE_OFF;
        }
    }
    CHECK(on == 1 && off == 1);
    te_free(&t);
    free(mem);
}

/* "all": every engine and style on whole loops; else, under an emulator, a sample of them. */
int main(int argc, char **argv)
{
    g_all = argc > 1 && !strcmp(argv[1], "all");
    if (!g_all) {
        check_playback("soul", SC_ENGINE_CHIP);
        check_muted_player(SC_ENGINE_FM);
        (void)check_line(SC_ENGINE_WAVE, 1, 1, 0);
        (void)check_line(SC_ENGINE_SID, 0, 0, 50);
    }
    for (uint8_t engine = 0; g_all && engine < SC_ENGINE_COUNT; ++engine) {
        check_playback("soul", engine);
        check_playback("rock", engine);
        check_muted_player(engine);
    }
    check_start();
    check_end();
    check_chops();
    check_stems();
    check_nobody();
    check_events();
    for (uint8_t engine = 0; g_all && engine < SC_ENGINE_COUNT; ++engine)
        (void)check_line(engine, engine & 1, engine & 2, 0);
    if (g_all)
        (void)check_line(SC_ENGINE_CHIP, 0, 1, 50);
    check_log();
    return test_finish("test_print_live");
}
