/* The stereo field: width 0 is mono, the mono sum is the mono mix at any width, lows and bass stay
 * in the centre, loops, stems and prints are exact on each channel, and the limiter does not lean. */
#include "test_util.h"
#include "band_tables.h"
#include "sc_internal.h"

/* Most checks run at the lowest rate the app uses, for the time they take emulated; the loop checks
 * and the platform's tests run at 48000 too. */
#define RATE 32000u

/* ---- Helpers ---------------------------------------------------------------------- */

static float *play(const sc_song *s, uint32_t rate, size_t frames, uint32_t block)
{
    test_engine t = te_make(rate, 1024u);
    te_post_song(&t, s);
    te_post(&t, SC_CMD_PLAY);
    float *b = te_render(&t, frames, block);
    te_free(&t);
    return b;
}

/* Two bars of a full band in a style (every test runs emulated for the handheld too, so they are
 * short); `all`: every effect far up, every seat aside, full width. */
static void band(sc_song *s, int style, uint8_t engine, bool all)
{
    sc_song_demo(s);
    CHECK(sc_song_apply_style(s, style, 0, 1, false));
    (void)sc_song_seat_player(s, 4, SC_SEAT_SECTION, style, 1);
    s->chord_count = 2;
    s->tempo_bpm = 168.0f;
    sc_song_set_engine(s, engine);
    CHECK(sc_song_apply_style_sounds(s, style));
    if (all) {
        for (int i = 0; i < SC_MAX_SEATS; ++i) {
            sc_seat *st = &s->seats[i];
            st->echo = st->role == SC_SEAT_BASS || st->role == SC_SEAT_DRUMS ? 0 : 80;
            st->patch.ensemble = 100;
            st->pan = (int8_t)(i % 2 ? 70 : -70);
            st->spread = 100;
        }
        s->width = 100;
    }
    sc_song_compile(s);
}

static size_t loop_of(const sc_song *s, uint32_t rate) { return (size_t)sc_song_loop_frames(s, rate); }

static float middle(const float *b, size_t i) { return 0.5f * (b[2 * i] + b[2 * i + 1]); }
static float side(const float *b, size_t i)   { return 0.5f * (b[2 * i] - b[2 * i + 1]); }

static double rms(const float *b, size_t n, float (*of)(const float *, size_t))
{
    double sum = 0.0;
    for (size_t i = 0; i < n; ++i)
        sum += (double)of(b, i) * (double)of(b, i);
    return sqrt(sum / (double)n);
}

static float left(const float *b, size_t i)  { return b[2 * i]; }
static float right(const float *b, size_t i) { return b[2 * i + 1]; }

static bool same_channels(const float *b, size_t n)
{
    for (size_t i = 0; i < n; ++i)
        if (memcmp(&b[2 * i], &b[2 * i + 1], sizeof(float)) != 0)
            return false;
    return true;
}

static double db(double a, double b) { return 20.0 * log10(a / b); }

/* ---- Mono --------------------------------------------------------------------------- */

/* Width 0 switches everything off, whatever the seats ask for, and so does width without anybody
 * who has a place. */
static void check_mono(uint8_t engine)
{
    sc_song s, flat;
    band(&s, SC_BAND_STYLE_synthwave, engine, true);
    s.width = 0;
    flat = s;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        flat.seats[i].pan = 0;
        flat.seats[i].spread = 0;
    }
    const size_t n = loop_of(&s, RATE);
    float *a = play(&s, RATE, n, 512), *b = play(&flat, RATE, n, 512);
    CHECK(buf_peak(a, 2 * n) > 0.05f && same_channels(a, n));
    CHECK_MSG(memcmp(a, b, 2 * n * sizeof(float)) == 0, "engine %u: places heard at width 0", engine);
    free(b);

    for (int i = 0; i < SC_MAX_SEATS; ++i)
        flat.seats[i].echo = flat.seats[i].room = 0;
    float *dry = play(&flat, RATE, n, 512);
    flat.width = 100;
    b = play(&flat, RATE, n, 512);
    CHECK_MSG(memcmp(dry, b, 2 * n * sizeof(float)) == 0, "engine %u: width out of nowhere", engine);
    free(dry);
    free(a);
    free(b);

    sc_song demo;
    sc_song_demo(&demo);
    CHECK(demo.width == 0 && demo.seats[0].pan == 0 && demo.seats[0].spread == 0);
}

