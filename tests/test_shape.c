/* PUMP and SWELL (sc_shape.c): where the level is lowest and highest, that it never jumps, that nothing but
 * the place in the loop decides it, and that prints and stems have what was heard. */
#include "test_util.h"

#include "band_tables.h"
#include "sc_internal.h"

#define RATE 48000u

static void band(sc_song *s, const char *style, uint8_t engine)
{
    int id = 0;
    sc_song_demo(s);
    while (id < sc_style_count() && strcmp(style, sc_style_id(id))) ++id;
    CHECK(sc_song_apply_style(s, id, 0, 1, true));
    sc_song_set_engine(s, engine);
    s->tempo_bpm = 160.0f; /* whole frames at this rate, so prints keep it */
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s->seats[i].print = s->seats[i].enabled;
    sc_song_compile(s);
}

static void pump_all(sc_song *s, int amount, int four)
{
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s->seats[i].pump = (uint8_t)amount; /* the drums too: they must not care */
    s->pump_four = (uint8_t)four;
}

static void swell_all(sc_song *s, int from, int to, int beats, int turn, int curve)
{
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        s->seats[i].swell_from = (uint8_t)from;
        s->seats[i].swell_to = (uint8_t)to;
        s->seats[i].swell_beats = (uint8_t)beats;
        s->seats[i].swell_turn = (uint8_t)turn;
        s->seats[i].swell_curve = (uint8_t)curve;
    }
}

/* A seat that is heard all the time. */
static const float *loud(void)
{
    static float x[SC_CHUNK];
    for (int i = 0; i < SC_CHUNK; ++i) x[i] = 0.1f;
    return x;
}

/* The gain over `n` frames of a seat, asked for in blocks of `block`. */
static float *shape_of(const sc_song *s, int seat, int held, size_t n, uint32_t block)
{
    static sc_shape_rack r;
    float *g = malloc(n * sizeof *g);
    sc_shape_want w;
    if (!g) exit(2);
    sc__shape_init(&r, RATE);
    sc__shape_want(s, seat, true, &w);
    w.held = (uint8_t)held;
    if (w.runs)
        sc__shape_song(&r, s, 1, 0);
    for (size_t at = 0; at < n; at += block) {
        const uint32_t len = (uint32_t)(n - at < block ? n - at : block);
        if (!sc__shape_gain(&r, s, seat, &w, loud(), (int64_t)at, g + at, len))
            for (uint32_t i = 0; i < len; ++i) g[at + i] = 1.0f;
    }
    return g;
}

static float steepest(const float *g, size_t n)
{
    float d = 0.0f;
    for (size_t i = 1; i < n; ++i) d = fmaxf(d, fabsf(g[i] - g[i - 1]));
    return d;
}

