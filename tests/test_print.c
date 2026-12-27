/* Prints: exact downbeat, bars and end, equal loops, stems, chops, sessions, one-shots, and a
 * live print that equals the file print. */
#include "test_util.h"
#include "sc_internal.h"
#include "sc/sc_events.h"

typedef struct take_buf { float *x; size_t n, cap; } take_buf; /* n, cap in frames */

static bool collect(void *user, const float *s, uint32_t n)
{
    take_buf *b = user;
    if (b->n + n > b->cap) {
        b->cap = (b->n + n) * 2;
        b->x = realloc(b->x, b->cap * 2 * sizeof(float));
        if (!b->x) exit(2);
    }
    if (n) /* one-shots first call without frames, when there is no buffer yet */
        memcpy(b->x + 2 * b->n, s, (size_t)n * 2 * sizeof(float));
    b->n += n;
    return true;
}

static take_buf file_print(uint32_t rate, const sc_song *s, const sc_print *p)
{
    test_engine t = te_make(rate, 256u);
    take_buf b = { NULL, 0, 0 };
    const uint64_t n = sc_print_render(t.e, s, p, collect, &b);
    CHECK(n == b.n);
    te_free(&t);
    return b;
}

static void post_print(test_engine *t, const sc_print *p)
{
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_PRINT;
    c.u.print = *p;
    CHECK(sc_engine_post(t->e, &c));
}

static size_t first_diff(const float *a, const float *b, size_t frames)
{
    for (size_t i = 0; i < 2 * frames; ++i)
        if (a[i] != b[i]) return i / 2;
    return (size_t)-1;
}

static size_t first_sound(const float *b, size_t from, size_t to)
{
    for (size_t i = from; i < to; ++i)
        if (b[2 * i] != 0.0f || b[2 * i + 1] != 0.0f) return i;
    return (size_t)-1;
}

static int style_id(const char *id)
{
    for (int i = 0; i < sc_style_count(); ++i)
        if (!strcmp(id, sc_style_id(i))) return i;
    return -1;
}

/* A band in a style; `drums` sets the drummer's print flag. */
static void band(sc_song *s, const char *style, float bpm, uint8_t engine, uint8_t drums)
{
    sc_song_demo(s);
    CHECK(sc_song_apply_style(s, style_id(style), 0, 1, false));
    s->seats[SC_SEAT_ARP].enabled = 0;
    s->tempo_bpm = bpm;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (s->seats[i].role == SC_SEAT_DRUMS) s->seats[i].print = drums;
    sc_song_set_engine(s, engine);
}

/* ---- Frames ------------------------------------------------------------------------ */

static void check_plan(void)
{
    static const float tempo[] = { 60.0f, 90.0f, 97.3f, 112.0f, 133.0f, 71.0f, 174.0f, 20.0f, 400.0f };
    static const uint32_t rate[] = { 44100u, 48000u, 32000u };
    for (size_t r = 0; r < 3; ++r)
        for (size_t i = 0; i < sizeof tempo / sizeof tempo[0]; ++i)
            for (uint8_t regions = 0; regions <= 16; regions = (uint8_t)(regions ? regions * 2 : 4)) {
                sc_song s;
                sc_print p;
                sc_print_plan q;
                sc_song_demo(&s);
                s.tempo_bpm = tempo[i];
                sc_print_default(&p);
                p.regions = regions;
                p.loops = 3;
                CHECK(sc_print_plan_make(&s, &p, rate[r], &q));
                CHECK_MSG(q.tempo_exact, "tempo %.2f rate %u", (double)tempo[i], rate[r]);
                CHECK(q.loop_frames % 16 == 0 && q.frames == 3 * q.loop_frames);
                CHECK(fabs((double)q.tempo_bpm - (double)tempo[i]) <=
                      (double)tempo[i] * 0.51 / (60.0 * rate[r] / (double)tempo[i]) * (tempo[i] < 400.0f ? 1 : 2) + 1e-5);
                if (regions) {
                    CHECK(q.regions_equal && q.regions_on_beat);
                    CHECK(q.region_frames * regions == q.loop_frames);
                }
            }
    sc_song s;
    sc_print p;
    sc_print_plan q;
    sc_song_demo(&s);
    s.tempo_bpm = 90.0f; /* 29400 frames a beat: nothing to move */
    sc_print_default(&p);
    CHECK(sc_print_plan_make(&s, &p, 44100u, &q) && q.tempo_bpm == 90.0f && q.loop_frames == 470400u);
    CHECK(q.preroll_frames == 117600u && q.tail_max == 0);
    s.tempo_bpm = 300.0f; /* a bar is 0.8 s: the second counts */
    CHECK(sc_print_plan_make(&s, &p, 44100u, &q) && q.preroll_frames == 44100u);
    s.tempo_bpm = 97.3f;
    p.keep_tempo = 1;
    CHECK(sc_print_plan_make(&s, &p, 44100u, &q) && q.tempo_bpm == 97.3f && !q.tempo_exact);
    /* Seven beats in 16 regions: equal, but not on beats. */
    p.keep_tempo = 0;
    p.regions = 16;
    s.chord_count = 1;
    s.chords[0].length_16ths = 28;
    CHECK(sc_print_plan_make(&s, &p, 44100u, &q) && q.regions_equal && !q.regions_on_beat);
    CHECK(q.loop_frames % 16 == 0 && q.loop_frames % 7 == 0);
    CHECK(!sc_print_plan_make(NULL, &p, 44100u, &q) && !sc_print_plan_make(&s, &p, 0u, &q));
}