/* The sum of the channels against the render at width 0, sample by sample: that leaves no room
 * for a hole anywhere in the spectrum. */
static void check_sum(void)
{
    double worst_db = 0.0, least = 1.0e9, most = 0.0, lean = 0.0;
    float worst = 0.0f, peak = 0.0f;
    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine)
        for (int style = 0; style < sc_style_count(); ++style)
            for (int all = 0; all < 2; ++all) {
                /* every style on one engine, and a few with everything on */
                if (style % SC_ENGINE_COUNT != engine || (all && style % 5))
                    continue;
                sc_song s;
                band(&s, style, engine, all != 0);
                s.chord_count = 1;
                sc_song_compile(&s);
                CHECK_MSG(s.width > 0, "%s has no width", sc_style_id(style));
                const size_t n = loop_of(&s, RATE);
                float *wide = play(&s, RATE, n, 512);
                s.width = 0;
                float *mono = play(&s, RATE, n, 512);
                float off = 0.0f;
                for (size_t i = 0; i < n; ++i)
                    off = fmaxf(off, fabsf(middle(wide, i) - mono[2 * i]));
                const double lost = db(rms(wide, n, middle), rms(mono, n, left));
                const double open = rms(wide, n, side) / rms(wide, n, middle);
                const double tilt = fabs(db(rms(wide, n, left), rms(wide, n, right)));
                CHECK_MSG(off < 1.0e-6f && fabs(lost) < 0.01,
                          "%s engine %u: the mono sum is off by %g, %.3f dB", sc_style_id(style), engine,
                          (double)off, lost);
                /* wide, but never so much that the channels work against each other */
                CHECK_MSG(open > 0.02 && open < 0.9, "%s engine %u: side at %.2f of the middle",
                          sc_style_id(style), engine, open);
                if (!all) {
                    CHECK_MSG(tilt < 1.5, "%s engine %u leans by %.1f dB", sc_style_id(style), engine, tilt);
                    lean = tilt > lean ? tilt : lean;
                    least = open < least ? open : least;
                    most = open > most ? open : most;
                    peak = fmaxf(peak, buf_peak(wide, 2 * n));
                }
                worst = fmaxf(worst, off);
                worst_db = fabs(lost) > worst_db ? fabs(lost) : worst_db;
                free(wide);
                free(mono);
            }
    printf("mono sum: at most %.2g and %.5f dB off; styles: side %.1f to %.1f dB under the middle, "
           "lean up to %.2f dB, peak %.3f\n", (double)worst, worst_db, -20.0 * log10(least),
           -20.0 * log10(most), lean, (double)peak);
}

/* ---- The centre ---------------------------------------------------------------------- */

/* Gain of the low cut for a sine. */
static double cut_at(double hz, uint32_t rate)
{
    static sc_side_bus bus;
    static float x[192000 + 256];
    const uint32_t n = rate;
    sc__side_init(&bus, rate);
    double in = 0.0, out = 0.0;
    for (uint32_t i = 0; i < n; ++i)
        x[i] = 0.5f * (float)sin(6.283185307179586 * hz * i / rate);
    for (uint32_t i = n / 2; i < n; ++i)
        in += (double)x[i] * x[i];
    for (uint32_t i = 0; i < n; i += 256)
        sc__side_process(&bus, x + i, n - i < 256 ? n - i : 256);
    for (uint32_t i = n / 2; i < n; ++i)
        out += (double)x[i] * x[i];

    /* and nothing is left of it soon after, down to the last bit */
    memset(x, 0, (size_t)n * sizeof x[0]);
    for (uint32_t i = 0; i < n / 50; i += 100)
        sc__side_process(&bus, x + i, 100);
    memset(x, 0, 256 * sizeof x[0]);
    sc__side_process(&bus, x, 256);
    CHECK(bus.carry == 0 && buf_peak(x, 256) == 0.0f);
    CHECK(bus.box == 0 && bus.ramp == 0);
    return db(out, in) / 2.0;
}

