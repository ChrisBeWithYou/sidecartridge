/* The shared echo: dry stays untouched, repeats on their frames, fading and darker, equal loop
 * passes, no dependence on block size, tempo and engine changes, mutes, stop and prints. */
#include "test_util.h"
#include "sc_internal.h"

#define RATE 48000u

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
#define SAME(a, b, n) (first_diff((a), (b), (n)) == (size_t)-1)

static double energy(const float *b, size_t from, size_t to)
{
    double e = 0.0;
    for (size_t i = from; i < to; ++i)
        e += (double)b[2 * i] * (double)b[2 * i];
    return e;
}

static int style_id(const char *id)
{
    for (int i = 0; i < sc_style_count(); ++i)
        if (!strcmp(id, sc_style_id(i))) return i;
    return -1;
}

static void set_echo(sc_song *s, uint8_t echo)
{
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s->seats[i].echo =
            s->seats[i].role == SC_SEAT_BASS || s->seats[i].role == SC_SEAT_DRUMS ? 0 : echo;
}

static void band(sc_song *s, const char *style, float bpm, uint8_t engine, uint8_t echo)
{
    sc_song_demo(s);
    CHECK(sc_song_apply_style(s, style_id(style), 0, 1, false));
    s->seats[SC_SEAT_ARP].enabled = 0;
    s->tempo_bpm = bpm;
    sc_song_set_engine(s, engine);
    set_echo(s, echo);
}

static float *play(const sc_song *s, uint32_t rate, size_t frames, uint32_t block)
{
    test_engine t = te_make(rate, 1024u);
    te_post_song(&t, s);
    te_post(&t, SC_CMD_PLAY);
    float *b = te_render(&t, frames, block);
    te_free(&t);
    return b;
}

/* ---- Dry --------------------------------------------------------------------------- */

static void check_dry(void)
{
    sc_song s, z;
    sc_song_demo(&s);
    memset(&z, 0, sizeof z);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        CHECK(s.seats[i].echo == 0 && z.seats[i].echo == 0);
    /* No style sends bass or drums. */
    for (int k = 0; k < sc_style_count(); ++k) {
        CHECK(sc_song_apply_style(&s, k, 0, 1, false));
        for (int i = 0; i < SC_MAX_SEATS; ++i) {
            CHECK(s.seats[i].echo <= 100);
            if (s.seats[i].role == SC_SEAT_BASS || s.seats[i].role == SC_SEAT_DRUMS)
                CHECK(s.seats[i].echo == 0);
        }
    }

    /* Without sends the lines are never touched, and a send on a seat that cannot be heard
     * is no send. */
    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        band(&s, "soul", 97.3f, engine, 0);
        const size_t n = 3 * RATE;
        test_engine t = te_make(RATE, 512u);
        te_post_song(&t, &s);
        te_post(&t, SC_CMD_PLAY);
        float *dry = te_render(&t, n, 512);
        CHECK(!sc__echo_ringing(&t.e->echo) && t.e->echo.bank[0].len == 0 &&
              t.e->echo.bank[1].len == 0);
        te_free(&t);
        z = s;
        z.seats[SC_SEAT_LEAD].echo = 100;
        z.seats[SC_SEAT_ARP].echo = 100;
        float *other = play(&z, RATE, n, 512);
        CHECK(SAME(dry, other, n));
        /* With echo the first repeat is the first thing that differs. */
        set_echo(&z, 60);
        free(other);
        other = play(&z, RATE, n, 512);
        sc_echo_cfg c;
        CHECK(sc__echo_config(&z, 0xFFu, RATE, &c));
        const size_t at = first_diff(dry, other, n);
        CHECK_MSG(at != (size_t)-1 && at + SC_ECHO_MAX_HALF >= (size_t)c.delay,
                  "engine %u: differs at %zu, delay %d", engine, at, c.delay);
        free(dry);
        free(other);
    }
}