/* Every bar of a print starts a chord on its exact frame. The pads of the voices are muted
 * down to a chords seat with short notes and a clean character, so what comes before each
 * bar is exact silence. */
static void check_bars(float bpm, uint32_t rate, bool keep_tempo)
{
    sc_song s;
    sc_print p;
    sc_print_plan q;
    sc_song_demo(&s);
    s.tempo_bpm = bpm;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s.seats[i].muted = i != SC_SEAT_CHORDS;
    s.seats[SC_SEAT_CHORDS].patch.character = SC_CHAR_CLEAN;
    s.seats[SC_SEAT_CHORDS].feel.length_pct = 25;
    sc_print_default(&p);
    p.loops = 2;
    p.keep_tempo = keep_tempo;
    CHECK(sc_print_plan_make(&s, &p, rate, &q));

    test_engine t = te_make(rate, 512u);
    te_post_song(&t, &s);
    post_print(&t, &p);
    const size_t D = (size_t)q.preroll_frames, total = D + (size_t)q.frames;
    float *b = te_render(&t, total + rate, 512);
    CHECK_MSG(first_sound(b, 0, total) == D, "tempo %.2f: downbeat at %zu, want %zu", (double)bpm,
              first_sound(b, 0, total), D);
    const double bar = 240.0 * rate / (double)q.tempo_bpm;
    for (int k = 0; k < 8; ++k) {
        const size_t at = D + (k / 4) * (size_t)q.loop_frames +
                          (keep_tempo ? (size_t)((k % 4) * bar + 0.5)
                                      : (size_t)q.loop_frames / 4 * (size_t)(k % 4));
        CHECK_MSG(first_sound(b, at - (size_t)(bar / 4), total) == at, "tempo %.2f bar %d at %zu, want %zu",
                  (double)bpm, k, first_sound(b, at - (size_t)(bar / 4), total), at);
    }
    CHECK(first_sound(b, total, total + rate) == (size_t)-1);
    sc_stats st;
    sc_engine_stats(t.e, &st);
    CHECK(st.print_phase == SC_PRINT_DONE && st.prints_done == 1 && !st.playing);
    CHECK(st.print_downbeat == D && st.print_end == total && st.print_frames_to_go == 0);
    free(b);
    te_free(&t);
}

/* ---- Equal loops, live equals file --------------------------------------------------- */