static void check_lows(void)
{
    static const uint32_t rates[] = { 32000u, 44100u, 48000u, 192000u };
    for (size_t r = 0; r < sizeof rates / sizeof rates[0]; ++r) {
        const double a = cut_at(40.0, rates[r]), b = cut_at(80.0, rates[r]);
        const double c = cut_at(400.0, rates[r]), d = cut_at(3000.0, rates[r]);
        printf("side at %u Hz: %.1f dB at 40 Hz, %.1f at 80, %.1f at 400, %.2f at 3000\n", rates[r], a,
               b, c, d);
        CHECK(a < -14.0 && b < -8.5 && fabs(c) < 1.5 && fabs(d) < 0.3);
    }
}

/* Bass stays in the centre whatever it is told, and so do kick and snare. */
static void check_centre(uint8_t engine)
{
    sc_song s;
    band(&s, SC_BAND_STYLE_rock, engine, true);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s.seats[i].muted = s.seats[i].role != SC_SEAT_BASS;
    const size_t n = loop_of(&s, RATE);
    float *b = play(&s, RATE, n, 512);
    CHECK(buf_peak(b, 2 * n) > 0.01f && same_channels(b, n));
    free(b);

    CHECK(sc__drum_place(SC_BAND_DV_KICK) == 0 && sc__drum_place(SC_BAND_DV_SNARE) == 0);
    for (uint8_t drum = 0; drum < SC_BAND_DV_COUNT; ++drum) {
        test_engine t = te_make(RATE, 512u);
        sc_song kit;
        sc_song_demo(&kit);
        sc_seat_default(&kit.seats[7], SC_SEAT_DRUMS);
        kit.seats[7].level = 0.5f;
        sc_song_set_stage(&kit);
        sc_song_set_engine(&kit, engine);
        kit.width = 100;
        te_post_song(&t, &kit);
        te_post_note(&t, SC_CMD_NOTE_ON, 7, drum, 50000);
        b = te_render(&t, 9600, 512);
        CHECK_MSG(same_channels(b, 9600) == (sc__drum_place(drum) == 0), "engine %u: drum %u", engine,
                  drum);
        const bool to_right = rms(b, 9600, right) > rms(b, 9600, left);
        CHECK(sc__drum_place(drum) == 0 || to_right == (sc__drum_place(drum) > 0));
        free(b);
        te_free(&t);
    }

    for (uint8_t count = 1; count <= SC_MAX_CHORD_NOTES; ++count) { /* chords balance */
        int sum = 0;
        for (uint8_t i = 0; i < count; ++i)
            sum += sc__chord_place(i, count);
        CHECK(sum == 0);
    }
}

/* ---- Loops, stems, prints --------------------------------------------------------------- */

static void check_loops(const sc_song *s, uint32_t rate, const char *what)
{
    const size_t L = loop_of(s, rate);
    /* what rings may reach back further than a short loop: the last two passes are compared */
    float *a = play(s, rate, 4 * L, 256), *b = play(s, rate, 2 * L, 61);
    CHECK_MSG(memcmp(a, b, 4 * L * sizeof(float)) == 0, "%s: depends on the block size", what);
    CHECK(rms(a + 2 * L, L, side) > 0.0);
    for (size_t ch = 0; ch < 2; ++ch) {
        size_t bad = 0;
        for (size_t i = 0; i < L; ++i)
            bad += memcmp(&a[2 * (2 * L + i) + ch], &a[2 * (3 * L + i) + ch], sizeof(float)) != 0;
        CHECK_MSG(bad == 0, "%s: channel %zu: %zu samples of the last pass differ", what, ch, bad);
    }
    free(a);
    free(b);
}

typedef struct sheet { float *x; size_t n, cap; } sheet;

static bool take_in(void *user, const float *x, uint32_t frames)
{
    sheet *s = user;
    if (s->n + frames > s->cap)
        return false;
    memcpy(s->x + 2 * s->n, x, (size_t)frames * 2 * sizeof(float));
    s->n += frames;
    return true;
}