static void test_pump_places(void)
{
    static sc_song s;
    band(&s, "funk", SC_ENGINE_FM);
    const int chords = sc_song_find_seat(&s, SC_SEAT_CHORDS), drums = sc_song_find_seat(&s, SC_SEAT_DRUMS);
    const size_t loop = (size_t)sc_song_loop_frames(&s, RATE);
    float *g = shape_of(&s, chords, 0, 1000, 64);
    for (int i = 0; i < 1000; ++i) CHECK(g[i] == 1.0f);
    free(g);

    /* every beat: the bottom is on it to the frame, and by the release it is back */
    pump_all(&s, 60, 1);
    s.pump_release = 50;
    g = shape_of(&s, chords, 0, 3 * loop, 64);
    const float depth = sc__seat_pump(&s, chords);
    CHECK(depth > 0.59f && depth < 0.61f);
    for (int b = 0; b < 4 * (int)(loop / (size_t)sc__tick_frames(&s, RATE, SC_TICKS_PER_BAR)); ++b) {
        const int64_t at = sc__tick_frames(&s, RATE, (int64_t)b * SC_PPQ);
        const int64_t back = at + sc__tick_frames(&s, RATE, SC_PPQ / 2);
        CHECK_MSG(fabsf(g[at] - (1.0f - depth)) < 1.0e-6f, "beat %d: %g", b, (double)g[at]);
        CHECK(g[back + 2] > 0.999f && g[at + 480] < g[back]);
    }
    CHECK(steepest(g, 3 * loop) < 1.01f * depth / (0.005f * RATE)); /* the way down, and nothing quicker */
    CHECK(!memcmp(g, g + loop, loop * sizeof *g) && !memcmp(g, g + 2 * loop, loop * sizeof *g));
    float *h = shape_of(&s, chords, 0, 3 * loop, 37);
    CHECK(!memcmp(g, h, 3 * loop * sizeof *g));
    free(h);
    h = shape_of(&s, drums, 0, loop, 64);
    for (size_t i = 0; i < loop; ++i) if (h[i] != 1.0f) { CHECK(!"drums are not pushed"); break; }
    free(h);
    free(g);

    /* the groove: the kicks he plays are the bottoms, whether he is there or not */
    s.pump_four = 0;
    s.pump_release = 15;
    g = shape_of(&s, chords, 0, loop, 64);
    s.seats[drums].enabled = 0;
    h = shape_of(&s, chords, 0, loop, 64);
    CHECK(!memcmp(g, h, loop * sizeof *g));
    free(h);
    const sc_band_drum_groove *gr = &sc_band_drum_grooves[s.seats[drums].feel.pattern - 1];
    int kicks = 0, dips = 0;
    for (int64_t t = 0; t < sc__song_total_ticks(&s); t += SC_PPQ / 12) {
        const int hit = sc_band_drum_voice_hit(gr, SC_BAND_TIER_GROOVE, SC_BAND_DV_KICK, (int)(t / (SC_PPQ / 12)) % (48 * gr->bars));
        if (hit == SC_BAND_HIT_NORMAL || hit == SC_BAND_HIT_ACCENT) {
            ++kicks;
            CHECK(fabsf(g[sc__tick_frames(&s, RATE, sc_band_live_tick(&s, drums, t))] - (1.0f - depth)) < 1.0e-6f);
        }
    }
    for (size_t i = 0; i < loop; ++i)
        dips += g[i] <= 1.0f - depth + 1.0e-6f && (i == 0 || g[i - 1] > g[i]);
    CHECK_MSG(kicks > 4 && kicks == dips, "%d kicks, %d dips", kicks, dips);
    free(g);

    /* scaled for the whole song: none is exactly none */
    sc_song_set_pump(&s, 0);
    CHECK(sc__seat_pump(&s, chords) == 0.0f);
    s.pump = 0;
    pump_all(&s, 0, 0);
    s.seats[chords].pump = 30;
    const int home = sc_song_pump_home(&s);
    CHECK(home == 40);
    sc_song_set_pump(&s, (uint8_t)home);
    CHECK(s.pump == 0);
    sc_song_set_pump(&s, 100);
    const int bass = sc_song_find_seat(&s, SC_SEAT_BASS);
    CHECK(fabsf(sc__seat_pump(&s, chords) - 0.75f) < 1.0e-6f && fabsf(sc__seat_pump(&s, bass) - 0.6f) < 1.0e-6f);
}

static void test_swell_places(void)
{
    static sc_song s;
    band(&s, "pop", SC_ENGINE_FM);
    s.chords[0].push = SC_PUSH_8TH; /* so it is struck in the last bar and lasts over the seam */
    sc_song_compile(&s);
    const int chords = sc_song_find_seat(&s, SC_SEAT_CHORDS);
    const size_t loop = (size_t)sc_song_loop_frames(&s, RATE), bar = (size_t)sc__tick_frames(&s, RATE, SC_TICKS_PER_BAR);
    sc_band_timeline tl;
    sc_band_timeline_build(&tl, &s);
    for (int curve = 0; curve < 3; ++curve) {
        swell_all(&s, 80, 0, 0, 0, curve);
        float *g = shape_of(&s, chords, 0, 3 * loop, 64), *h = shape_of(&s, chords, 0, 3 * loop, 41);
        CHECK(!memcmp(g, h, 3 * loop * sizeof *g) && !memcmp(g, g + loop, loop * sizeof *g));
        CHECK(steepest(g, 3 * loop) < 1.1f * 0.8f / (0.030f * RATE));
        int starts = 0;
        for (int i = 0; i < tl.count; ++i) {
            if (tl.win[i].start == 0 && (tl.win[tl.count - 1].flags & SC_BAND_WIN_WRAPPED))
                continue; /* it began before the seam */
            const size_t at = (size_t)sc__tick_frames(&s, RATE, tl.win[i].start);
            ++starts;
            CHECK_MSG(fabsf(g[at] - 0.2f) < 1.0e-4f && fabsf(g[at + loop] - 0.2f) < 1.0e-4f, "chord %d: %g", i, (double)g[at]);
        }
        float top = 0.0f;
        for (size_t i = 0; i < loop; ++i) top = fmaxf(top, g[i]);
        CHECK(starts >= 3 && top > 0.999f);
        CHECK(g[loop] > 0.205f); /* in the middle of the first chord, not at its start */
        const float mid = g[(size_t)sc__tick_frames(&s, RATE, tl.win[1].start) + bar / 2];
        CHECK(curve == SC_SWELL_LATE ? mid < 0.5f : curve == SC_SWELL_EARLY ? mid > 0.7f : fabsf(mid - 0.6f) < 0.05f);
        free(g);
        free(h);
    }
    /* over the whole loop, up and down again: it meets itself */
    swell_all(&s, 70, 10, 255, 60, SC_SWELL_EVEN);
    float *g = shape_of(&s, chords, 0, 2 * loop, 64);
    CHECK(fabsf(g[0] - 0.3f) < 1.0e-4f && fabsf(g[loop * 6 / 10] - 0.9f) < 1.0e-3f && fabsf(g[loop - 1] - 0.3f) < 1.0e-3f);
    CHECK(steepest(g, 2 * loop) < 0.001f);
    free(g);
    /* a chord held on the keyboard: bar by bar */
    swell_all(&s, 80, 0, 0, 0, SC_SWELL_EVEN);
    g = shape_of(&s, chords, 1, 2 * loop, 64);
    for (size_t b = 0; b < loop / bar; ++b)
        CHECK(fabsf(g[b * bar] - 0.2f) < 1.0e-3f && g[b * bar + bar * 9 / 10] > 0.9f);
    free(g);
}