static void check_loops(const sc_song *s, uint32_t rate, uint8_t start, const char *what)
{
    sc_print p;
    sc_print_plan q;
    sc_print_default(&p);
    p.loops = 3;
    p.start = start;
    p.drums = SC_PRINT_DRUMS_ON;
    CHECK(sc_print_plan_make(s, &p, rate, &q));
    take_buf b = file_print(rate, s, &p);
    const size_t L = (size_t)q.loop_frames;
    CHECK_MSG(b.n == q.frames, "%s: %zu frames, want %llu", what, b.n, (unsigned long long)q.frames);
    if (b.n == 3 * L) {
        CHECK_MSG(first_diff(b.x + 2 * L, b.x + 4 * L, L) == (size_t)-1, "%s: loop 2 != 3 at %zu", what,
                  first_diff(b.x + 2 * L, b.x + 4 * L, L));
        if (start == SC_PRINT_START_WRAP)
            CHECK_MSG(first_diff(b.x, b.x + 2 * L, L) == (size_t)-1, "%s: loop 1 != 2 at %zu", what,
                      first_diff(b.x, b.x + 2 * L, L));
        CHECK(buf_peak(b.x, 2 * b.n) > 0.02f);
    }

    /* A second run is the same, and so is a one-loop print. */
    take_buf c = file_print(rate, s, &p);
    CHECK(c.n == b.n && first_diff(b.x, c.x, b.n) == (size_t)-1);
    free(c.x);

    /* Live, in odd blocks, from an engine that has been playing something else. */
    static const uint32_t blocks[] = { 64u, 256u, 333u };
    for (int i = 0; i < 3; ++i) {
        test_engine t = te_make(rate, 512u);
        sc_song other;
        sc_song_demo(&other);
        te_post_song(&t, &other);
        te_post(&t, SC_CMD_PLAY);
        free(te_render(&t, 5000, blocks[i]));
        te_post_song(&t, s);
        post_print(&t, &p);
        const size_t before = (size_t)rate / 200 + (size_t)q.preroll_frames;
        sc_stats st0, st;
        sc_engine_stats(t.e, &st0);
        float *l = te_render(&t, before + (size_t)q.frames + 1000, blocks[i]);
        sc_engine_stats(t.e, &st);
        CHECK(st.print_downbeat == st0.frames_rendered + before);
        CHECK(first_sound(l, rate / 200, before) == (size_t)-1);
        CHECK_MSG(first_diff(l + 2 * before, b.x, b.n) == (size_t)-1, "%s block %u: live differs at %zu",
                  what, blocks[i], first_diff(l + 2 * before, b.x, b.n));
        CHECK(first_sound(l, before + b.n, before + b.n + 1000) == (size_t)-1);
        free(l);
        te_free(&t);
    }
    free(b.x);
}

/* At a tempo that needs no change, a clean print is what Play gives, sample for sample. */
static void check_is_playback(void)
{
    sc_song s;
    sc_print p;
    band(&s, "soul", 90.0f, SC_ENGINE_CHIP, 1);
    sc_song_set_take(&s, 3);
    sc_print_default(&p);
    p.start = SC_PRINT_START_CLEAN;
    p.loops = 2;
    take_buf b = file_print(44100u, &s, &p);
    test_engine t = te_make(44100u, 256u);
    te_post_song(&t, &s);
    te_post(&t, SC_CMD_PLAY);
    float *x = te_render(&t, b.n, 256);
    CHECK(first_diff(x, b.x, b.n) == (size_t)-1);
    free(x);
    te_free(&t);
    /* And a wrapped one is the second pass of playback. */
    p.start = SC_PRINT_START_WRAP;
    p.loops = 1;
    take_buf w = file_print(44100u, &s, &p);
    CHECK(first_diff(w.x, b.x + 2 * w.n, w.n) == (size_t)-1);
    free(w.x);
    free(b.x);
}

/* ---- Stems, drums, chops, sessions ------------------------------------------------------ */

static void check_stems(uint8_t engine, float gain)
{
    sc_song s;
    sc_print p;
    sc_print_plan q;
    band(&s, "disco", 118.0f, engine, 1);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s.seats[i].level *= gain;
    sc_print_default(&p);
    CHECK(sc_print_plan_make(&s, &p, 44100u, &q));
    take_buf mix = file_print(44100u, &s, &p);
    float *sum = calloc(mix.n * 2, sizeof(float));
    if (!sum) exit(2);
    int stems = 0;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        if (!((q.seats >> i) & 1u))
            continue;
        p.stem = (uint8_t)(1u << i);
        take_buf b = file_print(44100u, &s, &p);
        CHECK(b.n == mix.n);
        CHECK_MSG(buf_peak(b.x, 2 * b.n) > 0.0f, "stem %d is silent", i);
        for (size_t k = 0; k < 2 * mix.n; ++k)
            sum[k] += b.x[k];
        free(b.x);
        ++stems;
    }
    CHECK(stems >= 3);
    float worst = 0.0f;
    for (size_t k = 0; k < 2 * mix.n; ++k)
        if (fabsf(sum[k] - mix.x[k]) > worst) worst = fabsf(sum[k] - mix.x[k]);
    CHECK_MSG(worst < 1.0e-6f, "stems miss the mix by %g", (double)worst);
    printf("stems: engine %u, gain %.0f, mix peak %.3f, worst error %.2g\n", engine, (double)gain,
           (double)buf_peak(mix.x, 2 * mix.n), (double)worst);
    if (gain > 1.0f)
        CHECK(buf_peak(mix.x, 2 * mix.n) > 0.94f); /* the limiter was at work */
    free(sum);
    free(mix.x);
}

