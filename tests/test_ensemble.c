/* The ensemble: off touches nothing, on thickens without a level jump, equal loop passes, no
 * dependence on block size, no clicks when it changes, prints, stems, never on bass and drums. */
#include "test_util.h"
#include "sc_internal.h"

/* Most checks run at the lowest rate the app uses, for the time they take emulated; the loop checks
 * and the platform's tests run at 48000 too. */
#define RATE 32000u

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
    CHECK(n == b.n && n > 0);
    te_free(&t);
    return b;
}

static size_t first_diff(const float *a, const float *b, size_t frames)
{
    for (size_t i = 0; i < 2 * frames; ++i)
        if (a[i] != b[i]) return i / 2;
    return (size_t)-1;
}
#define SAME(a, b, n) (first_diff((a), (b), (n)) == (size_t)-1)

static double rms(const float *b, size_t from, size_t to)
{
    double e = 0.0;
    for (size_t i = from; i < to; ++i)
        e += (double)b[2 * i] * (double)b[2 * i];
    return sqrt(e / (double)(to - from));
}

static int style_id(const char *id)
{
    for (int i = 0; i < sc_style_count(); ++i)
        if (!strcmp(id, sc_style_id(i))) return i;
    return -1;
}

static void set_ensemble(sc_song *s, uint8_t amount) /* bass and drums are asked too */
{
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s->seats[i].patch.ensemble = amount;
}

/* Two bars of a style's band with a section in it, dry of echo. Short, because every test runs
 * emulated for the handheld too. */
static void band(sc_song *s, const char *style, float bpm, uint8_t engine, uint8_t amount)
{
    sc_song_demo(s);
    CHECK(sc_song_apply_style(s, style_id(style), 0, 1, false));
    CHECK(sc_song_seat_player(s, SC_SEAT_SECTION, SC_SEAT_SECTION, style_id(style), 1));
    s->seats[SC_SEAT_ARP].enabled = 0;
    s->tempo_bpm = bpm;
    s->chord_count = 2;
    sc_song_set_engine(s, engine);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s->seats[i].echo = 0;
    set_ensemble(s, amount);
}