/* The bass stays dry: alone it sounds the same in a band with echo and in one without. */
static void check_bass(void)
{
    sc_song s, d;
    band(&s, "reggae", 90.0f, SC_ENGINE_CHIP, 50);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s.seats[i].muted = s.seats[i].role != SC_SEAT_BASS;
    d = s;
    set_echo(&d, 0);
    float *a = play(&s, RATE, 4 * RATE, 512), *b = play(&d, RATE, 4 * RATE, 512);
    CHECK(SAME(a, b, 4 * RATE) && buf_peak(a, 8 * RATE) > 0.01f);
    free(a);
    free(b);
    /* And its stem out of the full band has no repeat of anyone in it. */
    band(&s, "reggae", 90.0f, SC_ENGINE_CHIP, 50);
    d = s;
    set_echo(&d, 0);
    sc_print p;
    sc_print_default(&p);
    p.stem = 1u << SC_SEAT_BASS;
    take_buf x = file_print(RATE, &s, &p), y = file_print(RATE, &d, &p);
    CHECK(x.n == y.n && SAME(x.x, y.x, x.n) && buf_peak(x.x, 2 * x.n) > 0.01f);
    free(x.x);
    free(y.x);
}

/* ---- The repeats --------------------------------------------------------------------- */

/* Share of the energy in the difference between neighbouring samples: higher = brighter. */
static double brightness(const float *b, size_t from, size_t to)
{
    double d = 0.0;
    for (size_t i = from + 1; i < to; ++i) {
        const double x = (double)b[2 * i] - (double)b[2 * i - 2];
        d += x * x;
    }
    return d / energy(b, from, to);
}

/* One short live note, wet less dry: only the repeats are left. */
static void check_repeats(uint8_t engine, uint32_t rate, float bpm, uint8_t swing)
{
    sc_song s;
    sc_song_demo(&s);
    sc_song_set_engine(&s, engine);
    s.tempo_bpm = bpm;
    s.swing_pct = swing;
    const uint8_t seat = SC_SEAT_CHORDS;
    s.seats[seat].patch.character = SC_CHAR_CLEAN;
    s.seats[seat].patch.macros[SC_MACRO_SHAPE] = 0.9f;
    s.seats[seat].echo = 100;
    sc_echo_cfg c;
    CHECK(sc__echo_config(&s, 0xFFu, rate, &c));
    CHECK(c.engine == engine && c.repeats >= 3);

    /* the division, halved while a slow song would make the echo too long */
    int64_t ticks = swing >= 54 ? 960 : 720;
    int halved = 0;
    while (sc__tick_frames(&s, rate, ticks) != c.delay && halved < 5)
        ticks /= 2, ++halved;
    CHECK_MSG(halved == 0 || (halved < 5 && bpm <= 60.0f), "bpm %.1f halved %d", (double)bpm, halved);
    CHECK((int64_t)c.repeats * c.delay <= (int64_t)SC_ECHO_SPAN_S * rate);
    CHECK((int64_t)c.repeats * c.delay <= sc__tick_frames(&s, rate, 3840) + c.repeats);

    const size_t D = (size_t)c.delay, span = (size_t)sc__echo_span(&c), n = span + 2 * rate;
    float *b[2];
    for (int k = 0; k < 2; ++k) {
        test_engine t = te_make(rate, 1024u);
        s.seats[seat].echo = k ? 100 : 0;
        te_post_song(&t, &s);
        te_post_note(&t, SC_CMD_NOTE_ON, seat, 72, 60000);
        float *head = te_render(&t, 480, 480);
        te_post_note(&t, SC_CMD_NOTE_OFF, seat, 72, 0);
        float *tail = te_render(&t, n - 480, 512);
        b[k] = malloc(sizeof(float) * 2u * n);
        if (!b[k]) exit(2);
        memcpy(b[k], head, sizeof(float) * 960u);
        memcpy(b[k] + 960, tail, sizeof(float) * 2u * (n - 480));
        free(head);
        free(tail);
        te_free(&t);
    }
    /* Each repeat begins on its multiple of the delay, give or take the low-pass. */
    float *w = b[1];
    size_t dry_from = 0;
    while (dry_from < n && b[0][2 * dry_from] == 0.0f) ++dry_from;
    for (size_t i = 0; i < 2 * n; ++i)
        w[i] -= b[0][i];
    size_t wet_from = 0;
    while (wet_from < n && w[2 * wet_from] == 0.0f) ++wet_from;
    CHECK_MSG(wet_from + SC_ECHO_MAX_HALF >= dry_from + D && wet_from <= dry_from + D + 2,
              "engine %u: first repeat at %zu, note at %zu, delay %zu", engine, wet_from, dry_from, D);

    /* and lasts as long as the note does, so windows of a quarter of the delay compare. At the
     * fastest tempo the note is longer than the delay and the repeats overlap. */
    const bool apart = bpm < 300.0f;
    const size_t win = D / 4;
    double before = energy(b[0], 0, win), bright = brightness(b[0], 0, win);
    CHECK(before > 0.0);
    printf("echo: engine %u, %.0f BPM, delay %zu, %u repeats:", engine, (double)bpm, D, c.repeats);
    for (size_t k = 1; k <= c.repeats; ++k) {
        const double e = energy(w, k * D, k * D + win), br = brightness(w, k * D, k * D + win);
        printf(" %.1f dB/%.4f", 10.0 * log10(e / before), br / bright);
        const double limit = (double)(k == 1 ? c.level : c.feedback);
        CHECK_MSG(!apart || (e > 0.0 && e <= before * limit * limit * 1.02), "engine %u repeat %zu: %g after %g",
                  engine, k, e, before);
        CHECK_MSG(!apart || br < bright, "engine %u repeat %zu is no darker: %g after %g", engine, k, br, bright);
        before = e;
        bright = br;
    }
    printf("\n");
    CHECK(energy(w, span + rate, n) == 0.0); /* then nothing at all */
    free(b[0]);
    free(b[1]);
}