static void check_drums(void)
{
    sc_song s, none;
    sc_print p;
    band(&s, "funk", 100.0f, SC_ENGINE_CHIP, 0);
    none = s;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (none.seats[i].role == SC_SEAT_DRUMS) none.seats[i].enabled = 0;
    sc_print_default(&p);
    take_buf off = file_print(48000u, &s, &p), gone = file_print(48000u, &none, &p);
    CHECK(first_diff(off.x, gone.x, off.n) == (size_t)-1);
    p.drums = SC_PRINT_DRUMS_ON;
    take_buf on = file_print(48000u, &s, &p);
    CHECK(first_diff(off.x, on.x, off.n) != (size_t)-1);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (s.seats[i].role == SC_SEAT_DRUMS) s.seats[i].print = 1;
    p.drums = SC_PRINT_DRUMS_OFF;
    take_buf forced = file_print(48000u, &s, &p);
    CHECK(first_diff(off.x, forced.x, off.n) == (size_t)-1);
    p.drums = SC_PRINT_DRUMS_ON;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (s.seats[i].role == SC_SEAT_DRUMS) s.seats[i].muted = 1;
    take_buf muted = file_print(48000u, &s, &p); /* what is not heard is not printed */
    CHECK(first_diff(off.x, muted.x, off.n) == (size_t)-1);
    free(off.x); free(gone.x); free(on.x); free(forced.x); free(muted.x);
}

static void check_chops(void)
{
    sc_song s;
    sc_print p;
    sc_print_plan q;
    /* Short clean chord hits with loose timing, one chord a beat, the first one pushed. */
    sc_song_demo(&s);
    s.tempo_bpm = 97.3f;
    s.chord_count = 16;
    for (int i = 0; i < 16; ++i) {
        s.chords[i] = s.chords[i % 4];
        s.chords[i].length_16ths = 4;
    }
    s.chords[0].push = SC_PUSH_8TH;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s.seats[i].muted = i != SC_SEAT_CHORDS;
    s.seats[SC_SEAT_CHORDS].patch.character = SC_CHAR_CLEAN;
    s.seats[SC_SEAT_CHORDS].feel.length_pct = 30;
    s.seats[SC_SEAT_CHORDS].feel.loose_ms = 12;
    sc_song_compile(&s);
    sc_print_chops(&p, 16);
    CHECK(sc_print_plan_make(&s, &p, 44100u, &q) && q.regions_equal);
    take_buf b = file_print(44100u, &s, &p);
    const size_t R = (size_t)q.region_frames;
    CHECK(b.n == 16 * R);
    for (size_t k = 0; k < 16 && b.n == 16 * R; ++k) {
        const size_t from = k ? k * R - R / 4 : 0, at = first_sound(b.x, from, b.n);
        CHECK_MSG(at >= k * R && at <= k * R + 44100u * 13 / 1000, "region %zu opens at %zu, line %zu", k,
                  at, k * R);
    }
    free(b.x);

    /* Rule 6: a pushed first chord sounds from frame 0, on a band pattern that follows pushes. */
    band(&s, "soul", 90.0f, SC_ENGINE_CHIP, 0);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s.seats[i].muted = s.seats[i].role != SC_SEAT_BASS;
    sc_song pushed = s;
    pushed.chords[0].push = SC_PUSH_8TH;
    take_buf x = file_print(44100u, &s, &p), y = file_print(44100u, &pushed, &p);
    CHECK(first_diff(x.x, y.x, x.n) == (size_t)-1);
    CHECK(first_sound(x.x, 0, x.n) < 44100u / 50);
    p.regions = 0; /* every other print keeps the push */
    take_buf z = file_print(44100u, &pushed, &p);
    CHECK(first_diff(x.x, z.x, x.n) != (size_t)-1);
    free(x.x); free(y.x); free(z.x);
}