static void solo(sc_song *s, int seat)
{
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s->seats[i].muted = i != seat;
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

/* ---- Off, and who gets it -------------------------------------------------------------- */

static void check_off(void)
{
    sc_song s, z;
    sc_song_demo(&s);
    memset(&z, 0, sizeof z);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        CHECK(s.seats[i].patch.ensemble == 0 && z.seats[i].patch.ensemble == 0);
    for (int k = 0; k < sc_style_count(); ++k) {
        CHECK(sc_song_apply_style(&s, k, 0, 1, false));
        for (int i = 0; i < SC_MAX_SEATS; ++i) {
            const uint8_t role = s.seats[i].role, amount = s.seats[i].patch.ensemble;
            CHECK(amount <= 100 && (amount == 0 || role == SC_SEAT_SECTION || role == SC_SEAT_CHORDS));
        }
    }
    /* A style without it switches off what the style before had on. */
    CHECK(sc_song_apply_style(&s, style_id("synthwave"), 0, 1, false));
    CHECK(s.seats[SC_SEAT_SECTION].patch.ensemble > 0);
    CHECK(sc_song_apply_style(&s, style_id("rock"), 0, 1, false));
    CHECK(s.seats[SC_SEAT_SECTION].patch.ensemble == 0 && s.seats[SC_SEAT_CHORDS].patch.ensemble == 0);

    static const bool has[SC_ENGINE_COUNT][SC_SEAT_ROLE_COUNT] = {
        /* chords, bass, arp, lead, section, drums */
        [SC_ENGINE_CHIP] = { false, false, false, false, true, false },
        [SC_ENGINE_FM] = { true, false, true, true, true, false },
        [SC_ENGINE_WAVE] = { false, false, false, false, true, false },
        [SC_ENGINE_SID] = { false, false, false, false, true, false },
        [SC_ENGINE_QUAD] = { false, false, false, false, true, false },
        [SC_ENGINE_SAMPLER] = { false, false, false, false, true, false },
        [SC_ENGINE_DISC] = { false, false, false, false, true, false },
        [SC_ENGINE_OPL] = { false, false, false, false, true, false },
        [SC_ENGINE_CART] = { false, false, false, false, true, false }
    };
    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine)
        for (uint8_t role = 0; role < SC_SEAT_ROLE_COUNT; ++role) {
            sc_seat st;
            sc_seat_default(&st, role);
            st.patch.engine = engine;
            CHECK(sc__ens_voicing(&st) == 0);
            st.patch.ensemble = 255;
            CHECK((sc__ens_voicing(&st) != 0) == has[engine][role]);
        }

    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        /* Off: no seat is ever switched on and no line used. */
        band(&s, "soul", 97.3f, engine, 0);
        test_engine t = te_make(RATE, 512u);
        te_post_song(&t, &s);
        te_post(&t, SC_CMD_PLAY);
        free(te_render(&t, RATE, 512));
        for (int i = 0; i < SC_MAX_SEATS; ++i)
            CHECK(!t.e->ens.seat[i].on && t.e->ens.seat[i].pos == 0);
        te_free(&t);

        /* Bass and drums, asked for all of it: the same samples. */
        for (int k = 0; k < 2; ++k) {
            const uint8_t role = k ? SC_SEAT_DRUMS : SC_SEAT_BASS;
            float *b[2];
            for (int on = 0; on < 2; ++on) {
                band(&s, "soul", 97.3f, engine, on ? 100 : 0);
                solo(&s, sc_song_find_seat(&s, role));
                b[on] = play(&s, RATE, 2 * RATE, 512);
            }
            CHECK_MSG(SAME(b[0], b[1], 2 * RATE) && buf_peak(b[0], 4 * RATE) > 0.01f,
                      "engine %u role %u", engine, role);
            free(b[0]);
            free(b[1]);
        }
    }
}

/* ---- What it does ------------------------------------------------------------------------ */

/* Steady sines through a voicing for eight seconds, measured period by period: how far level and
 * pitch move. The level has to move, or it would only be a filter; the pitch must not bend far
 * enough to be heard as vibrato. */