/* ---- Loops, blocks, changes ------------------------------------------------------------ */

static void check_loop(const sc_song *s, uint32_t rate, const char *what)
{
    static const uint32_t blocks[] = { 1u, 64u, 333u, 1024u };
    const size_t L = (size_t)sc_song_loop_frames(s, rate);
    sc_echo_cfg c;
    CHECK(sc__echo_config(s, 0xFFu, rate, &c));
    float *b = play(s, rate, 4 * L, 256);
    CHECK_MSG(SAME(b + 4 * L, b + 6 * L, L), "%s: pass 3 and 4 differ at %zu", what,
              first_diff(b + 4 * L, b + 6 * L, L));
    if ((size_t)sc__echo_span(&c) < L)
        CHECK_MSG(SAME(b + 2 * L, b + 4 * L, L), "%s: pass 2 and 3 differ at %zu", what,
                  first_diff(b + 2 * L, b + 4 * L, L));
    CHECK(!SAME(b, b + 2 * L, L)); /* the first pass has no tail before it */
    CHECK(buf_finite(b, 8 * L));
    for (int i = 0; i < 4; ++i) {
        float *x = play(s, rate, 2 * L, blocks[i]);
        CHECK_MSG(SAME(b, x, 2 * L), "%s: block %u differs at %zu", what, blocks[i],
                  first_diff(b, x, 2 * L));
        free(x);
    }
    free(b);
}

/* Renders to `frames`, posting songs on the way, in blocks that end on the posts. */
static float *play_changes(const sc_song *const *song, const size_t *at, int songs, size_t frames,
                           uint32_t block, test_engine *t)
{
    float *out = malloc(sizeof(float) * 2u * frames);
    if (!out) exit(2);
    te_post_song(t, song[0]);
    te_post(t, SC_CMD_PLAY);
    size_t done = 0;
    for (int k = 1; k <= songs; ++k) {
        const size_t to = k < songs ? at[k] : frames;
        float *x = te_render(t, to - done, block);
        memcpy(out + 2 * done, x, sizeof(float) * 2u * (to - done));
        free(x);
        done = to;
        if (k < songs) te_post_song(t, song[k]);
    }
    return out;
}

