/* What test_tape and test_vinyl share: the promises both effects make. The file that includes this
 * defines `set_medium(song, amount)`. */
#ifndef SC_TEST_MEDIUM_H
#define SC_TEST_MEDIUM_H

#include "test_util.h"
#include "band_tables.h"
#include "sc_internal.h"

#define RATE 32000u /* the lowest the app uses, for the time it takes emulated */

static void set_medium(sc_song *s, uint8_t amount);

/* The six steps the app shows. */
static const uint8_t k_steps[6] = { 17, 33, 50, 67, 83, 100 };

static bool same(const float *a, const float *b, size_t frames)
{
    return memcmp(a, b, 2 * frames * sizeof(float)) == 0;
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

static size_t loop_of(const sc_song *s, uint32_t rate) { return (size_t)sc_song_loop_frames(s, rate); }

/* Two bars of a full band with the drummer in. `all`: every other effect on too. */
static void band(sc_song *s, int style, uint8_t engine, bool all)
{
    sc_song_demo(s);
    CHECK(sc_song_apply_style(s, style, 0, 1, false));
    CHECK(s->tape == 0 && s->vinyl == 0);
    (void)sc_song_seat_player(s, 4, SC_SEAT_SECTION, style, 1);
    s->chord_count = 2;
    s->tempo_bpm = 160.0f; /* whole frames at the test rate, so prints keep it */
    sc_song_set_engine(s, engine);
    CHECK(sc_song_apply_style_sounds(s, style));
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        sc_seat *st = &s->seats[i];
        st->print = 1;
        st->tone = st->sweep = 0;
        st->echo = all && st->role != SC_SEAT_BASS && st->role != SC_SEAT_DRUMS ? 60 : 0;
        st->room = all && st->role != SC_SEAT_BASS ? 60 : 0;
        st->patch.ensemble = all ? 80 : 0;
        if (all && st->role == SC_SEAT_ARP) {
            st->tone = 50;
            st->sweep = 1;
        }
    }
    s->width = 100;
    sc_song_compile(s);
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

static sheet sheet_make(size_t frames)
{
    sheet s = { malloc(frames * 2 * sizeof(float)), 0, frames };
    if (!s.x)
        exit(2);
    return s;
}

static sheet file_print(const sc_song *s, const sc_print *p, uint32_t rate)
{
    sc_print_plan plan;
    CHECK(sc_print_plan_make(s, p, rate, &plan));
    sheet out = sheet_make((size_t)(plan.frames + plan.tail_max) + 512u);
    test_engine t = te_make(rate, 256u);
    CHECK(sc_print_render(t.e, s, p, take_in, &out) >= plan.frames);
    te_free(&t);
    return out;
}

/* At 0 it is never switched on, and one that was on and is off again has left nothing behind. */
static void check_off(uint8_t engine)
{
    sc_song off, on;
    band(&off, SC_BAND_STYLE_funk, engine, true);
    on = off;
    set_medium(&on, 100);
    const size_t n = RATE * 3 / 2;
    test_engine t = te_make(RATE, 512u);
    te_post_song(&t, &off);
    te_post(&t, SC_CMD_PLAY);
    float *plain = te_render(&t, n, 512);
    CHECK(!t.e->tape.m.on && !t.e->vinyl.m.on);
    te_free(&t);

    t = te_make(RATE, 512u);
    sc_print p;
    sc_print_default(&p);
    te_post_song(&t, &on);
    te_post(&t, SC_CMD_PLAY);
    float *b = te_render(&t, RATE / 2, 512);
    CHECK_MSG(!same(plain, b, RATE / 2), "engine %u: it does nothing", engine);
    free(b);
    sheet s = sheet_make(loop_of(&off, RATE) + 512u);
    p.start = SC_PRINT_START_CLEAN;
    CHECK(sc_print_render(t.e, &off, &p, take_in, &s) > 0); /* on the same engine */
    CHECK_MSG(same(plain, s.x, s.n < n ? s.n : n), "engine %u: something is left of it", engine);
    free(s.x);
    te_free(&t);
    free(plain);
}

/* Everything on: the last pass is the one before, and nobody can tell the block size. */
static void check_loop(uint8_t engine, uint32_t rate, uint8_t amount)
{
    sc_song s;
    band(&s, SC_BAND_STYLE_synthwave, engine, true);
    set_medium(&s, amount);
    s.tempo_bpm = 173.3f;
    s.chords[1].length_16ths = 13;
    sc_song_compile(&s);
    const size_t L = loop_of(&s, rate);
    float *a = play(&s, rate, 4 * L, 256), *b = play(&s, rate, 2 * L, 61);
    CHECK_MSG(same(a, b, 2 * L), "engine %u: depends on the block size", engine);
    CHECK_MSG(same(a + 4 * L, a + 6 * L, L), "engine %u at %u Hz: the passes differ", engine, rate);
    CHECK(buf_finite(a, 8 * L) && buf_peak(a, 8 * L) > 0.05f);
    free(b);
    b = play(&s, rate, L, 256);
    CHECK_MSG(same(a, b, L), "engine %u: two renders differ", engine);
    free(a);
    free(b);
}

static double power(const float *b, size_t n)
{
    double e = 0.0;
    for (size_t i = 0; i < 2 * n; ++i)
        e += (double)b[i] * (double)b[i];
    return e;
}

static size_t at_ceiling(const float *b, size_t n)
{
    size_t k = 0;
    for (size_t i = 0; i < 2 * n; ++i)
        k += fabsf(b[i]) > 0.94f;
    return k;
}

/* No step is louder or softer than the dry band by much, nor in the limiter for more than a moment longer. Every `each`th step. */
static void check_level(uint8_t engine, int each)
{
    static const int style[2] = { SC_BAND_STYLE_soul, SC_BAND_STYLE_bluegrass }; /* the furthest apart */
    for (int k = 0; k < 2; ++k) {
        sc_song s;
        band(&s, style[k], engine, false);
        const size_t n = loop_of(&s, RATE);
        float *dry = play(&s, RATE, n, 512);
        const double was = power(dry, n);
        printf("engine %u, %s:", engine, sc_style_id(style[k]));
        for (int i = each - 1; i < 6; i += each) {
            set_medium(&s, k_steps[i]);
            float *wet = play(&s, RATE, n, 512);
            const double db = 10.0 * log10(power(wet, n) / was);
            printf(" %+.1f", db);
            CHECK_MSG(fabs(db) < 1.5, "engine %u step %d: %+.2f dB", engine, i + 1, db);
            CHECK_MSG(at_ceiling(wet, n) <= at_ceiling(dry, n) + n / 1000 && buf_peak(wet, 2 * n) <= 0.95f,
                      "engine %u step %d: %zu samples at the ceiling, dry %zu", engine, i + 1, at_ceiling(wet, n),
                      at_ceiling(dry, n));
            free(wet);
        }
        printf(" dB; peak %.2f\n", (double)buf_peak(dry, 2 * n));
        free(dry);
    }
}

/* The sum of the channels is the render at width 0, noise and all. */
static void check_mono(uint8_t engine)
{
    sc_song s;
    band(&s, SC_BAND_STYLE_shoegaze, engine, false);
    set_medium(&s, 100);
    const size_t n = loop_of(&s, RATE);
    float *wide = play(&s, RATE, n, 512);
    s.width = 0;
    float *mono = play(&s, RATE, n, 512);
    float off = 0.0f, side = 0.0f;
    size_t uneven = 0;
    for (size_t i = 0; i < n; ++i) {
        off = fmaxf(off, fabsf(0.5f * (wide[2 * i] + wide[2 * i + 1]) - mono[2 * i]));
        side = fmaxf(side, fabsf(wide[2 * i] - wide[2 * i + 1]));
        uneven += mono[2 * i] != mono[2 * i + 1];
    }
    CHECK_MSG(off < 1.0e-6f && side > 0.01f && uneven == 0, "engine %u: the mono sum is off by %g", engine,
              (double)off);
    free(wide);
    free(mono);
}

/* A file, a live print and playback are the same samples, from a wrapped and a clean start; stems
 * add up, noise included; a ringing end does end. Each engine prints another take. */
static void check_prints(uint8_t engine)
{
    sc_song s;
    sc_print p;
    sc_print_plan plan;
    band(&s, SC_BAND_STYLE_soul, engine, false);
    set_medium(&s, 100);
    sc_song_set_take(&s, engine);
    sc_print_default(&p);
    for (int clean = 0; clean < 2; ++clean) {
        p.start = clean ? SC_PRINT_START_CLEAN : SC_PRINT_START_WRAP;
        CHECK(sc_print_plan_make(&s, &p, RATE, &plan));
        const size_t L = (size_t)plan.frames, pre = (size_t)plan.preroll_frames;
        sheet file = file_print(&s, &p, RATE);
        float *heard = play(&s, RATE, 2 * L, 512); /* the first pass starts from nothing too */
        CHECK_MSG(file.n == L && same(heard + (clean ? 0 : 2 * L), file.x, L),
                  "engine %u: not what was heard (%d)", engine, clean);
        free(heard);
        sc_cmd c;
        memset(&c, 0, sizeof c);
        c.type = SC_CMD_PRINT;
        c.u.print = p;
        test_engine t = te_make(RATE, 512u);
        te_post_song(&t, &s);
        CHECK(sc_engine_post(t.e, &c));
        float *live = te_render(&t, pre + L, 333);
        CHECK_MSG(same(live + 2 * pre, file.x, L), "engine %u: live and file print differ (%d)", engine, clean);
        free(live);
        te_free(&t);
        if (!clean && (engine == SC_ENGINE_CHIP || engine == SC_ENGINE_WAVE)) { /* the same code for all */
            float *sum = calloc(2 * L, sizeof(float)), worst = 0.0f;
            if (!sum)
                exit(2);
            for (int seat = 0; seat < SC_MAX_SEATS; ++seat) {
                if (!((plan.seats >> seat) & 1u))
                    continue;
                p.stem = (uint8_t)(1u << seat);
                sheet one = file_print(&s, &p, RATE);
                for (size_t i = 0; i < 2 * L; ++i)
                    sum[i] += one.x[i];
                free(one.x);
            }
            p.stem = 0;
            for (size_t i = 0; i < 2 * L; ++i)
                worst = fmaxf(worst, fabsf(sum[i] - file.x[i]));
            CHECK_MSG(worst < 2.0e-6f, "engine %u: the stems are off by %g", engine, (double)worst);
            free(sum);
        }
        free(file.x);
    }
    p.end = SC_PRINT_END_RING;
    CHECK(sc_print_plan_make(&s, &p, RATE, &plan));
    sheet ring = file_print(&s, &p, RATE);
    CHECK(ring.n > (size_t)plan.frames && ring.n < (size_t)(plan.frames + plan.tail_max));
    CHECK(buf_peak(ring.x + 2 * (ring.n - 64), 128) < 1.0e-7f);
    if (engine == SC_ENGINE_CHIP) { /* and live it ends in the same way, in blocks of another size */
        const size_t pre = (size_t)plan.preroll_frames;
        sc_cmd c;
        memset(&c, 0, sizeof c);
        c.type = SC_CMD_PRINT;
        c.u.print = p;
        test_engine t = te_make(RATE, 512u);
        te_post_song(&t, &s);
        CHECK(sc_engine_post(t.e, &c));
        float *live = te_render(&t, pre + ring.n, 333);
        CHECK_MSG(same(live + 2 * pre, ring.x, ring.n), "engine %u: a live print rings out differently", engine);
        free(live);
        te_free(&t);
    }
    free(ring.x);
}

static size_t first_above(const float *b, size_t n, float level)
{
    size_t i = 0;
    while (i < n && fabsf(b[2 * i]) <= level)
        ++i;
    return i;
}

static sheet shots_of(const sc_song *s, uint8_t kind, uint32_t rate)
{
    sc_shots_plan sp;
    CHECK(sc_shots_plan_make(s, kind, rate, &sp));
    sheet a = sheet_make((size_t)sp.frames);
    test_engine t = te_make(rate, 256u);
    CHECK(sc_shots_render(t.e, s, kind, take_in, &a) == sp.frames && a.n == sp.frames);
    te_free(&t);
    return a;
}

/* If it is on it is in the one-shots: as many slices, as long and as loud, struck on the same frame,
 * each with noise of its own and a spare one silent; the same every time, other noise in another take. */
static void check_shots(uint8_t engine)
{
    const uint32_t rate = 16000u;
    sc_song s, dry;
    band(&dry, SC_BAND_STYLE_soul, engine, false);
    for (uint8_t kind = 0; kind < SC_SHOTS_COUNT; ++kind) {
        sc_shots_plan sp;
        CHECK(sc_shots_plan_make(&dry, kind, rate, &sp));
        const size_t R = (size_t)sp.slice_frames;
        s = dry;
        set_medium(&s, 50); /* the tape has no hiss here, and hits are late if they ever are */
        sheet a = shots_of(&dry, kind, rate), b = shots_of(&s, kind, rate);
        CHECK(a.n == b.n && !same(a.x, b.x, a.n) && buf_finite(b.x, 2 * b.n));
        CHECK(fabsf(buf_peak_mono(b.x, b.n) - 0.6f) < 0.02f);
        int silent = 0;
        for (size_t k = 0; k < sp.slices; ++k) {
            const float *x = a.x + 2 * R * k, *y = b.x + 2 * R * k;
            const float loud = buf_peak(x, 2 * R);
            CHECK(y[2 * R - 1] == 0.0f);
            if (loud == 0.0f) {
                ++silent;
                CHECK(buf_peak(y, 2 * R) == 0.0f);
                continue;
            }
            const size_t was = first_above(x, R, 0.3f * loud), now = first_above(y, R, 0.3f * buf_peak(y, 2 * R));
            /* a low note may reach that level half a wave later, once a record has thinned its lows */
            const size_t late = rate / 500u + (kind >= SC_SHOTS_LEAD_NOTES ? rate / 260u : 0u);
            CHECK_MSG(now <= was + late, "engine %u kind %u slice %zu: struck at %zu, was %zu", engine, kind,
                      k, now, was);
        }
        CHECK(silent == (int)(sp.slices - sp.hits));
        free(a.x);
        free(b.x);

        set_medium(&s, 100);
        a = shots_of(&s, kind, rate);
        b = shots_of(&s, kind, rate);
        CHECK(same(a.x, b.x, a.n));
        free(b.x);
        if (kind == SC_SHOTS_DRUMS) {
            sc_song_set_take(&s, 1);
            b = shots_of(&s, kind, rate);
            CHECK(!same(a.x, b.x, a.n));
            free(b.x);
            /* the ends of the kick and the cross stick: nothing but noise */
            const float *kick = a.x + 2 * (R - rate / 2), *stick = kick + 2 * 2 * R;
            CHECK(buf_peak(kick, rate / 2) > 0.0002f && !same(kick, stick, rate / 4));
        }
        free(a.x);
    }
}

/* The noise belongs to the take: another one in the next, the same whenever this one comes back, and
 * equal on every pass. Nobody plays, so there is nothing else to hear. */
static void check_takes(uint8_t engine)
{
    sc_song s;
    band(&s, SC_BAND_STYLE_funk, engine, false);
    set_medium(&s, 100);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s.seats[i].muted = 1;
    const size_t L = loop_of(&s, RATE);
    float *take[3];
    for (uint32_t k = 0; k < 3; ++k) {
        sc_song one = s;
        sc_song_set_take(&one, k % 2);
        take[k] = play(&one, RATE, 2 * L, 512);
        CHECK(buf_peak(take[k], 2 * L) > 0.0005f);
        /* the tone of it settles in the first milliseconds */
        CHECK(same(take[k] + 2 * (L / 4), take[k] + 2 * (L + L / 4), L - L / 4));
    }
    CHECK_MSG(!same(take[0], take[1], L), "engine %u: every take has the same noise", engine);
    CHECK(same(take[0], take[2], 2 * L));
    for (int k = 0; k < 3; ++k)
        free(take[k]);
}

/* Noise is only there while the band plays; before and after there is true silence. */
static void check_stopped(uint8_t engine)
{
    sc_song s;
    band(&s, SC_BAND_STYLE_funk, engine, false);
    set_medium(&s, 100);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s.seats[i].muted = 1;
    test_engine t = te_make(RATE, 512u);
    te_post_song(&t, &s);
    float *b = te_render(&t, 4096, 512);
    CHECK(buf_peak(b, 8192) == 0.0f);
    free(b);
    te_post(&t, SC_CMD_PLAY);
    b = te_render(&t, RATE, 512);
    const float loud = buf_peak(b, 2 * RATE);
    CHECK_MSG(loud > 0.0005f && loud < 0.15f * SC_OUTPUT_GAIN, "engine %u: noise peaks at %g", engine, (double)loud);
    free(b);
    te_post(&t, SC_CMD_STOP);
    b = te_render(&t, RATE, 512);
    CHECK(buf_peak(b + RATE, RATE) == 0.0f);
    free(b);
    te_free(&t);
}

/* What is heard after a stop is the same in blocks of every size: the noise alone, the noise while the
 * amount changes under it, and the end of a band. The stop falls inside a cell. */
static void check_tail(uint8_t engine)
{
    static const uint32_t block[4] = { 1024, 64, 256, 333 };
    const size_t before = 5003, after = RATE * 3 / 10;
    for (int how = 0; how < 3; ++how) {
        sc_song s, other;
        band(&s, SC_BAND_STYLE_funk, engine, false);
        set_medium(&s, 100);
        for (int i = 0; i < SC_MAX_SEATS && how < 2; ++i)
            s.seats[i].muted = 1;
        other = s;
        set_medium(&other, 60);
        float *first = NULL;
        for (int k = 0; k < 4; ++k) {
            test_engine t = te_make(RATE, 1024u);
            te_post_song(&t, &s);
            te_post(&t, SC_CMD_PLAY);
            free(te_render(&t, before, block[k]));
            te_post(&t, SC_CMD_STOP);
            if (how == 1)
                te_post_song(&t, &other);
            float *b = te_render(&t, after, block[k]);
            te_free(&t);
            if (!first) {
                first = b;
                CHECK(buf_peak(b, after) > 0.0002f);
                continue;
            }
            CHECK_MSG(same(first, b, after), "engine %u: in blocks of %u the end is another one (%d)", engine,
                      block[k], how);
            free(b);
        }
        free(first);
    }
}

/* A sine through the engine's own path while the amount, the chip and the loop change: the same for
 * every block size, untouched while off, and no step a sine of its size would not make. */
typedef void (*medium_process)(void *fx, const sc_medium_job *job);

static float *changing(void *fx, medium_process process, uint32_t block, size_t n)
{
    static const struct { size_t at; float amount; int32_t loop, anchor; uint8_t engine; } k[] = {
        { 0, 0.0f, 64000, 0, SC_ENGINE_FM },         { 5000, 1.0f, 64000, 0, SC_ENGINE_FM },
        { 30000, 1.0f, 54001, 777, SC_ENGINE_FM },   { 50000, 0.3f, 54001, 777, SC_ENGINE_WAVE },
        { 60000, 0.8f, 54001, 777, SC_ENGINE_CHIP }, { 80000, 0.0f, 54001, 777, SC_ENGINE_CHIP },
        { (size_t)-1, 0.0f, 0, 0, 0 }
    };
    float *x = malloc(n * sizeof(float));
    if (!x)
        exit(2);
    for (size_t i = 0; i < n; ++i)
        x[i] = (float)(0.3 * sin(6.283185307179586 * 220.0 * (double)i / RATE));
    int c = 0;
    for (size_t at = 0; at < n;) {
        while (k[c + 1].at <= at)
            ++c;
        size_t len = block;
        if (len > k[c + 1].at - at) len = k[c + 1].at - at;
        if (len > n - at) len = n - at;
        sc_medium_job job;
        memset(&job, 0, sizeof job);
        job.lane[SC_LANE_MID] = x + at;
        job.at = (int64_t)at;
        job.len = (uint32_t)len;
        job.loop = k[c].loop;
        job.anchor = k[c].anchor;
        job.amount = k[c].amount;
        job.engine = k[c].engine;
        process(fx, &job);
        at += len;
    }
    return x;
}

static void compare_changes(float *a, float *b, size_t n)
{
    const float plain = 0.3f * 6.2831853f * 220.0f / (float)RATE;
    float most = 0.0f;
    size_t bad = 0;
    CHECK(memcmp(a, b, n * sizeof(float)) == 0);
    for (size_t i = 1; i < n; ++i)
        most = fmaxf(most, fabsf(a[i] - a[i - 1]));
    for (size_t i = 0; i < n; ++i)
        if (i < 5000 || i > n - 5000)
            bad += a[i] != (float)(0.3 * sin(6.283185307179586 * 220.0 * (double)i / RATE));
    printf("largest step of a sine %.4f, through every change %.4f\n", (double)plain, (double)most);
    CHECK_MSG(bad == 0 && most < 1.5f * plain, "%zu samples changed while off, a step of %g", bad, (double)most);
    free(a);
    free(b);
}

static void check_promises(void)
{
    static const uint32_t rate[3] = { 48000u, 44100u, 32000u };
    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        check_off(engine);
        check_loop(engine, rate[engine % 3], engine % 2 ? 100 : 67);
        check_level(engine, 1);
        check_mono(engine);
        if (engine < SC_ENGINE_SID) /* the path is the same for all; these three differ most */
            check_prints(engine);
        check_stopped(engine);
        check_tail(engine);
        check_takes(engine);
        if (engine == SHOTS_ON)
            check_shots(engine);
    }
}

#endif /* SC_TEST_MEDIUM_H */