static void check_sway(uint8_t engine, uint8_t role, uint8_t amount)
{
    static const int hz[] = { 120, 240, 480, 960, 1920 };
    sc_ens_rack *r = malloc(sizeof *r);
    float *mem = malloc(sc__ens_floats(RATE) * sizeof(float));
    if (!r || !mem) exit(2);
    double low = 0.0, high = 0.0, moved = 1e30, power = 0.0, bend_sum = 0.0;
    int bends = 0;
    for (int f = 0; f < 5; ++f) {
        sc_seat st;
        sc_ens_want w;
        sc_seat_default(&st, role);
        st.patch.engine = engine;
        st.patch.ensemble = amount;
        sc__ens_init(r, mem, RATE);
        sc__ens_want(&st, 8 * (int64_t)RATE, 0, &w);
        const int period = (int)RATE / hz[f];
        float si[RATE / 120], co[RATE / 120]; /* one period, worked out once */
        for (int i = 0; i < period; ++i) {
            si[i] = (float)sin(6.283185307179586 * (double)i / period);
            co[i] = (float)cos(6.283185307179586 * (double)i / period);
        }
        double last = 0.0, lo = 1e30, hi = -1e30;
        for (int k = 0; k < 8 * hz[f]; ++k) {
            float x[SC_ENS_BLOCK];
            double re = 0.0, im = 0.0;
            for (int done = 0; done < period;) {
                const int n = period - done < SC_ENS_BLOCK ? period - done : SC_ENS_BLOCK;
                for (int i = 0; i < n; ++i)
                    x[i] = si[done + i];
                sc__ens_process(r, 0, &w, RATE, (int64_t)k * period + done, x, NULL, (uint32_t)n);
                for (int i = 0; i < n; ++i) {
                    re += (double)x[i] * (double)si[done + i];
                    im += (double)x[i] * (double)co[done + i];
                }
                done += n;
            }
            const double level = 2.0 * sqrt(re * re + im * im) / period, phase = atan2(im, re);
            if (k > hz[f] / 10) { /* the line is full */
                double turn = phase - last;
                if (turn > 3.141592653589793) turn -= 6.283185307179586;
                if (turn < -3.141592653589793) turn += 6.283185307179586;
                const double db = 20.0 * log10(level + 1e-9);
                const double cents = 1200.0 * log2(1.0 + turn / 6.283185307179586);
                if (db < lo) lo = db;
                if (db > hi) hi = db;
                power += level * level;
                bend_sum += level * level * cents * cents;
                ++bends;
            }
            last = phase;
        }
        if (lo < low) low = lo;
        if (hi > high) high = hi;
        if (hi - lo < moved) moved = hi - lo;
    }
    const double bend = sqrt(bend_sum / power), db = 10.0 * log10(power / bends);
    printf("engine %u role %u at %u: sines from %.1f to %+.1f dB (%+.2f on average), at least %.1f dB"
           " of movement each, pitch off by %.1f cents RMS\n", engine, role, amount, low, high, db,
           moved, bend);
    CHECK_MSG(moved > 0.3 && high < 6.0 && fabs(db) < 1.5 && bend < 12.0,
              "engine %u role %u at %u", engine, role, amount);
    free(mem);
    free(r);
}

static void check_sound(uint8_t engine)
{
    /* The section alone in a style, and a held chord, dry and wet. */
    float *b[3];
    static const uint8_t amount[3] = { 0, 60, 100 };
    sc_song s;
    size_t n = 0;
    for (int k = 0; k < 3; ++k) {
        band(&s, "synthwave", 164.0f, engine, amount[k]);
        solo(&s, SC_SEAT_SECTION);
        n = (size_t)sc_song_loop_frames(&s, RATE);
        b[k] = play(&s, RATE, 2 * n, 512);
    }
    const double dry = rms(b[0], n, 2 * n);
    printf("engine %u section in a style: dry RMS %.4f, peak %.4f;", engine, dry,
           (double)buf_peak(b[0], 4 * n));
    for (int k = 1; k < 3; ++k) {
        const double db = 20.0 * log10(rms(b[k], n, 2 * n) / dry);
        const double pk = 20.0 * log10((double)buf_peak(b[k], 4 * n) / (double)buf_peak(b[0], 4 * n));
        printf("  at %u: %+.2f dB, peak %+.2f dB", amount[k], db, pk);
        CHECK_MSG(fabs(db) < 1.5 && pk < 4.0, "engine %u at %u: %.2f dB, peak %.2f", engine,
                  amount[k], db, pk);
        CHECK(!SAME(b[0] + 2 * n, b[k] + 2 * n, n));
    }
    printf("\n");
    for (int k = 0; k < 3; ++k)
        free(b[k]);
}

/* ---- Loops, blocks ------------------------------------------------------------------------ */

static void check_loop(const sc_song *s, uint32_t rate, const char *what)
{
    static const uint32_t blocks[] = { 1u, 64u, 333u, 1024u };
    static int turn; /* two of the blocks each time: every one comes round on every engine */
    const size_t L = (size_t)sc_song_loop_frames(s, rate);
    const size_t n = L > rate / 4u ? 4 * L : 40 * L; /* a tiny loop: several passes ring at once */
    float *b = play(s, rate, n, 256);
    CHECK_MSG(SAME(b + 2 * (n - 2 * L), b + 2 * (n - L), L), "%s: the last passes differ at %zu",
              what, first_diff(b + 2 * (n - 2 * L), b + 2 * (n - L), L));
    CHECK(buf_finite(b, 2 * n) && buf_peak(b, 2 * n) > 0.01f);
    const size_t m = n < 2 * L ? n : 2 * L;
    for (int j = 0; j < 2; ++j, ++turn) {
        const int i = turn % 4;
        const size_t k = blocks[i] == 1u && m > rate / 2u ? rate / 2u : m; /* slow: half a second */
        float *x = play(s, rate, k, blocks[i]);
        CHECK_MSG(SAME(b, x, k), "%s: block %u differs at %zu", what, blocks[i], first_diff(b, x, k));
        free(x);
    }
    free(b);
}

