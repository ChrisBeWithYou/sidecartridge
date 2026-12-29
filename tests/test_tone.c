/* TONE, a seat's filter and dirt: off touches nothing, more is darker at the same level, bass keeps
 * its root, a sweep closes over the loop, passes and prints are equal, mono stays the mono mix. */
#include "test_util.h"
#include "band_tables.h"
#include "sc_internal.h"

/* Most checks run at the lowest rate the app uses, for the time they take emulated; loops, tails
 * and settings are checked at others too. */
#define RATE 32000u

/* ---- Helpers ------------------------------------------------------------------------ */

static float *play(const sc_song *s, uint32_t rate, size_t frames, uint32_t block)
{
    test_engine t = te_make(rate, 1024u);
    te_post_song(&t, s);
    te_post(&t, SC_CMD_PLAY);
    float *b = te_render(&t, frames, block);
    te_free(&t);
    return b;
}

static bool same(const float *a, const float *b, size_t frames)
{
    return memcmp(a, b, 2 * frames * sizeof(float)) == 0;
}

static void set_tone(sc_song *s, uint8_t tone, uint8_t sweep)
{
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        s->seats[i].tone = tone;
        s->seats[i].sweep = sweep;
    }
}

/* Two bars of a full band with nothing on it but the tone asked for. */
static void band(sc_song *s, int style, uint8_t engine, uint8_t tone, uint8_t sweep)
{
    sc_song_demo(s);
    CHECK(sc_song_apply_style(s, style, 0, 1, false));
    (void)sc_song_seat_player(s, 4, SC_SEAT_SECTION, style, 1);
    s->chord_count = 2;
    s->tempo_bpm = 160.0f; /* whole frames at the test rate, so prints keep it */
    sc_song_set_engine(s, engine);
    CHECK(sc_song_apply_style_sounds(s, style));
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        s->seats[i].echo = s->seats[i].room = s->seats[i].patch.ensemble = 0;
        s->seats[i].print = 1;
    }
    set_tone(s, tone, sweep);
    sc_song_compile(s);
}

static void solo(sc_song *s, uint8_t role)
{
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s->seats[i].muted = s->seats[i].role != role;
}

static size_t loop_of(const sc_song *s, uint32_t rate) { return (size_t)sc_song_loop_frames(s, rate); }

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

/* ---- Off ----------------------------------------------------------------------------- */

static void check_off(uint8_t engine)
{
    sc_song s, off;
    band(&s, SC_BAND_STYLE_funk, engine, 0, 0);
    const size_t n = RATE;
    test_engine t = te_make(RATE, 512u);
    te_post_song(&t, &s);
    te_post(&t, SC_CMD_PLAY);
    float *plain = te_render(&t, n, 512);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        CHECK(!t.e->tone.seat[i].on);
    te_free(&t);

    off = s; /* a sweep of nothing, a song amount that takes all of it away */
    set_tone(&off, 0, 4);
    float *b = play(&off, RATE, n, 512);
    CHECK(same(plain, b, n));
    free(b);
    set_tone(&off, 80, 1);
    off.tone = -100;
    b = play(&off, RATE, n, 512);
    CHECK(same(plain, b, n));
    free(b);
    free(plain);
}

static void check_amounts(void)
{
    sc_song s, z;
    sc_song_demo(&s);
    memset(&z, 0, sizeof z);
    CHECK(s.tone == 0 && s.space == 0 && sc_song_tone_home(&s) == 0 && sc_song_tone_home(&z) == 0);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        CHECK(sc__seat_tone(&s, i) == 0.0f && sc__seat_tone(&z, i) == 0.0f);
    for (int k = 0; k < sc_style_count(); ++k) {
        s.tone = 50;
        CHECK(sc_song_apply_style(&s, k, 0, 1, false));
        CHECK(s.tone == 0);
        for (int i = 0; i < SC_MAX_SEATS; ++i)
            CHECK(s.seats[i].tone <= 100 && (s.seats[i].tone || !s.seats[i].sweep) &&
                  (!s.seats[i].tone || (s.seats[i].role != SC_SEAT_DRUMS && s.seats[i].role != SC_SEAT_BASS)));
        /* as one number: none, the style's own exactly, and more all the way up */
        const uint8_t home = sc_song_tone_home(&s);
        sc_song_set_tone(&s, home);
        CHECK(s.tone == 0);
        for (int i = 0; i < SC_MAX_SEATS; ++i)
            CHECK(sc__seat_tone(&s, i) == (float)s.seats[i].tone / 100.0f);
        float before[SC_MAX_SEATS] = { 0.0f };
        for (int a = 0; a <= 100; a += 10) {
            sc_song_set_tone(&s, (uint8_t)a);
            CHECK(a != 0 || home == 0 || s.tone == -100);
            for (int i = 0; i < SC_MAX_SEATS; ++i) {
                const float now = sc__seat_tone(&s, i);
                CHECK(now >= before[i] && now <= 1.0f && (a > 0 || now == 0.0f) && (a < 100 || now >= 0.5f));
                before[i] = now;
            }
        }
    }
    sc_song_demo(&s);
    s.seats[0].tone = 200;
    CHECK(sc__seat_tone(&s, 0) == 1.0f);
}