static void check_session(void)
{
    sc_song s;
    sc_print p;
    sc_print_plan q;
    band(&s, "funk", 97.0f, SC_ENGINE_FM, 1);
    sc_print_default(&p);
    CHECK(sc_print_plan_make(&s, &p, 44100u, &q));
    const size_t L = (size_t)q.loop_frames;
    test_engine t = te_make(44100u, 256u);
    take_buf b = { NULL, 0, 0 };
    CHECK(sc_print_session(t.e, &s, &p, 1, 4, collect, &b) == 4 * L);
    te_free(&t);
    for (uint32_t k = 0; k < 4 && b.n == 4 * L; ++k) {
        sc_song one = s;
        sc_song_set_take(&one, 1 + k);
        p.loops = 2;
        take_buf x = file_print(44100u, &one, &p);
        CHECK(first_diff(x.x, b.x + 2 * L * k, L) == (size_t)-1);
        CHECK(first_diff(x.x + 2 * L, b.x + 2 * L * k, L) == (size_t)-1); /* loops by itself */
        if (k)
            CHECK(first_diff(b.x, b.x + 2 * L * k, L) != (size_t)-1);
        free(x.x);
    }
    free(b.x);
}

/* ---- One-shots -------------------------------------------------------------------------- */

static void check_shots(uint8_t engine)
{
    sc_song s;
    band(&s, "soul", 97.3f, engine, 0);
    for (uint8_t kind = 0; kind < SC_SHOTS_COUNT; ++kind) {
        sc_shots_plan q;
        CHECK(sc_shots_plan_make(&s, kind, 44100u, &q));
        CHECK(q.slices == (kind == SC_SHOTS_DRUMS || kind == SC_SHOTS_LEAD_NOTES ? 16u
                           : kind == SC_SHOTS_CHORDS || kind == SC_SHOTS_EFFECTS || kind == SC_SHOTS_PERC ? 8u
                           : kind == SC_SHOTS_TIMED ? 4u : 32u) && q.frames == q.slices * q.slice_frames);
        const bool effects = kind == SC_SHOTS_EFFECTS || kind == SC_SHOTS_TIMED; /* the last two slices are spare */
        CHECK(q.hits == q.slices - (effects ? 2u : 0u));
        test_engine t = te_make(44100u, 256u);
        take_buf b = { NULL, 0, 0 };
        CHECK(sc_shots_render(t.e, &s, kind, collect, &b) == q.frames && b.n == q.frames);
        const size_t R = (size_t)q.slice_frames;
        for (size_t k = 0; k < q.slices; ++k) {
            const float *x = b.x + 2 * R * k;
            if (k >= q.hits) {
                CHECK(buf_peak(x, 2 * R) == 0.0f);
                continue;
            }
            CHECK_MSG(first_sound(x, 0, R) < 200, "kind %u slice %zu opens at %zu", kind, k, first_sound(x, 0, R));
            CHECK(x[2 * R - 1] == 0.0f);
            CHECK_MSG(buf_peak(x + 2 * (R - R / 50), 2 * (R / 50)) < 0.004f, "kind %u slice %zu still sounds", kind, k);
        }
        CHECK(fabsf(buf_peak_mono(b.x, b.n) - 0.6f) < 0.02f); /* about -4.4 dBFS */
        printf("shots: engine %u kind %u peak %.3f\n", engine, kind, (double)buf_peak(b.x, 2 * b.n));
        free(b.x);
        te_free(&t);
    }
    s.seats[sc_song_find_seat(&s, SC_SEAT_CHORDS)].enabled = 0;
    sc_shots_plan q;
    CHECK(sc_shots_plan_make(&s, SC_SHOTS_CHORDS, 44100u, &q) && q.slices == 0);
}

/* ---- Count-in, tail, commands ----------------------------------------------------------- */