static sheet file_print(const sc_song *s, const sc_print *p, uint32_t rate)
{
    sc_print_plan plan;
    CHECK(sc_print_plan_make(s, p, rate, &plan));
    sheet out = { NULL, 0, (size_t)(plan.frames + plan.tail_max) + 512u };
    out.x = malloc(out.cap * 2 * sizeof(float));
    test_engine t = te_make(rate, 256u);
    if (!out.x)
        exit(2);
    CHECK(sc_print_render(t.e, s, p, take_in, &out) >= plan.frames);
    te_free(&t);
    return out;
}

static void check_stems(uint8_t engine, float gain)
{
    sc_song s;
    sc_print p;
    band(&s, SC_BAND_STYLE_city_pop, engine, true);
    s.chord_count = 1;
    sc_song_compile(&s);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s.seats[i].level *= gain;
    sc_print_default(&p);
    p.drums = SC_PRINT_DRUMS_ON;
    const sheet mix = file_print(&s, &p, RATE);
    float *sum = calloc(2 * mix.n, sizeof(float));
    int stems = 0;
    if (!sum)
        exit(2);
    for (int seat = 0; seat < SC_MAX_SEATS; ++seat) {
        if (!s.seats[seat].enabled || s.seats[seat].muted)
            continue;
        p.stem = (uint8_t)(1u << seat);
        const sheet one = file_print(&s, &p, RATE);
        CHECK(one.n == mix.n);
        for (size_t i = 0; i < 2 * mix.n; ++i)
            sum[i] += one.x[i];
        free(one.x);
        ++stems;
    }
    float worst[2] = { 0.0f, 0.0f };
    for (size_t i = 0; i < 2 * mix.n; ++i)
        worst[i % 2] = fmaxf(worst[i % 2], fabsf(sum[i] - mix.x[i]));
    printf("%d stems, engine %u, gain %.0f: mix peak %.3f, off by %.2g left, %.2g right\n", stems, engine,
           (double)gain, (double)buf_peak(mix.x, 2 * mix.n), (double)worst[0], (double)worst[1]);
    CHECK(stems >= 4 && worst[0] < 1.0e-6f && worst[1] < 1.0e-6f);
    free(sum);
    free(mix.x);
}

/* A print is what is heard: the file, the live print and the third pass of playback are the same
 * samples on both channels, and the slices of a chop print are where they should be. */