/* ---- What it does ---------------------------------------------------------------------- */

static double energy(const float *b, size_t from, size_t to, double *steps)
{
    double e = 0.0, d = 0.0;
    for (size_t i = from; i < to; ++i) {
        const double x = (double)b[2 * i], y = x - (double)b[2 * i - 2];
        e += x * x;
        d += y * y;
    }
    *steps = d / e; /* the higher, the brighter */
    return e;
}

/* The chords alone: darker the further up, and neither louder nor hotter. */
static void check_dark(uint8_t engine)
{
    double e[3], bright[3];
    float peak[3];
    for (int k = 0; k < 3; ++k) {
        sc_song s;
        band(&s, SC_BAND_STYLE_rock, engine, (uint8_t)(50 * k), 0);
        solo(&s, SC_SEAT_SECTION);
        const size_t n = loop_of(&s, RATE);
        float *b = play(&s, RATE, n, 512);
        e[k] = energy(b, 1, n, &bright[k]);
        peak[k] = buf_peak(b, 2 * n);
        free(b);
    }
    const double half = 10.0 * log10(e[1] / e[0]), all = 10.0 * log10(e[2] / e[0]);
    printf("engine %u: at half %+.1f dB and %.2f of the brightness, at full %+.1f and %.2f; peak %+.1f, %+.1f dB\n",
           engine, half, sqrt(bright[1] / bright[0]), all, sqrt(bright[2] / bright[0]),
           20.0 * log10((double)(peak[1] / peak[0])), 20.0 * log10((double)(peak[2] / peak[0])));
    CHECK(fabs(half) < 2.0 && fabs(all) < 3.0 && peak[1] < 1.4f * peak[0] && peak[2] < 1.4f * peak[0]);
    CHECK(bright[1] < bright[0] && /* also where there was little to take */
          bright[2] < 0.8 * bright[0]);
}

static double part_at(const float *b, size_t n, double hz)
{
    double re = 0.0, im = 0.0;
    for (size_t i = 0; i < n; ++i) {
        const double a = 6.283185307179586 * hz * (double)i / RATE;
        const double w = 0.5 - 0.5 * cos(6.283185307179586 * (double)i / (double)n);
        re += w * (double)b[2 * i] * cos(a);
        im += w * (double)b[2 * i] * sin(a);
    }
    return sqrt(re * re + im * im);
}