/* ---- Changes -------------------------------------------------------------------------------- */

/* A sine through one seat's ensemble while everything about it changes. Returns the largest step
 * from one sample to the next. */
static float sweep(uint32_t block, uint8_t engine, float *out, size_t n)
{
    sc_ens_rack *r = malloc(sizeof *r);
    float *mem = malloc(sc__ens_floats(RATE) * sizeof(float));
    if (!r || !mem) exit(2);
    memset(mem, 0x55, sc__ens_floats(RATE) * sizeof(float)); /* it must not rely on zeros */
    sc__ens_init(r, mem, RATE);
    static const struct { size_t at; uint8_t amount; int32_t loop, origin; } k[] = {
        { 0, 0, 96000, 0 },          /* off, sounding */
        { 9000, 100, 96000, 0 },     /* on */
        { 30000, 100, 88000, 1234 }, /* another tempo */
        { 30300, 100, 70001, 5000 }, /* and another before the first change is over */
        { 50000, 40, 70001, 5000 },
        { 60000, 40, 70001, 41000 }, /* starts over */
        { 70000, 0, 70001, 41000 },
        { 70400, 100, 70001, 41000 },/* on again before it is quite off */
        { 90000, 0, 70001, 41000 },
        { 110000, 80, 3000, 77 },    /* a tiny loop */
        { (size_t)-1, 0, 0, 0 }
    };
    sc_seat st;
    sc_seat_default(&st, SC_SEAT_SECTION);
    st.patch.engine = engine;
    float x[SC_ENS_BLOCK], most = 0.0f, before = 0.0f;
    int c = 0;
    for (size_t at = 0; at < n;) {
        if (at == 0) { /* the seat is sounding: nothing is taken at once */
            for (int i = 0; i < SC_MAX_SEATS; ++i)
                r->seat[i].fresh = 0;
        }
        while (k[c + 1].at <= at)
            ++c;
        size_t len = block;
        if (len > k[c + 1].at - at) len = k[c + 1].at - at;
        if (len > n - at) len = n - at;
        for (size_t i = 0; i < len; ++i)
            x[i] = (float)(0.5 * sin(6.283185307179586 * 220.0 * (double)(at + i) / RATE));
        sc_ens_want w;
        st.patch.ensemble = k[c].amount;
        sc__ens_want(&st, k[c].loop, k[c].origin, &w);
        sc__ens_process(r, 3, &w, RATE, (int64_t)at, x, NULL, (uint32_t)len);
        for (size_t i = 0; i < len; ++i) {
            out[at + i] = x[i];
            most = fmaxf(most, fabsf(x[i] - before));
            before = x[i];
        }
        at += len;
    }
    CHECK(r->seat[0].pos == 0); /* the others were left alone */
    free(mem);
    free(r);
    return most;
}