static void check_prints(uint8_t engine)
{
    sc_song s;
    sc_print p;
    sc_print_plan plan;
    band(&s, SC_BAND_STYLE_shoegaze, engine, true);
    s.tempo_bpm = 160.0f; /* whole frames: the print keeps the tempo */
    s.seats[sc_song_find_seat(&s, SC_SEAT_DRUMS)].print = 1;
    sc_print_default(&p);
    p.loops = 2;
    s.chord_count = 1;
    sc_song_compile(&s);
    CHECK(sc_print_plan_make(&s, &p, RATE, &plan));
    const size_t L = (size_t)plan.loop_frames, pre = (size_t)plan.preroll_frames;
    const sheet file = file_print(&s, &p, RATE);
    CHECK(file.n == 2 * L && memcmp(file.x, file.x + 2 * L, 2 * L * sizeof(float)) == 0);
    CHECK(!same_channels(file.x, L));

    float *heard = play(&s, RATE, 3 * L, 512);
    CHECK_MSG(memcmp(heard + 4 * L, file.x, 2 * L * sizeof(float)) == 0,
              "engine %u: the file is not what was heard", engine);
    free(heard);

    test_engine t = te_make(RATE, 512u);
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_PRINT;
    c.u.print = p;
    te_post_song(&t, &s);
    CHECK(sc_engine_post(t.e, &c));
    float *live = te_render(&t, pre + 2 * L + 4800, 333);
    CHECK(buf_peak(live, 2 * pre) == 0.0f && buf_peak(live + 2 * (pre + 2 * L), 9600) == 0.0f);
    CHECK_MSG(memcmp(live + 2 * pre, file.x, 4 * L * sizeof(float)) == 0,
              "engine %u: live and file print differ", engine);
    sc_stats st;
    sc_engine_stats(t.e, &st);
    float pk[2] = { 0.0f, 0.0f };
    for (size_t i = 0; i < 2 * (pre + 2 * L); ++i)
        pk[i % 2] = fmaxf(pk[i % 2], fabsf(live[i]));
    CHECK(st.peak[0] == pk[0] && st.peak[1] == pk[1] && pk[0] != pk[1]);
    free(live);
    te_free(&t);
    free(file.x);

    /* chops: a mono one and a wide one open every slice on the same frame */
    sc_print_chops(&p, 8);
    sheet chop = file_print(&s, &p, RATE);
    s.width = 0;
    sheet flat = file_print(&s, &p, RATE);
    CHECK(sc_print_plan_make(&s, &p, RATE, &plan) && plan.regions_equal);
    CHECK(chop.n == flat.n && chop.n == 8 * (size_t)plan.region_frames);
    float off = 0.0f;
    size_t first[2] = { 0, 0 };
    for (size_t i = 0; i < chop.n; ++i)
        off = fmaxf(off, fabsf(middle(chop.x, i) - flat.x[2 * i]));
    while (first[0] < chop.n && chop.x[2 * first[0]] == 0.0f) ++first[0];
    while (first[1] < flat.n && flat.x[2 * first[1]] == 0.0f) ++first[1];
    CHECK(off < 1.0e-6f && first[0] == first[1]);
    free(chop.x);
    free(flat.x);

    /* one-shots are as wide, and their mono sum is the mono print; with a cassette and a record too */
    for (int kind = 0; kind < 2 * SC_SHOTS_COUNT; ++kind) {
        const uint8_t what = (uint8_t)(kind % SC_SHOTS_COUNT);
        s.tape = s.vinyl = kind < SC_SHOTS_COUNT ? 0 : 50;
        sheet shots[2];
        for (int wide = 0; wide < 2; ++wide) {
            sc_shots_plan sp;
            s.width = wide ? 100 : 0;
            CHECK(sc_shots_plan_make(&s, what, RATE, &sp));
            shots[wide] = (sheet){ malloc((size_t)sp.frames * 2 * sizeof(float)), 0, (size_t)sp.frames };
            if (!shots[wide].x)
                exit(2);
            t = te_make(RATE, 256u);
            CHECK(sc_shots_render(t.e, &s, what, take_in, &shots[wide]) == sp.frames);
            te_free(&t);
        }
        off = 0.0f;
        for (size_t i = 0; i < shots[0].n; ++i)
            off = fmaxf(off, fabsf(middle(shots[1].x, i) - shots[0].x[2 * i]));
        const float top = buf_peak(shots[1].x, 2 * shots[1].n);
        printf("one-shots %d: engine %u, a channel up to %.2f, mono sum off by %.1g\n", kind, engine, (double)top, (double)off);
        CHECK(shots[0].n == shots[1].n && same_channels(shots[0].x, shots[0].n) && off < 1.0e-6f);
        CHECK(!same_channels(shots[1].x, shots[1].n) && top < 0.9401f); /* the set made narrower, not the limiter at work */
        CHECK(fabsf(buf_peak(shots[0].x, 2 * shots[0].n) - 0.6f) < 0.02f);
        free(shots[0].x);
        free(shots[1].x);
    }
}

/* ---- The limiter and changes ------------------------------------------------------------- */

/* Driven far too hot, the mix stays under the ceiling and its mono sum stays what it was. The two
 * channels are treated alike: the mirrored stage gives the mirrored output. */