/* The filter never comes near a root, and all the way up a low and a high bass note keep theirs. */
static void check_bass(uint8_t engine)
{
    static const uint8_t pitch[2] = { 28, 55 };
    double root[2][2];
    for (int k = 0; k < 2; ++k) {
        sc_song s;
        sc_song_demo(&s);
        sc_song_set_engine(&s, engine);
        s.seats[SC_SEAT_BASS].tone = k ? 100 : 0;
        for (int i = 0; i < 2; ++i) {
            test_engine t = te_make(RATE, 512u);
            te_post_song(&t, &s);
            te_post_note(&t, SC_CMD_NOTE_ON, SC_SEAT_BASS, pitch[i], 50000);
            float *b = te_render(&t, RATE / 2, 512);
            root[k][i] = part_at(b + 4800, RATE / 2 - 2400, 440.0 * pow(2.0, (pitch[i] - 69) / 12.0));
            free(b);
            te_free(&t);
        }
    }
    for (int i = 0; i < 2; ++i) {
        const double lost = 20.0 * log10(root[1][i] / root[0][i]);
        printf("engine %u: root of bass note %u %+.1f dB at full\n", engine, pitch[i], lost);
        CHECK_MSG(lost > -2.0 && lost < 4.0, "engine %u bass note %u: %.1f dB", engine, pitch[i], lost);
    }

    sc_song s;
    band(&s, SC_BAND_STYLE_funk, engine, 100, 1);
    const size_t n = loop_of(&s, RATE);
    sc_tone_rack *r = malloc(sizeof *r);
    if (!r)
        exit(2);
    static const uint32_t rates[] = { 32000u, 48000u };
    for (int k = 0; k < 2; ++k) {
        sc__tone_init(r, rates[k]);
        for (int i = 0; i < SC_MAX_SEATS; ++i) {
            sc_tone_want w;
            sc__tone_want(&s, i, (int64_t)n, 0, &w);
            for (int32_t pos = 0; pos < (int32_t)n; pos += 4001) {
                const float hz = sc__tone_cutoff(r, &w, pos);
                CHECK(hz >= sc__tone_floor(s.seats[i].role) && hz <= 0.43f * (float)rates[k]);
            }
        }
    }
    CHECK(sc__tone_floor(SC_SEAT_BASS) >= 440.0f);
    free(r);
}

/* A whole number of openings per loop, no seam, and open in between. */
static void check_sweep(void)
{
    sc_song s;
    band(&s, SC_BAND_STYLE_disco, SC_ENGINE_WAVE, 100, 1);
    s.chords[1].length_16ths = 11;
    s.tempo_bpm = 97.3f;
    sc_song_compile(&s);
    const int32_t n = (int32_t)loop_of(&s, RATE);
    sc_tone_rack *r = malloc(sizeof *r);
    if (!r)
        exit(2);
    sc__tone_init(r, RATE);
    static const struct { uint8_t bars; int32_t cycles; } k[] = { { 1, 2 }, { 2, 1 }, { 4, 1 }, { 32, 1 }, { 0, 0 } };
    for (int i = 0; i < 5; ++i) {
        sc_tone_want w;
        s.seats[0].sweep = k[i].bars;
        sc__tone_want(&s, 0, n, 12345678901, &w);
        CHECK(w.cycles == k[i].cycles && w.loop == n && w.anchor == (int32_t)(12345678901 % n));
        float lo = 1.0e9f, hi = 0.0f, last = sc__tone_cutoff(r, &w, n - 32), jump = 0.0f;
        for (int32_t pos = 0; pos < n; pos += 32) {
            const float hz = sc__tone_cutoff(r, &w, pos);
            jump = fmaxf(jump, fabsf(hz - last) / last);
            last = hz;
            lo = fminf(lo, hz);
            hi = fmaxf(hi, hz);
        }
        CHECK_MSG(jump < 0.02f, "sweep of %u bars: a step of %.3f", k[i].bars, (double)jump);
        CHECK(lo == sc__tone_cutoff(r, &w, 0) && (k[i].bars ? hi > 5.0f * lo : hi == lo));
    }
    free(r);
}

/* ---- Loops, prints, mono ------------------------------------------------------------------ */

/* Everything on: the last pass is the one before on each channel, and the block size is nobody's business. */
static void check_loop(uint8_t engine, uint32_t rate)
{
    sc_song s;
    band(&s, SC_BAND_STYLE_synthwave, engine, 100, 1);
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        s.seats[i].echo = s.seats[i].role == SC_SEAT_BASS ? 0 : 60;
        s.seats[i].room = 60;
        s.seats[i].patch.ensemble = 80;
    }
    s.tempo_bpm = 173.3f;
    s.chords[1].length_16ths = 13;
    sc_song_compile(&s);
    const size_t L = loop_of(&s, rate);
    float *a = play(&s, rate, 4 * L, 256), *b = play(&s, rate, 2 * L, 61);
    CHECK_MSG(same(a, b, 2 * L), "engine %u: depends on the block size", engine);
    CHECK_MSG(same(a + 4 * L, a + 6 * L, L), "engine %u at %u Hz: the passes differ", engine, rate);
    CHECK(buf_finite(a, 6 * L) && buf_peak(a, 6 * L) > 0.05f);
    free(a);
    free(b);
}