static void check_changes(void)
{
    /* Four tempo and engine changes on consecutive bar lines, the fastest there can be: both
     * banks are busy, so the fade and the wait are used too. */
    sc_song s[5];
    band(&s[0], "synthwave", 120.0f, SC_ENGINE_WAVE, 60);
    band(&s[1], "synthwave", 133.0f, SC_ENGINE_WAVE, 60);
    band(&s[2], "synthwave", 150.0f, SC_ENGINE_FM, 60);
    band(&s[3], "synthwave", 117.0f, SC_ENGINE_CHIP, 60);
    band(&s[4], "synthwave", 117.0f, SC_ENGINE_CHIP, 0); /* and dry at the end */
    const sc_song *const songs[] = { &s[0], &s[1], &s[2], &s[3], &s[4] };
    const size_t at[] = { 0, 20000, 120000, 210000, 290000 }, n = 14 * RATE;
    test_engine t = te_make(RATE, 1024u);
    float *a = play_changes(songs, at, 5, n, 256, &t);
    CHECK(!sc__echo_ringing(&t.e->echo)); /* rung out, though the band plays on */
    te_free(&t);
    static const uint32_t blocks[] = { 1u, 77u, 1000u };
    for (int i = 0; i < 3; ++i) {
        t = te_make(RATE, 1024u);
        float *b = play_changes(songs, at, 5, n, blocks[i], &t);
        CHECK_MSG(SAME(a, b, n), "changes: block %u differs at %zu", blocks[i], first_diff(a, b, n));
        free(b);
        te_free(&t);
    }
    free(a);

    /* No click: a held sine-like tone rings in the echo while the tempo changes. The band is
     * silent, so the steps between samples are those of the repeats. */
    sc_song h[3];
    for (int k = 0; k < 3; ++k) {
        sc_song_demo(&h[k]);
        sc_song_set_engine(&h[k], SC_ENGINE_FM);
        h[k].tempo_bpm = k == 0 ? 120.0f : k == 1 ? 126.0f : 131.0f;
        for (int i = 0; i < SC_MAX_SEATS; ++i)
            h[k].seats[i].level = 0.0f;
        h[k].seats[SC_SEAT_SECTION].enabled = 1;
        h[k].seats[SC_SEAT_SECTION].muted = 0;
        h[k].seats[SC_SEAT_SECTION].level = 0.0f;
        h[k].seats[SC_SEAT_LEAD].muted = 0;
        h[k].seats[SC_SEAT_LEAD].level = 0.3f;
        h[k].seats[SC_SEAT_LEAD].echo = 100;
    }
    float step[2];
    for (int change = 0; change < 2; ++change) {
        t = te_make(RATE, 512u);
        te_post_song(&t, &h[0]);
        te_post(&t, SC_CMD_PLAY);
        te_post_note(&t, SC_CMD_NOTE_ON, SC_SEAT_LEAD, 57, 60000);
        free(te_render(&t, 90000, 512));
        te_post_song(&t, change ? &h[1] : &h[0]);
        float *x = te_render(&t, 90000, 512); /* over the bar line at 96000 */
        te_post_song(&t, change ? &h[2] : &h[0]);
        float *y = te_render(&t, 200000, 512); /* and the next, with both banks ringing */
        step[change] = 0.0f;
        for (size_t i = 1; i < 90000; ++i)
            step[change] = fmaxf(step[change], fabsf(x[2 * i] - x[2 * i - 2]));
        for (size_t i = 1; i < 200000; ++i)
            step[change] = fmaxf(step[change], fabsf(y[2 * i] - y[2 * i - 2]));
        free(x);
        free(y);
        te_free(&t);
    }
    printf("largest step: held tone %.4f, with two tempo changes %.4f\n", (double)step[0],
           (double)step[1]);
    CHECK(step[0] > 0.0f && step[1] < 1.35f * step[0]);
}

/* A muted seat stops feeding the echo and its repeats ring out, and so they do after stop:
 * something is left at first, and nothing soon enough. */