static void check_limiter(uint8_t engine)
{
    sc_song s;
    band(&s, SC_BAND_STYLE_funk, engine, true);
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        s.seats[i].level *= 12.0f;
        s.seats[i].echo = 0;
        s.seats[i].spread = 0;
        s.seats[i].pan = s.seats[i].role == SC_SEAT_CHORDS ? 90 : s.seats[i].role == SC_SEAT_SECTION ? 40 : 0;
    }
    const size_t n = loop_of(&s, RATE);
    float *a = play(&s, RATE, n, 512);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s.seats[i].pan = (int8_t)-s.seats[i].pan;
    float *b = play(&s, RATE, n, 512);
    s.width = 0;
    float *mono = play(&s, RATE, n, 512);
    float off = 0.0f;
    size_t skew = 0;
    for (size_t i = 0; i < n; ++i) {
        off = fmaxf(off, fabsf(middle(a, i) - mono[2 * i]));
        skew += a[2 * i] != b[2 * i + 1] || a[2 * i + 1] != b[2 * i];
    }
    printf("too hot, engine %u: peak %.4f, mono sum off by %.2g, side %.1f dB under the middle\n", engine,
           (double)buf_peak(a, 2 * n), (double)off, db(rms(a, n, middle), rms(a, n, side)));
    CHECK(buf_finite(a, 2 * n) && buf_peak(a, 2 * n) <= 0.95f && buf_peak(a, 2 * n) > 0.9f);
    CHECK(skew == 0 && off < 1.0e-6f && !same_channels(a, n));
    free(a);
    free(b);
    free(mono);
}

/* Width and places change at a bar line without a step, and once width is 0 the output is mono again.
 * After a stop everything ends in true zeros. */
static void check_change(uint8_t engine)
{
    static sc_song s[2];
    band(&s[0], SC_BAND_STYLE_synthwave, engine, true);
    s[1] = s[0];
    s[1].width = 0;
    const size_t bar = loop_of(&s[0], RATE) / 2;
    test_engine t = te_make(RATE, 512u);
    te_post_song(&t, &s[0]);
    te_post(&t, SC_CMD_PLAY);
    free(te_render(&t, bar - 9600, 512));
    te_post_song(&t, &s[1]);
    float *b = te_render(&t, 2 * bar, 512);
    size_t last = 0;
    float before = 0.0f, during = 0.0f;
    for (size_t i = 1; i < 2 * bar; ++i) {
        const float step = fabsf(side(b, i) - side(b, i - 1));
        if (b[2 * i] != b[2 * i + 1]) last = i;
        if (i < 9500) before = fmaxf(before, step);
        else during = fmaxf(during, step);
    }
    CHECK_MSG(last >= 9600 && last < 9600 + RATE / 90, "engine %u: wide until %zu", engine, last);
    CHECK_MSG(during < 2.0f * before + 0.01f, "engine %u: a step of %g after %g", engine, (double)during,
              (double)before);
    free(b);

    te_post_song(&t, &s[0]);
    free(te_render(&t, 2 * bar, 512));
    te_post(&t, SC_CMD_STOP);
    free(te_render(&t, 8 * RATE, 512));
    b = te_render(&t, RATE, 512);
    for (int k = 0; k < 2; ++k)
        CHECK(t.e->side[k].carry == 0 || buf_peak(b, 2 * RATE) < 1.0e-5f);
    float left_over = 0.0f;
    for (size_t i = 0; i < RATE; ++i)
        left_over = fmaxf(left_over, fabsf(side(b, i)));
    CHECK_MSG(left_over < 1.0e-5f, "engine %u: %g left on the side", engine, (double)left_over);
    free(b);
    te_free(&t);
}

int main(void)
{
    const sc_config cfg = { RATE, 512u };
    printf("engine %zu bytes, a seat %zu, the low cut %zu\n", sc_engine_size(&cfg), sizeof(sc_seat),
           2 * sizeof(sc_side_bus));
    check_lows();
    check_sum();
    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        sc_song s;
        check_mono(engine);
        check_centre(engine);
        band(&s, SC_BAND_STYLE_reggae, engine, false);
        s.tempo_bpm = 187.3f;
        check_loops(&s, 48000u, "reggae");
        band(&s, SC_BAND_STYLE_synthwave, engine, true);
        s.tempo_bpm = 193.0f;
        s.chords[1].length_16ths = 12;
        sc_song_compile(&s);
        check_loops(&s, engine % 2 ? 44100u : 32000u, "synthwave, everything, odd length");
        check_stems(engine, engine == SC_ENGINE_WAVE ? 8.0f : 1.0f); /* the last one far into the limiter */
        check_prints(engine);
        check_limiter(engine);
        check_change(engine);
    }
    return test_finish("test_stereo");
}