/* The sum of the channels is the render at width 0, however hard the seats are driven. */
static void check_mono(uint8_t engine)
{
    sc_song s;
    band(&s, SC_BAND_STYLE_city_pop, engine, 100, 2);
    s.width = 100;
    const size_t n = loop_of(&s, RATE);
    float *wide = play(&s, RATE, n, 512);
    s.width = 0;
    float *mono = play(&s, RATE, n, 512);
    float off = 0.0f, side = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        off = fmaxf(off, fabsf(0.5f * (wide[2 * i] + wide[2 * i + 1]) - mono[2 * i]));
        side = fmaxf(side, fabsf(wide[2 * i] - wide[2 * i + 1]));
    }
    CHECK_MSG(off < 1.0e-6f && side > 0.01f, "engine %u: the mono sum is off by %g", engine, (double)off);
    free(wide);
    free(mono);
}

/* A file, a live print and playback are the same samples; stems add up; one-shots have it too. */
static void check_prints(uint8_t engine)
{
    sc_song s;
    sc_print p;
    sc_print_plan plan;
    band(&s, SC_BAND_STYLE_soul, engine, 80, 2);
    sc_print_default(&p);
    for (int clean = 0; clean < 2; ++clean) {
        p.start = clean ? SC_PRINT_START_CLEAN : SC_PRINT_START_WRAP;
        CHECK(sc_print_plan_make(&s, &p, RATE, &plan));
        const size_t L = (size_t)plan.frames, pre = (size_t)plan.preroll_frames;
        sheet file = file_print(&s, &p, RATE);
        if (!clean) {
            float *heard = play(&s, RATE, 2 * L, 512);
            CHECK_MSG(file.n == L && same(heard + 2 * L, file.x, L), "engine %u: not what was heard", engine);
            free(heard);
        }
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
        if (!clean) {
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
            CHECK_MSG(worst < 1.0e-6f, "engine %u: the stems are off by %g", engine, (double)worst);
            free(sum);
        }
        free(file.x);
    }

    sc_song dry = s;
    set_tone(&dry, 0, 0);
    s.tone = 60;
    for (uint8_t kind = 0; kind < SC_SHOTS_COUNT; ++kind) {
        sc_shots_plan sp;
        CHECK(sc_shots_plan_make(&s, kind, 32000u, &sp));
        sheet a = sheet_make((size_t)sp.frames), b = sheet_make((size_t)sp.frames);
        test_engine t = te_make(32000u, 256u);
        CHECK(sc_shots_render(t.e, &s, kind, take_in, &a) == sp.frames);
        CHECK(sc_shots_render(t.e, &dry, kind, take_in, &b) == sp.frames);
        CHECK_MSG(!same(a.x, b.x, a.n), "engine %u: one-shots without tone", engine);
        CHECK(fabsf(buf_peak_mono(a.x, a.n) - 0.6f) < 0.02f);
        /* a sweep stands still, so the same print without one is the same */
        sc_song other = s;
        for (int i = 0; i < SC_MAX_SEATS; ++i)
            other.seats[i].sweep = 0;
        b.n = 0;
        CHECK(sc_shots_render(t.e, &other, kind, take_in, &b) == sp.frames && same(a.x, b.x, a.n));
        te_free(&t);
        free(a.x);
        free(b.x);
    }
}

/* ---- Changes ------------------------------------------------------------------------------------ */

/* A sine through one seat while everything about it changes. */
static float *changing(uint32_t block, size_t n)
{
    static const struct { size_t at; float amount; int32_t loop, anchor, cycles; uint8_t engine; } k[] = {
        { 0, 0.0f, 0, 0, 0, SC_ENGINE_FM },              { 5000, 1.0f, 30000, 0, 0, SC_ENGINE_FM },
        { 12000, 1.0f, 30000, 0, 3, SC_ENGINE_FM },      { 20000, 1.0f, 27001, 777, 3, SC_ENGINE_FM },
        { 26000, 0.3f, 27001, 777, 0, SC_ENGINE_FM },    { 32000, 0.8f, 27001, 777, 0, SC_ENGINE_WAVE },
        { 40000, 0.8f, 27001, 777, 0, SC_ENGINE_CHIP },  { 46000, 0.0f, 0, 0, 0, SC_ENGINE_CHIP },
        { (size_t)-1, 0.0f, 0, 0, 0, 0 }
    };
    sc_tone_rack *r = malloc(sizeof *r);
    float *x = malloc(n * sizeof(float));
    if (!r || !x)
        exit(2);
    sc__tone_init(r, RATE);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        r->seat[i].fresh = 0; /* sounding already */
    for (size_t i = 0; i < n; ++i)
        x[i] = (float)(0.4 * sin(6.283185307179586 * 220.0 * (double)i / RATE));
    int c = 0;
    for (size_t at = 0; at < n;) {
        while (k[c + 1].at <= at)
            ++c;
        size_t len = block;
        if (len > k[c + 1].at - at) len = k[c + 1].at - at;
        if (len > n - at) len = n - at;
        const sc_tone_want w = { k[c].amount, k[c].loop, k[c].anchor, k[c].cycles, k[c].engine, SC_SEAT_LEAD };
        float *const lane[SC_TONE_LANES] = { x + at, NULL, NULL };
        sc__tone_process(r, 2, &w, (int64_t)at, lane, (uint32_t)len);
        at += len;
    }
    CHECK(!r->seat[2].on);
    free(r);
    return x;
}