static void check_count_in(float bpm)
{
    sc_song s;
    sc_print p;
    sc_print_plan q;
    band(&s, "rock", bpm, SC_ENGINE_CHIP, 0);
    sc_print_default(&p);
    p.count_in = 1;
    CHECK(sc_print_plan_make(&s, &p, 48000u, &q));
    take_buf f = file_print(48000u, &s, &p);
    test_engine t = te_make(48000u, 333u);
    te_post_song(&t, &s);
    post_print(&t, &p);
    const size_t D = (size_t)q.preroll_frames, beat = (size_t)q.loop_frames / 16;
    float *b = te_render(&t, D + f.n, 333);
    size_t at = 0;
    for (int k = 0; k < 4; ++k) { /* four clicks, a beat apart, from the start */
        const size_t c = first_sound(b, at, D);
        CHECK_MSG(c == (size_t)k * beat, "tempo %.0f click %d at %zu", (double)bpm, k, c);
        at = c + 1440;
        CHECK(first_sound(b, at, (size_t)(k + 1) * beat) == (size_t)-1);
    }
    CHECK(first_sound(b, at, D) == (size_t)-1);
    CHECK(D - at >= 48000u * SC_PRINT_GAP_MS / 1000);
    CHECK((D - 4 * beat) % (4 * beat) == 0);
    CHECK(first_diff(b + 2 * D, f.x, f.n) == (size_t)-1); /* nothing changes after the downbeat */
    free(b);
    free(f.x);
    te_free(&t);
}

static void check_ring(void)
{
    sc_song s;
    sc_print p;
    sc_print_plan q;
    band(&s, "jazz", 97.3f, SC_ENGINE_FM, 1);
    sc_print_default(&p);
    p.end = SC_PRINT_END_RING;
    CHECK(sc_print_plan_make(&s, &p, 44100u, &q) && q.tail_max > 0);
    take_buf r = file_print(44100u, &s, &p);
    CHECK(r.n > q.frames && r.n <= q.frames + q.tail_max);
    CHECK(fabsf(r.x[2 * r.n - 1]) < 0.001f);
    p.end = SC_PRINT_END_STOP;
    take_buf d = file_print(44100u, &s, &p);
    CHECK(first_diff(r.x, d.x, d.n) == (size_t)-1);
    p.end = SC_PRINT_END_RING;
    test_engine t = te_make(44100u, 333u); /* the tail is block-size independent too */
    te_post_song(&t, &s);
    post_print(&t, &p);
    const size_t D = (size_t)q.preroll_frames;
    float *l = te_render(&t, D + r.n + 5000, 333);
    CHECK(first_diff(l + 2 * D, r.x, r.n) == (size_t)-1);
    CHECK(first_sound(l, D + r.n, D + r.n + 5000) == (size_t)-1);
    free(l); free(r.x); free(d.x);
    te_free(&t);
}

static sc_stats stats_of(test_engine *t)
{
    sc_stats st;
    sc_engine_stats(t->e, &st);
    return st;
}