static void check_changes(void)
{
    const size_t n = 150000;
    float *a = malloc(n * sizeof(float)), *b = malloc(n * sizeof(float));
    if (!a || !b) exit(2);
    const float plain = 0.5f * 6.2831853f * 220.0f / (float)RATE;
    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        const float most = sweep(256, engine, a, n);
        printf("engine %u: largest step of a sine %.4f, through every change %.4f\n", engine,
               (double)plain, (double)most);
        /* every tap in step would give dry + 3 wet = 1.95 */
        CHECK_MSG(most < 2.0f * plain, "engine %u: a step of %.4f", engine, (double)most);
        static const uint32_t blocks[] = { 1u, 77u, 200u };
        for (int i = 0; i < 3; ++i) {
            (void)sweep(blocks[i], engine, b, n);
            size_t at = 0;
            while (at < n && a[at] == b[at]) ++at;
            CHECK_MSG(at == n, "engine %u: block %u differs at %zu", engine, blocks[i], at);
        }
        /* off again it passes the sine as it was */
        for (size_t i = 92000; i < 110000; ++i)
            if (a[i] != (float)(0.5 * sin(6.283185307179586 * 220.0 * (double)i / RATE))) {
                CHECK_MSG(false, "engine %u: not off at %zu", engine, i);
                break;
            }
    }
    free(a);
    free(b);

    /* The same in the engine: a held FM lead while songs arrive at bar lines. */
    sc_song h[4];
    for (int k = 0; k < 4; ++k) {
        sc_song_demo(&h[k]);
        sc_song_set_engine(&h[k], SC_ENGINE_FM);
        h[k].tempo_bpm = k < 3 ? 120.0f : 131.0f;
        for (int i = 0; i < SC_MAX_SEATS; ++i)
            h[k].seats[i].level = 0.0f;
        h[k].seats[SC_SEAT_LEAD].muted = 0;
        h[k].seats[SC_SEAT_LEAD].level = 0.3f;
        h[k].seats[SC_SEAT_LEAD].patch.ensemble = k == 0 ? 0 : k == 1 ? 80 : k == 2 ? 20 : 80;
    }
    float step[3] = { 0.0f, 0.0f, 0.0f };
    for (int run = 0; run < 3; ++run) { /* dry, wet, changing */
        test_engine t = te_make(RATE, 512u);
        te_post_song(&t, &h[run == 1]);
        te_post(&t, SC_CMD_PLAY);
        te_post_note(&t, SC_CMD_NOTE_ON, SC_SEAT_LEAD, 57, 60000);
        free(te_render(&t, 24000, 512));
        float before = 0.0f;
        bool any = false;
        static const int order[] = { 1, 2, 3, 0 };
        for (int k = 0; k < 4; ++k) {
            if (run == 2) te_post_song(&t, &h[order[k]]);
            float *x = te_render(&t, 96000, 512);
            for (size_t i = 0; i < 96000; ++i) {
                if (any) step[run] = fmaxf(step[run], fabsf(x[2 * i] - before));
                before = x[2 * i];
                any = true;
            }
            free(x);
        }
        sc_stats st;
        sc_engine_stats(t.e, &st);
        CHECK(st.song_serial == (run == 2 ? 5u : 1u));
        te_free(&t);
    }
    printf("held lead, largest step: dry %.4f, wet %.4f, changing at bar lines %.4f\n",
           (double)step[0], (double)step[1], (double)step[2]);
    CHECK(step[0] > 0.0f && step[2] < 1.35f * fmaxf(step[0], step[1]));
}

/* After stop the seat falls silent for good. */
static void check_stop(void)
{
    sc_song s;
    band(&s, "synthwave", 120.0f, SC_ENGINE_WAVE, 100);
    test_engine t = te_make(RATE, 512u);
    te_post_song(&t, &s);
    te_post(&t, SC_CMD_PLAY);
    free(te_render(&t, RATE, 512));
    CHECK(sc__ens_ringing(&t.e->ens));
    te_post(&t, SC_CMD_STOP);
    free(te_render(&t, 6 * RATE, 512));
    float *b = te_render(&t, RATE, 512);
    CHECK(buf_peak(b, 2 * RATE) == 0.0f && !sc__ens_ringing(&t.e->ens));
    free(b);
    te_free(&t);
}

/* ---- Prints ----------------------------------------------------------------------------------- */