static void check_mute_and_stop(void)
{
    for (int stop = 0; stop < 2; ++stop) {
        sc_song s;
        band(&s, "reggae", 120.0f, SC_ENGINE_CHIP, 60);
        for (int i = 0; i < SC_MAX_SEATS; ++i)
            s.seats[i].muted = i != SC_SEAT_CHORDS;
        s.seats[SC_SEAT_CHORDS].patch.character = SC_CHAR_CLEAN;
        sc_echo_cfg c;
        CHECK(sc__echo_config(&s, 0xFFu, RATE, &c));
        float *b[2];
        const size_t n = 6 * RATE;
        for (int k = 0; k < 2; ++k) {
            set_echo(&s, k ? 60 : 0);
            test_engine t = te_make(RATE, 512u);
            te_post_song(&t, &s);
            te_post(&t, SC_CMD_PLAY);
            free(te_render(&t, 3 * RATE, 512));
            if (stop) {
                te_post(&t, SC_CMD_STOP);
            } else {
                sc_cmd m;
                memset(&m, 0, sizeof m);
                m.type = SC_CMD_SEAT_MUTE;
                m.u.mute.seat = SC_SEAT_CHORDS;
                m.u.mute.on = 1;
                CHECK(sc_engine_post(t.e, &m));
            }
            b[k] = te_render(&t, n, 512);
            if (k) CHECK(!sc__echo_ringing(&t.e->echo));
            te_free(&t);
        }
        const size_t gone = 2 * RATE; /* the voice's own release, generously */
        CHECK(energy(b[1], RATE / 5, (size_t)c.delay) > 10.0 * energy(b[0], RATE / 5, (size_t)c.delay));
        CHECK(energy(b[1], gone + (size_t)sc__echo_span(&c), n) == 0.0);
        free(b[0]);
        free(b[1]);
    }
}

/* ---- Prints ------------------------------------------------------------------------------ */

static void check_print(const sc_song *s, uint32_t rate, uint8_t start, const char *what)
{
    sc_print p;
    sc_print_plan q;
    sc_print_default(&p);
    p.loops = 3;
    p.start = start;
    p.drums = SC_PRINT_DRUMS_ON;
    CHECK(sc_print_plan_make(s, &p, rate, &q));
    const size_t L = (size_t)q.loop_frames, D = (size_t)q.preroll_frames;
    take_buf b = file_print(rate, s, &p);
    CHECK(b.n == 3 * L);
    if (start == SC_PRINT_START_WRAP)
        CHECK_MSG(SAME(b.x, b.x + 2 * L, L), "%s: loop 1 != 2 at %zu", what,
                  first_diff(b.x, b.x + 2 * L, L));
    else
        CHECK(!SAME(b.x, b.x + 2 * L, L));
    CHECK_MSG(SAME(b.x + 2 * L, b.x + 4 * L, L), "%s: loop 2 != 3", what);

    static const uint32_t blocks[] = { 64u, 256u, 333u };
    for (int i = 0; i < 3; ++i) { /* live, after something else with an echo of its own */
        test_engine t = te_make(rate, 512u);
        sc_song other;
        band(&other, "reggae", 101.0f, SC_ENGINE_WAVE, 100);
        te_post_song(&t, &other);
        te_post(&t, SC_CMD_PLAY);
        free(te_render(&t, 60000, blocks[i]));
        te_post_song(&t, s);
        post_print(&t, &p);
        const size_t fade = rate / 200;
        float *l = te_render(&t, fade + D + b.n + 1000, blocks[i]);
        CHECK(energy(l, fade, fade + D) == 0.0);
        CHECK_MSG(SAME(l + 2 * (fade + D), b.x, b.n), "%s block %u: live differs at %zu of %zu", what,
                  blocks[i], first_diff(l + 2 * (fade + D), b.x, b.n), b.n);
        CHECK(energy(l, fade + D + b.n, fade + D + b.n + 1000) == 0.0);
        free(l);
        te_free(&t);
    }
    free(b.x);
}