static void check_commands(void)
{
    sc_song a, b;
    sc_print p;
    band(&a, "soul", 120.0f, SC_ENGINE_CHIP, 1);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        a.seats[i].room = 0; /* it would want a longer pre-roll than the bar counted here */
    band(&b, "rock", 97.3f, SC_ENGINE_CHIP, 1);
    sc_print_default(&p);
    p.loops = 2;
    test_engine t = te_make(48000u, 512u);
    post_print(&t, &p); /* no song: nothing happens */
    free(te_render(&t, 512, 512));
    CHECK(stats_of(&t).print_phase == SC_PRINT_OFF);

    te_post_song(&t, &a);
    post_print(&t, &p);
    free(te_render(&t, 512, 512));
    sc_stats st = stats_of(&t);
    CHECK(st.print_phase == SC_PRINT_PREROLL && !st.playing && st.print_beats_to_go == 4);
    CHECK(st.peak[0] == 0.0f && st.print_loops == 2 && st.print_downbeat == 512 + 96000);
    free(te_render(&t, 96000 + 96000, 512)); /* a bar in */
    st = stats_of(&t);
    CHECK(st.print_phase == SC_PRINT_LOOP && st.playing && st.bar == 1 && st.print_loop == 0);
    CHECK(st.print_beats_to_go == 0 && st.print_frames_to_go == st.print_end - st.frames_rendered);
    CHECK(st.print_frames_to_go == 7u * 96000 - 512);
    const uint32_t serial = st.song_serial;

    /* A song sent during a print does not touch it. For notes see test_print_live. */
    te_post_song(&t, &b);
    float *x = te_render(&t, 7u * 96000 - 512, 512);
    take_buf f = file_print(48000u, &a, &p);
    CHECK(first_diff(x, f.x + 2 * (96000 + 512), 7u * 96000 - 512) == (size_t)-1);
    free(x);
    free(f.x);
    st = stats_of(&t);
    CHECK(st.print_phase == SC_PRINT_DONE && st.prints_done == 1 && !st.playing);
    CHECK(st.song_serial == serial + 1); /* adopted once the print is over */

    /* Afterwards the engine plays the new song at its own tempo as a fresh engine would. */
    te_post(&t, SC_CMD_PLAY);
    float *y = te_render(&t, 200000, 512);
    CHECK(stats_of(&t).print_phase == SC_PRINT_OFF && stats_of(&t).playing);
    test_engine u = te_make(48000u, 512u);
    te_post_song(&u, &b);
    te_post(&u, SC_CMD_PLAY);
    float *z = te_render(&u, 200000, 512);
    CHECK(first_diff(y, z, 200000) == (size_t)-1);
    free(y);
    free(z);
    te_free(&u);

    /* Stop cancels, at once and to true silence; play cancels and plays; a new print during a
     * print starts over. */
    post_print(&t, &p);
    free(te_render(&t, 200000, 512));
    CHECK(stats_of(&t).print_phase == SC_PRINT_LOOP);
    post_print(&t, &p);
    free(te_render(&t, 1024, 512));
    st = stats_of(&t);
    CHECK(st.print_phase == SC_PRINT_PREROLL && st.prints_done == 1);
    free(te_render(&t, 200000, 512));
    CHECK(stats_of(&t).print_phase == SC_PRINT_LOOP);
    te_post(&t, SC_CMD_STOP);
    y = te_render(&t, 4096, 512);
    CHECK(first_sound(y, 0, 4096) == (size_t)-1);
    free(y);
    st = stats_of(&t);
    CHECK(st.print_phase == SC_PRINT_OFF && st.prints_done == 1);
    te_post(&t, SC_CMD_PLAY);
    free(te_render(&t, 20000, 512));
    post_print(&t, &p);
    free(te_render(&t, 100, 100)); /* inside the 5 ms fade */
    te_post(&t, SC_CMD_PLAY);
    y = te_render(&t, 60000, 512);
    CHECK(stats_of(&t).playing && stats_of(&t).print_phase == SC_PRINT_OFF);
    CHECK(buf_peak(y, 120000) > 0.02f);
    free(y);
    te_free(&t);
}

/* The interface hears of what is printed only: no notes during the pre-roll, none from the
 * drummer left out, and one start and one stop on the exact frames. */
static void check_events(void)
{
    sc_song s;
    sc_print p;
    sc_print_plan q;
    band(&s, "funk", 100.0f, SC_ENGINE_CHIP, 0);
    sc_print_default(&p);
    CHECK(sc_print_plan_make(&s, &p, 48000u, &q));
    void *mem = malloc(sc_ui_ring_size());
    sc_ui_ring *r = mem ? sc_ui_ring_init(mem, sc_ui_ring_size()) : NULL;
    if (!r) exit(2);
    test_engine t = te_make(48000u, 256u);
    sc_engine_set_ui_ring(t.e, r);
    te_post_song(&t, &s);
    post_print(&t, &p);
    const int64_t D = (int64_t)q.preroll_frames, E = D + (int64_t)q.frames;
    int notes = 0, starts = 0, stops = 0, beats = 0;
    for (int64_t at = 0; at < E + 1000; at += 256) {
        free(te_render(&t, 256, 256));
        sc_ui_event ev;
        while (sc_ui_ring_pop(r, &ev)) {
            if (ev.type == SC_UI_TRANSPORT) {
                CHECK(ev.frame == (ev.pitch ? D : E));
                starts += ev.pitch;
                stops += !ev.pitch;
            } else if (ev.type == SC_UI_NOTE_ON) {
                CHECK(ev.frame >= D && ev.frame < E && s.seats[ev.seat].role != SC_SEAT_DRUMS);
                ++notes;
            } else if (ev.type == SC_UI_BEAT) {
                CHECK(ev.frame >= D && ev.frame < E);
                ++beats;
            }
        }
    }
    CHECK(starts == 1 && stops == 1 && notes > 16 && beats == 16);
    CHECK(sc_ui_ring_dropped(r) == 0);
    te_free(&t);
    free(mem);
}