/* ---- In the engine ------------------------------------------------------------------------------- */

static float *play(const sc_song *s, uint32_t block, size_t frames)
{
    test_engine t = te_make(RATE, 1024);
    te_post_song(&t, s);
    te_post(&t, SC_CMD_PLAY);
    float *b = te_render(&t, frames, block);
    te_free(&t);
    return b;
}

static void everything(sc_song *s)
{
    pump_all(s, 80, 0);
    s->pump_release = 60;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (s->seats[i].role == SC_SEAT_CHORDS || s->seats[i].role == SC_SEAT_SECTION) {
            s->seats[i].swell_from = 60;
            s->seats[i].swell_turn = 70;
        }
}

typedef struct sheet { float *x; size_t n; } sheet;
static bool take_in(void *user, const float *stereo, uint32_t frames)
{
    sheet *s = user;
    if (!frames) return true; /* one-shots ask with none while they measure */
    s->x = realloc(s->x, (s->n + frames) * 2 * sizeof(float));
    if (!s->x) exit(2);
    memcpy(s->x + 2 * s->n, stereo, frames * 2 * sizeof(float));
    s->n += frames;
    return true;
}

static sheet file_print(const sc_song *s, const sc_print *p)
{
    sheet out = { NULL, 0 };
    test_engine t = te_make(RATE, 256);
    CHECK(sc_print_render(t.e, s, p, take_in, &out) > 0);
    te_free(&t);
    return out;
}