static void post_print(test_engine *t, const sc_print *p)
{
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_PRINT;
    c.u.print = *p;
    CHECK(sc_engine_post(t->e, &c));
}

static void check_print(const sc_song *s, uint32_t rate, uint8_t start, uint8_t end, const char *what)
{
    sc_print p;
    sc_print_plan q;
    sc_print_default(&p);
    const size_t loops = start == SC_PRINT_START_WRAP ? 2 : 3;
    p.loops = (uint8_t)loops;
    p.start = start;
    p.end = end;
    p.drums = SC_PRINT_DRUMS_ON;
    CHECK(sc_print_plan_make(s, &p, rate, &q));
    const size_t L = (size_t)q.loop_frames, D = (size_t)q.preroll_frames;
    take_buf b = file_print(rate, s, &p);
    CHECK(end == SC_PRINT_END_STOP ? b.n == loops * L : b.n > loops * L);
    if (start == SC_PRINT_START_WRAP)
        CHECK_MSG(SAME(b.x, b.x + 2 * L, L), "%s: loop 1 != 2 at %zu", what,
                  first_diff(b.x, b.x + 2 * L, L));
    else
        CHECK_MSG(SAME(b.x + 2 * L, b.x + 4 * L, L), "%s: loop 2 != 3", what);

    static const uint32_t blocks[] = { 64u, 256u, 333u };
    static int turn;
    { /* live, after another song with an ensemble of its own */
        const int i = turn++ % 3;
        test_engine t = te_make(rate, 512u);
        sc_song other;
        band(&other, "disco", 101.0f, SC_ENGINE_FM, 100);
        te_post_song(&t, &other);
        te_post(&t, SC_CMD_PLAY);
        free(te_render(&t, 24000, blocks[i]));
        te_post_song(&t, s);
        post_print(&t, &p);
        const size_t fade = rate / 200;
        float *l = te_render(&t, fade + D + b.n + 1000, blocks[i]);
        CHECK(buf_peak(l + 2 * fade, 2 * D) == 0.0f);
        CHECK_MSG(SAME(l + 2 * (fade + D), b.x, b.n), "%s block %u: live differs at %zu of %zu", what,
                  blocks[i], first_diff(l + 2 * (fade + D), b.x, b.n), b.n);
        CHECK(buf_peak(l + 2 * (fade + D + b.n), 2000) == 0.0f);
        free(l);
        te_free(&t);
    }
    free(b.x);
}

/* What is heard is what is printed: a tempo that fits needs no change, and the second pass of
 * plain playback is the print. */
static void check_playback(uint8_t engine)
{
    sc_song s;
    sc_print p;
    sc_print_plan q;
    band(&s, "synthwave", 160.0f, engine, 60);
    s.chord_count = 1;
    sc_song_compile(&s);
    sc_print_default(&p);
    p.drums = SC_PRINT_DRUMS_ON;
    CHECK(sc_print_plan_make(&s, &p, RATE, &q) && q.tempo_bpm == 160.0f);
    const size_t L = (size_t)q.loop_frames;
    take_buf b = file_print(RATE, &s, &p);
    float *a = play(&s, RATE, 2 * L, 512);
    CHECK(b.n == L && SAME(a + 2 * L, b.x, L));
    free(a);
    free(b.x);
}

/* One-shots have the ensemble where the loop would: not on drums. The sway starts with every slice, so
 * the same chord, struck twice in one print, is the same twice. */