static void check_print_rules(void)
{
    sc_song s, dry;
    sc_print p;
    sc_print_plan q;
    band(&s, "reggae", 90.0f, SC_ENGINE_FM, 60);
    dry = s;
    set_echo(&dry, 0);
    const uint64_t bar = 128000u;

    /* The pre-roll covers the echo when there is one to cover, and only then. */
    sc_print_default(&p);
    CHECK(sc_print_plan_make(&dry, &p, RATE, &q) && q.preroll_frames == bar);
    CHECK(sc_print_plan_make(&s, &p, RATE, &q) && q.preroll_frames == 2 * bar);
    p.preroll_bars = 3;
    CHECK(sc_print_plan_make(&s, &p, RATE, &q) && q.preroll_frames == 3 * bar);
    p.preroll_bars = 0;
    p.preroll_ms = 0;
    CHECK(sc_print_plan_make(&s, &p, RATE, &q) && q.preroll_frames == 0);
    sc_print_chops(&p, 16);
    CHECK(sc_print_plan_make(&s, &p, RATE, &q) && q.preroll_frames == bar);
    /* A clean start has an empty line: dry until the first repeat. */
    sc_echo_cfg c;
    CHECK(sc__echo_config(&s, 0xFFu, RATE, &c));
    take_buf x = file_print(RATE, &s, &p), y = file_print(RATE, &dry, &p);
    CHECK(x.n == y.n && first_diff(x.x, y.x, x.n) + SC_ECHO_MAX_HALF >= (size_t)c.delay &&
          !SAME(x.x, y.x, x.n));
    free(x.x);
    free(y.x);

    /* A dead stop cuts the echo, a ringing end lets it finish. */
    sc_print_default(&p);
    p.end = SC_PRINT_END_RING;
    x = file_print(RATE, &s, &p);
    y = file_print(RATE, &dry, &p);
    CHECK(sc_print_plan_make(&s, &p, RATE, &q));
    CHECK(x.n > y.n && x.n <= q.frames + q.tail_max && fabsf(x.x[2 * x.n - 1]) < 0.0001f);
    test_engine t = te_make(RATE, 333u);
    te_post_song(&t, &s);
    post_print(&t, &p);
    const size_t D = (size_t)q.preroll_frames;
    float *l = te_render(&t, D + x.n + 5000, 333);
    CHECK(SAME(l + 2 * D, x.x, x.n) && energy(l, D + x.n, D + x.n + 5000) == 0.0);
    free(l);

    /* A print asked for when only repeats still sound fades them first. */
    te_post(&t, SC_CMD_PLAY);
    free(te_render(&t, 60000, 333));
    te_post(&t, SC_CMD_STOP);
    int waited = 0;
    while (sc_voice_count_active(&t.e->pool) && waited++ < 400)
        free(te_render(&t, 256, 256));
    CHECK(sc__echo_ringing(&t.e->echo));
    post_print(&t, &p);
    l = te_render(&t, 1, 1);
    CHECK(t.e->print.fading);
    free(l);
    te_free(&t);
    free(x.x);
    free(y.x);

    /* One-shots of chords repeat too, in slices as much longer in whole beats; the drums have no echo. */
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s.seats[i].room = dry.seats[i].room = 0;
    for (uint8_t kind = 0; kind < SC_SHOTS_COUNT; ++kind) {
        sc_shots_plan u, v;
        take_buf a = { NULL, 0, 0 }, b = { NULL, 0, 0 };
        CHECK(sc_shots_plan_make(&s, kind, 44100u, &u));
        CHECK(sc_shots_plan_make(&dry, kind, 44100u, &v));
        t = te_make(44100u, 256u);
        CHECK(sc_shots_render(t.e, &s, kind, collect, &a) == u.frames);
        CHECK(sc_shots_render(t.e, &dry, kind, collect, &b) == v.frames);
        if (kind == SC_SHOTS_DRUMS || kind == SC_SHOTS_PERC) {
            CHECK(a.n == b.n && SAME(a.x, b.x, a.n));
        } else {
            const size_t R = (size_t)u.slice_frames, H = (size_t)u.hit_frames, beat = H / 4;
            sc_echo_cfg cfg;
            CHECK(sc__echo_config(&s, 1u << sc_song_find_seat(&s, SC_SEAT_CHORDS), 44100u, &cfg));
            CHECK(u.slices == v.slices && H == v.slice_frames && (int64_t)R >= (int64_t)H + sc__echo_span(&cfg) &&
                  R <= H + (size_t)sc__echo_span(&cfg) + beat + 4 && (kind == SC_SHOTS_EFFECTS || (R - H) % beat <= 4));
            for (size_t k = 0; k < u.hits; ++k) {
                const size_t at = k < u.hits / 2 ? k : u.slices / 2 + k - u.hits / 2;
                const float *hit = a.x + 2 * R * at;
                CHECK(buf_peak(hit + 2 * H, beat) > 0.001f || at >= u.slices / 2);
                CHECK_MSG(buf_peak(hit + 2 * (R - 882), 2 * 882) < 0.0006f, "slice %zu still sounds", at);
            }
        }
        free(a.x);
        free(b.x);
        te_free(&t);
    }
}