static void test_engine_sound(uint8_t engine)
{
    static sc_song s, off;
    band(&off, "funk", engine);
    s = off;
    everything(&s);
    const size_t loop = (size_t)sc_song_loop_frames(&s, RATE);
    float *plain = play(&off, 256, 3 * loop), *a = play(&s, 256, 3 * loop), *b = play(&s, 64, 3 * loop), *c = play(&s, 333, 3 * loop);
    CHECK(memcmp(plain, a, loop * 8) != 0);
    CHECK_MSG(!memcmp(a, b, 3 * loop * 8) && !memcmp(a, c, 3 * loop * 8), "engine %d: block size", engine);
    CHECK_MSG(!memcmp(a + 2 * loop, a + 4 * loop, 2 * loop * sizeof *a), "engine %d: loop 2 and 3", engine);
    free(b);
    free(c);
    /* scaled down to nothing it is not there at all */
    sc_song none = s;
    for (int i = 0; i < SC_MAX_SEATS; ++i) none.seats[i].swell_from = 0;
    sc_song_set_pump(&none, 0);
    b = play(&none, 256, loop);
    CHECK(!memcmp(plain, b, loop * 8));
    free(b);

    sc_print p;
    sc_print_plan plan;
    sc_print_default(&p);
    p.start = SC_PRINT_START_WRAP;
    CHECK(sc_print_plan_make(&s, &p, RATE, &plan));
    sheet file = file_print(&s, &p);
    CHECK_MSG(file.n == loop && !memcmp(a + 2 * loop, file.x, loop * 8), "engine %d: a print is not what was heard", engine);
    float *sum = calloc(2 * loop, sizeof *sum), worst = 0.0f;
    if (!sum) exit(2);
    for (int seat = 0; seat < SC_MAX_SEATS; ++seat) {
        if (!((plan.seats >> seat) & 1u)) continue;
        p.stem = (uint8_t)(1u << seat);
        sheet one = file_print(&s, &p);
        for (size_t i = 0; i < 2 * loop && one.n == loop; ++i) sum[i] += one.x[i];
        free(one.x);
    }
    for (size_t i = 0; i < 2 * loop; ++i) worst = fmaxf(worst, fabsf(sum[i] - file.x[i]));
    CHECK_MSG(worst < 1.0e-5f, "engine %d: the stems are off by %g", engine, (double)worst);
    free(sum);

    /* played live into a print, and a one-shot, which stands still at full level */
    p.stem = 0;
    sc_cmd c1;
    memset(&c1, 0, sizeof c1);
    c1.type = SC_CMD_PRINT;
    c1.u.print = p;
    test_engine t = te_make(RATE, 512);
    te_post_song(&t, &s);
    CHECK(sc_engine_post(t.e, &c1));
    b = te_render(&t, (size_t)plan.preroll_frames + loop, 333);
    CHECK_MSG(!memcmp(b + 2 * plan.preroll_frames, file.x, loop * 8), "engine %d: live and file print differ", engine);
    free(b);
    te_free(&t);
    sheet one = { NULL, 0 }, two = { NULL, 0 };
    t = te_make(32000u, 256);
    CHECK(sc_shots_render(t.e, &s, SC_SHOTS_CHORDS, take_in, &one) > 0);
    CHECK(sc_shots_render(t.e, &off, SC_SHOTS_CHORDS, take_in, &two) > 0);
    CHECK_MSG(one.n == two.n && !memcmp(one.x, two.x, one.n * 8), "engine %d: a one-shot is pushed", engine);
    te_free(&t);
    free(one.x);
    free(two.x);
    free(file.x);
    free(plain);
    free(a);
}

/* The dips are heard without the drums: right on a kick there is less than a moment after. */
static void test_without_drums(void)
{
    static sc_song s;
    band(&s, "pop", SC_ENGINE_FM);
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        sc_seat *st = &s.seats[i];
        st->enabled = st->role == SC_SEAT_SECTION || st->role == SC_SEAT_CHORDS;
        st->echo = st->room = st->tone = st->patch.ensemble = 0;
        st->feel.pattern = 0; /* long chords */
    }
    const size_t loop = (size_t)sc_song_loop_frames(&s, RATE), beat = (size_t)sc__tick_frames(&s, RATE, SC_PPQ);
    float *a = play(&s, 256, loop);
    pump_all(&s, 75, 1);
    float *b = play(&s, 256, loop);
    double low[2] = { 0, 0 }, high[2] = { 0, 0 };
    for (size_t k = 5; k < loop / beat; ++k)
        for (size_t i = 0; i < beat / 10; ++i) {
            const size_t l = 2 * (k * beat + i), h = 2 * (k * beat + beat * 85 / 100 + i);
            low[0] += a[l] * a[l];
            low[1] += b[l] * b[l];
            high[0] += a[h] * a[h];
            high[1] += b[h] * b[h];
        }
    CHECK_MSG(low[1] < 0.2 * low[0] && high[1] > 0.9 * high[0], "%g %g", low[1] / low[0], high[1] / high[0]);
    free(a);
    free(b);
}

/* New songs, a held chord, stop: the level goes over, it does not jump. */
static void test_changes(void)
{
    static sc_song s, t;
    static sc_shape_rack r;
    band(&s, "pop", SC_ENGINE_FM);
    pump_all(&s, 80, 1);
    t = s;
    pump_all(&t, 20, 1);
    swell_all(&t, 50, 0, 0, 0, 0);
    const int seat = sc_song_find_seat(&s, SC_SEAT_CHORDS);
    sc__shape_init(&r, RATE);
    float last = 1.0f, worst = 0.0f, g[64];
    for (int64_t at = 0; at < 4 * RATE; at += 64) {
        const sc_song *now = at < 2 * RATE ? &s : &t;
        sc_shape_want w;
        sc__shape_want(now, seat, at < 3 * RATE, &w);
        if (w.runs) {
            w.serial = at < RATE ? 1u : at < 2 * RATE ? 2u : 3u;
            w.anchor = at < RATE ? 0 : 64;
            w.held = at > 5 * RATE / 2;
            sc__shape_song(&r, now, w.serial, 0);
        }
        if (!sc__shape_gain(&r, now, seat, &w, loud(), at, g, 64))
            for (int i = 0; i < 64; ++i) g[i] = 1.0f;
        for (int i = 0; i < 64; ++i) {
            if (at + i) worst = fmaxf(worst, fabsf(g[i] - last));
            last = g[i];
        }
    }
    CHECK_MSG(worst < 0.006f, "a jump of %g", (double)worst);
    CHECK(last == 1.0f);
}