static void check_changes(void)
{
    const size_t n = 50000;
    float *a = changing(256, n), *b = changing(37, n), most = 0.0f;
    CHECK(memcmp(a, b, n * sizeof(float)) == 0);
    for (size_t i = 1; i < n; ++i)
        most = fmaxf(most, fabsf(a[i] - a[i - 1]));
    const float plain = 0.4f * 6.2831853f * 220.0f / (float)RATE;
    size_t bad = 0;
    for (size_t i = 0; i < n; ++i)
        if (i < 5000 || i > 48000)
            bad += a[i] != (float)(0.4 * sin(6.283185307179586 * 220.0 * (double)i / RATE));
    printf("largest step of a sine %.4f, through every change %.4f\n", (double)plain, (double)most);
    CHECK_MSG(bad == 0 && most < 4.0f * plain, "%zu samples changed while off, a step of %g", bad, (double)most);
    free(a);
    free(b);
}

/* A song without one of the seats and then one that has it again: where that seat's filter, and what its chip has
 * at the way out, stand when it comes back does not depend on the block. `away`: the chip of the song without it. */
static void test_seat_leaves(uint8_t engine, uint8_t away, uint8_t hardware, uint8_t tone)
{
    sc_song s[3];
    band(&s[0], 0, engine, tone, tone ? 4 : 0);
    band(&s[1], 0, away, tone ? 80 : 0, tone ? 2 : 0);
    s[0].hardware = s[1].hardware = hardware;
    s[1].seats[4].enabled = 0;
    s[2] = s[0];
    const size_t two_bars = loop_of(&s[0], RATE);
    static const uint32_t blocks[] = { 256, 64, 37, 1024 };
    float *a[4];
    for (int b = 0; b < 4; ++b) {
        test_engine t = te_make(RATE, 1024u);
        a[b] = malloc(8 * two_bars * sizeof(float));
        if (!a[b]) exit(2);
        te_post_song(&t, &s[0]);
        te_post(&t, SC_CMD_PLAY);
        for (int k = 0; k < 4; ++k) {
            float *part = te_render(&t, two_bars, blocks[b]);
            memcpy(a[b] + 2 * two_bars * (size_t)k, part, 2 * two_bars * sizeof(float));
            free(part);
            if (k == 1 && !tone) /* and it does come to rest */
                CHECK_MSG(t.e->mix[4].at_rest, "chip %d, hardware %d", engine, hardware);
            if (k < 2)
                te_post_song(&t, &s[k + 1]);
        }
        te_free(&t);
        CHECK_MSG(same(a[0], a[b], 4 * two_bars), "chip %d, then %d, hardware %d, tone %d: blocks of %u", engine, away,
                  hardware, tone, blocks[b]);
    }
    for (int b = 0; b < 4; ++b) free(a[b]);
}

int main(void)
{
    test_seat_leaves(SC_ENGINE_CHIP, SC_ENGINE_FM, 0, 60);
    for (uint8_t e = 0; e < SC_ENGINE_COUNT; ++e)
        for (uint8_t hardware = 0; hardware < 2; ++hardware)
            test_seat_leaves(e, e, hardware, 0);
    check_amounts();
    check_sweep();
    check_changes();
    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        static const uint32_t rate[3] = { 48000u, 44100u, 32000u };
        check_off(engine);
        check_dark(engine);
        check_bass(engine);
        check_loop(engine, rate[engine % 3]);
        check_mono(engine);
        check_prints(engine);
    }
    return test_finish("test_tone");
}