static void check_shots(void)
{
    sc_song s, dry;
    band(&s, "soul", 90.0f, SC_ENGINE_FM, 100);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s.seats[i].room = 0;
    dry = s;
    set_ensemble(&dry, 0);
    for (uint8_t kind = 0; kind < SC_SHOTS_COUNT; ++kind) {
        take_buf a = { NULL, 0, 0 }, b = { NULL, 0, 0 }, c = { NULL, 0, 0 };
        sc_shots_plan p, q;
        CHECK(sc_shots_plan_make(&s, kind, RATE, &p));
        CHECK(sc_shots_plan_make(&dry, kind, RATE, &q));
        test_engine t = te_make(RATE, 256u);
        CHECK(sc_shots_render(t.e, &s, kind, collect, &a) == p.frames);
        CHECK(sc_shots_render(t.e, &dry, kind, collect, &b) == q.frames);
        free(te_render(&t, 777, 777)); /* another moment, the same print */
        CHECK(sc_shots_render(t.e, &s, kind, collect, &c) == p.frames && SAME(a.x, c.x, a.n));
        const size_t R = (size_t)p.slice_frames, D = (size_t)q.slice_frames;
        if (kind == SC_SHOTS_DRUMS || kind == SC_SHOTS_PERC) {
            CHECK(a.n == b.n && SAME(a.x, b.x, a.n));
        } else {
            CHECK(p.slices == q.slices && R >= D + (size_t)(RATE * 0.0145) && !SAME(a.x, b.x, D));
            /* held and stab are one hit until the stab is let go: an 8th of a bar */
            const size_t again = p.slices / 2 * R;
            if (kind == SC_SHOTS_CHORDS)
                CHECK(SAME(a.x, a.x + 2 * again, (size_t)p.hit_frames / 8 - 512));
            for (size_t k = 0; k < p.slices; ++k)
                CHECK(buf_peak(a.x + 2 * (R * (k + 1) - 200), 400) < 0.0006f);
        }
        free(a.x);
        free(b.x);
        free(c.x);
        te_free(&t);
    }
}

/* With the echo on as well: stems add up to the mix, also when the limiter works, and the
 * echo repeats what the ensemble made. */
static void check_stems(uint8_t engine, float gain)
{
    sc_song s;
    sc_print p;
    sc_print_plan q;
    band(&s, "city-pop", 164.0f, engine, 80);
    s.chord_count = 1;
    sc_song_compile(&s);
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        s.seats[i].level *= gain;
        if (s.seats[i].role != SC_SEAT_BASS && s.seats[i].role != SC_SEAT_DRUMS)
            s.seats[i].echo = 60;
    }
    sc_print_default(&p);
    CHECK(sc_print_plan_make(&s, &p, RATE, &q));
    take_buf mix = file_print(RATE, &s, &p);
    float *sum = calloc(mix.n * 2, sizeof(float));
    if (!sum) exit(2);
    int stems = 0;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        if (!((q.seats >> i) & 1u))
            continue;
        p.stem = (uint8_t)(1u << i);
        take_buf b = file_print(RATE, &s, &p);
        CHECK(b.n == mix.n);
        for (size_t k = 0; k < 2 * mix.n; ++k)
            sum[k] += b.x[k];
        free(b.x);
        ++stems;
    }
    float worst = 0.0f;
    for (size_t k = 0; k < 2 * mix.n; ++k)
        worst = fmaxf(worst, fabsf(sum[k] - mix.x[k]));
    printf("%d stems with echo: engine %u, gain %.0f, mix peak %.3f, worst error %.2g\n", stems,
           engine, (double)gain, (double)buf_peak(mix.x, 2 * mix.n), (double)worst);
    CHECK_MSG(stems >= 3 && worst < 1.0e-6f, "stems miss the mix by %g", (double)worst);
    free(sum);
    free(mix.x);
}

/* Likeness of two stretches of the mono mix, 1 = the same but for the level. (Left and right differ
 * on purpose: the taps and the repeats have places.) */
static double likeness(const float *a, const float *b, size_t n)
{
    double ab = 0.0, aa = 0.0, bb = 0.0;
    for (size_t i = 0; i < n; ++i) {
        const double x = (double)a[2 * i] + (double)a[2 * i + 1], y = (double)b[2 * i] + (double)b[2 * i + 1];
        ab += x * y;
        aa += x * x;
        bb += y * y;
    }
    return ab / sqrt(aa * bb);
}