/* Every stem carries its own repeats, so the stems still add up to the mix. */
static void check_stems(uint8_t engine, float gain)
{
    sc_song s;
    sc_print p;
    sc_print_plan q;
    band(&s, "city-pop", 104.0f, engine, 70);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s.seats[i].level *= gain;
    sc_print_default(&p);
    CHECK(sc_print_plan_make(&s, &p, 44100u, &q));
    take_buf mix = file_print(44100u, &s, &p);
    float *sum = calloc(mix.n * 2, sizeof(float));
    if (!sum) exit(2);
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        if (!((q.seats >> i) & 1u))
            continue;
        p.stem = (uint8_t)(1u << i);
        take_buf b = file_print(44100u, &s, &p);
        CHECK(b.n == mix.n);
        for (size_t k = 0; k < 2 * mix.n; ++k)
            sum[k] += b.x[k];
        free(b.x);
    }
    float worst = 0.0f;
    for (size_t k = 0; k < 2 * mix.n; ++k)
        worst = fmaxf(worst, fabsf(sum[k] - mix.x[k]));
    printf("stems with echo: engine %u, gain %.0f, mix peak %.3f, worst error %.2g\n", engine,
           (double)gain, (double)buf_peak(mix.x, 2 * mix.n), (double)worst);
    CHECK_MSG(worst < 1.0e-6f, "stems miss the mix by %g", (double)worst);
    free(sum);
    free(mix.x);
}

int main(void)
{
    const sc_config cfg = { RATE, 512u };
    printf("engine %zu bytes, echo lines %zu, echo state %zu\n", sc_engine_size(&cfg),
           sc__echo_floats(RATE) * sizeof(float), sizeof(sc_echo));
    check_dry();
    check_bass();
    static const float tempo[] = { 20.0f, 44.0f, 57.0f, 97.3f, 174.0f, 400.0f };
    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        sc_song s;
        for (int i = 0; i < 6; ++i)
            check_repeats(engine, i & 1 ? 44100u : 48000u, tempo[i], 50);
        check_repeats(engine, 32000u, 90.0f, 60);
        sc_song_demo(&s);
        sc_song_set_engine(&s, engine);
        set_echo(&s, 60);
        check_loop(&s, 48000u, "demo");
        band(&s, "reggae", 97.3f, engine, 100);
        check_loop(&s, 44100u, "reggae");
        s.chord_count = 1; /* one bar, hardly longer than the echo */
        sc_song_compile(&s);
        check_loop(&s, 48000u, "reggae, one bar");
        check_print(&s, 44100u, SC_PRINT_START_WRAP, "reggae, one bar");
        band(&s, "latin", 133.0f, engine, 60);
        s.chords[0].push = SC_PUSH_8TH; /* held across the loop point */
        check_print(&s, 48000u, SC_PRINT_START_WRAP, "latin, pushed");
        band(&s, "city-pop", 57.0f, engine, 60);
        s.chords[1].length_16ths = 12;
        s.chords[3].length_16ths = 6;
        check_print(&s, 44100u, SC_PRINT_START_WRAP, "city-pop, odd length");
        check_print(&s, 48000u, SC_PRINT_START_CLEAN, "city-pop, clean");
        check_stems(engine, 1.0f);
    }
    check_stems(SC_ENGINE_CHIP, 4.0f);
    check_changes();
    check_mute_and_stop();
    check_print_rules();
    return test_finish("test_echo");
}