/* Whether a change is smoothed goes by how long the seat has been silent, to the frame, not by how the frames
 * were asked for: a note that ends `gap` frames before the change, in blocks of several sizes. */
static void test_change_after_silence(void)
{
    static sc_song s, t;
    static sc_shape_rack r;
    band(&s, "pop", SC_ENGINE_FM);
    pump_all(&s, 80, 1);
    t = s;
    pump_all(&t, 20, 1);
    const int seat = sc_song_find_seat(&s, SC_SEAT_BASS);
    static const int gaps[] = { 0, 1, 40, 239, 240, 241, 700 };
    static const uint32_t blocks[] = { 256, 1, 37, 64 };
    enum { CHANGE = 1024, END = 2560 };
    static float x[END], g[2][END];
    for (size_t k = 0; k < sizeof gaps / sizeof gaps[0]; ++k) {
        for (int i = 0; i < END; ++i) x[i] = i < CHANGE - gaps[k] || i >= CHANGE ? 0.1f : 0.0f;
        for (size_t b = 0; b < sizeof blocks / sizeof blocks[0]; ++b) {
            sc__shape_init(&r, RATE);
            for (int at = 0; at < END;) {
                const sc_song *now = at < CHANGE ? &s : &t;
                const int stop = at < CHANGE ? CHANGE : END;
                const uint32_t len = (uint32_t)(stop - at) < blocks[b] ? (uint32_t)(stop - at) : blocks[b];
                sc_shape_want w;
                sc__shape_want(now, seat, true, &w);
                w.serial = at < CHANGE ? 1u : 2u;
                sc__shape_song(&r, now, w.serial, 0);
                CHECK(sc__shape_gain(&r, now, seat, &w, x + at, at, g[b > 0] + at, len));
                at += (int)len;
            }
            CHECK_MSG(!b || !memcmp(g[0], g[1], sizeof g[0]), "gap %d, blocks of %u", gaps[k], blocks[b]);
        }
    }
}

/* A song that comes in where the old one still holds a note, a drone in another key, under a swell: the note
 * ends on the very frame the song does come in, and that must not make a span of no frames. */
static void test_drone_ends(void)
{
    sc_song s, t;
    band(&s, "pop", SC_ENGINE_QUAD);
    const int seat = SC_MAX_SEATS - 1;
    sc_seat_default(&s.seats[seat], SC_SEAT_SECTION);
    s.seats[seat].patch.engine = SC_ENGINE_QUAD;
    s.seats[seat].level = 0.2f;
    s.seats[seat].feel.pattern = 2;
    s.seats[seat].swell_from = 60;
    t = s;
    t.key_root = (uint8_t)((s.key_root + 2) % 12);
    sc_song_compile(&t);
    test_engine e = te_make(RATE, 256);
    te_post_song(&e, &s);
    te_post(&e, SC_CMD_PLAY);
    float *a = te_render(&e, RATE, 256);
    te_post_song(&e, &t);
    float *b = te_render(&e, 6 * RATE, 256);
    sc_stats st;
    sc_engine_stats(e.e, &st);
    CHECK(st.song_serial == 2);
    CHECK(sc_band_holds(&e.e->gen.plan, seat));
    CHECK(buf_finite(b, 12 * RATE) && buf_peak(b, 12 * RATE) > 0.01f);
    free(a);
    free(b);
    te_free(&e);
}

int main(void)
{
    test_pump_places();
    test_swell_places();
    test_changes();
    test_change_after_silence();
    test_drone_ends();
    test_without_drums();
    for (int e = 0; e < SC_ENGINE_COUNT; ++e)
        test_engine_sound((uint8_t)e);
    return test_finish("test_shape");
}