/* The echo comes after the ensemble: the first repeat, which is all that wet less dry has in it
 * at first, is the thickened sound and not the plain one. */
static void check_echo_order(void)
{
    sc_song s;
    sc_echo_cfg c;
    band(&s, "synthwave", 120.0f, SC_ENGINE_WAVE, 0);
    solo(&s, SC_SEAT_SECTION);
    const size_t n = RATE;
    float *plain = play(&s, RATE, n, 512);
    set_ensemble(&s, 100);
    float *thick = play(&s, RATE, n, 512);
    s.seats[SC_SEAT_SECTION].echo = 100;
    CHECK(sc__echo_config(&s, 0xFFu, RATE, &c));
    float *all = play(&s, RATE, n, 512);
    const size_t D = (size_t)c.delay;
    CHECK(2 * D < n);
    for (size_t i = 0; i < 2 * n; ++i)
        all[i] -= thick[i];
    const double to_thick = likeness(all + 2 * D, thick, D), to_plain = likeness(all + 2 * D, plain, D);
    printf("first repeat: %.3f like the thickened sound, %.3f like the plain one\n", to_thick, to_plain);
    CHECK(to_thick > 0.95 && to_thick > to_plain + 0.02);
    free(plain);
    free(thick);
    free(all);
}

int main(void)
{
    for (uint32_t rate = 8000u; rate <= 192000u; rate += 4000u)
        printf("%s%zu", rate == 8000u ? "line bytes per seat, 8 to 192 kHz: " : " ",
               sc__ens_floats(rate) * sizeof(float) / SC_MAX_SEATS);
    const sc_config cfg = { RATE, 512u };
    printf("\nengine %zu bytes, ensemble lines %zu, ensemble state %zu\n", sc_engine_size(&cfg),
           sc__ens_floats(RATE) * sizeof(float), sizeof(sc_ens_rack));
    check_off();
    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        sc_song s;
        check_sound(engine);
        band(&s, "synthwave", 157.3f, engine, 60);
        check_loop(&s, engine % 2 ? 44100u : 48000u, "synthwave");
        band(&s, "soul", 173.0f, engine, 100);
        s.chord_count = 1;
        sc_song_compile(&s);
        check_loop(&s, 32000u, "soul, one bar");
        check_print(&s, RATE, SC_PRINT_START_WRAP, SC_PRINT_END_STOP, "soul, one bar");
        s.chords[0].length_16ths = 1;
        s.tempo_bpm = 133.0f; /* faster, the voices of so short a loop need 70 passes to find their order */
        sc_song_compile(&s);
        check_loop(&s, 48000u, "soul, one 16th");
        band(&s, "city-pop", 157.0f, engine, 60);
        s.chords[1].length_16ths = 12;
        s.chords[0].push = SC_PUSH_8TH; /* held across the loop point */
        for (int i = 0; i < SC_MAX_SEATS; ++i)
            s.seats[i].echo = s.seats[i].role == SC_SEAT_CHORDS ? 40 : 0;
        check_print(&s, 44100u, SC_PRINT_START_WRAP, SC_PRINT_END_STOP, "city-pop, odd length, echo");
        s.tempo_bpm = 117.0f; /* from silence: the echo may not reach back past a whole loop */
        check_print(&s, RATE, SC_PRINT_START_CLEAN, SC_PRINT_END_RING, "city-pop, clean, ringing");
        check_playback(engine);
        check_stems(engine, engine == SC_ENGINE_WAVE ? 5.0f : 1.0f); /* the last one into the limiter */
    }
    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        check_sway(engine, SC_SEAT_SECTION, 60);
        check_sway(engine, SC_SEAT_SECTION, 100);
    }
    check_sway(SC_ENGINE_FM, SC_SEAT_CHORDS, 45);
    check_changes();
    check_stop();
    check_shots();
    check_echo_order();
    return test_finish("test_ensemble");
}