/* ---- Names ------------------------------------------------------------------------------ */

static void check_names(void)
{
    char out[SC_PRINT_NAME_MAX], seat[8];
    sc_print_name n;
    memset(&n, 0, sizeof n);
    n.style = "soul";
    n.tempo_bpm = 90.0f;
    n.key_mode = SC_MODE_MINOR;
    n.bars = 4;
    n.take = -1;
    CHECK(sc_print_name_make(out, &n) == 17 && !strcmp(out, "soul_90_Cmin_4bar"));
    n.slices = 16;
    n.seat = "bass";
    n.take = 3;
    sc_print_name_make(out, &n);
    CHECK_MSG(!strcmp(out, "soul_90_Cmin_4b_16sl_bass_t3"), "%s", out);
    for (int i = -1; i < sc_style_count(); ++i)
        for (int k = 0; k < 12; ++k)
            for (int full = 0; full < 2; ++full) {
                n.style = sc_style_id(i);
                n.tempo_bpm = full ? 399.7f : 60.0f;
                n.key_root = (uint8_t)k;
                n.bars = full ? 32 : 1;
                n.slices = full ? 16 : 0;
                n.seat = full ? "sect2" : NULL;
                n.take = full ? 99 : -1;
                const int len = sc_print_name_make(out, &n);
                CHECK_MSG(len == (int)strlen(out) && len <= SC_PRINT_NAME_LEN && out[0] != '_', "%s", out);
                for (int c = 0; c < len; ++c)
                    CHECK((out[c] >= 'a' && out[c] <= 'z') || (out[c] >= 'A' && out[c] <= 'Z') ||
                          (out[c] >= '0' && out[c] <= '9') || out[c] == '_' || out[c] == '-');
            }
    sc_song s;
    sc_song_demo(&s);
    s.seats[4].enabled = s.seats[5].enabled = 1;
    sc_print_seat_name(seat, &s, 5);
    CHECK_MSG(!strcmp(seat, "sect2"), "%s", seat);
    sc_print_seat_name(seat, &s, SC_SEAT_BASS);
    CHECK(!strcmp(seat, "bass"));
}

int main(void)
{
    printf("plan %zu bytes, command %zu, stats %zu\n", sizeof(sc_band_plan), sizeof(sc_cmd),
           sizeof(sc_stats));
    check_plan();
    check_bars(120.0f, 48000u, false);
    check_bars(97.3f, 44100u, false);
    check_bars(97.3f, 48000u, true);
    check_bars(133.0f, 44100u, true);
    check_bars(71.0f, 32000u, false);

    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        sc_song s;
        sc_song_demo(&s);
        sc_song_set_engine(&s, engine);
        check_loops(&s, 44100u, SC_PRINT_START_WRAP, "demo");
        check_loops(&s, 48000u, SC_PRINT_START_CLEAN, "demo clean");
        band(&s, "soul", 90.0f, engine, 1);
        check_loops(&s, 44100u, SC_PRINT_START_WRAP, "soul");
        band(&s, "latin", 133.0f, engine, 1);
        s.chords[0].push = SC_PUSH_8TH; /* held across the loop point */
        sc_song_set_take(&s, 5);
        check_loops(&s, 48000u, SC_PRINT_START_WRAP, "latin, pushed");
        band(&s, "city-pop", 97.3f, engine, 1);
        s.chords[1].length_16ths = 12;
        s.chords[3].length_16ths = 6; /* the loop does not end on a beat */
        check_loops(&s, 44100u, SC_PRINT_START_WRAP, "city-pop, odd length");
        check_shots(engine);
        check_stems(engine, 1.0f);
    }
    check_stems(SC_ENGINE_CHIP, 4.0f);
    check_is_playback();
    check_drums();
    check_chops();
    check_session();
    check_count_in(90.0f);
    check_count_in(300.0f);
    check_ring();
    check_commands();
    check_events();
    check_names();
    return test_finish("test_print");
}
