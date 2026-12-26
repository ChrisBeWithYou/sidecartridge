/* Hardware mode (sc_hardware.c): off and on the wavetable engine it changes nothing; on, a seat is at one
 * side or in the centre and the mono sum is as it was, the echo is one bright repeat from the other side,
 * loops and prints are exact, stems add up, and voices and characters are told in time.
 *
 *   test_hardware [all]   every style on every engine; without it (under an emulator) a sample of them */
#include "test_util.h"
#include "sc_internal.h"

#define RATE 32000u
#define OLD_CHIPS 4
static const uint8_t k_old[OLD_CHIPS] = { SC_ENGINE_CHIP, SC_ENGINE_FM, SC_ENGINE_SID, SC_ENGINE_QUAD };

typedef struct take_buf { float *x; size_t n, cap; } take_buf; /* frames */

static bool collect(void *user, const float *s, uint32_t n)
{
    take_buf *b = user;
    if (b->n + n > b->cap) {
        b->cap = (b->n + n) * 2;
        b->x = realloc(b->x, b->cap * 2 * sizeof(float));
        if (!b->x) exit(2);
    }
    memcpy(b->x + 2 * b->n, s, (size_t)n * 2 * sizeof(float));
    b->n += n;
    return true;
}

static size_t first_diff(const float *a, const float *b, size_t frames)
{
    for (size_t i = 0; i < 2 * frames; ++i)
        if (a[i] != b[i]) return i / 2;
    return (size_t)-1;
}
#define SAME(a, b, n) (first_diff((a), (b), (n)) == (size_t)-1)

static float *play(const sc_song *s, size_t frames, uint32_t block)
{
    test_engine t = te_make(RATE, 1024u);
    te_post_song(&t, s);
    te_post(&t, SC_CMD_PLAY);
    float *b = te_render(&t, frames, block);
    te_free(&t);
    return b;
}

static take_buf file_print(const sc_song *s, const sc_print *p)
{
    test_engine t = te_make(RATE, 256u);
    take_buf b = { NULL, 0, 0 };
    const uint64_t n = sc_print_render(t.e, s, p, collect, &b);
    CHECK(n == b.n && n > 0);
    te_free(&t);
    return b;
}

static take_buf shots(const sc_song *s, uint8_t kind)
{
    test_engine t = te_make(RATE, 256u);
    take_buf b = { NULL, 0, 0 };
    const uint64_t n = sc_shots_render(t.e, s, kind, collect, &b);
    CHECK(n == b.n && n > 0);
    te_free(&t);
    return b;
}

/* A full band with everything on: section, second keys, lead, drums, and all effects well up. */
static void band(sc_song *s, int style, uint8_t engine)
{
    sc_song_demo(s);
    CHECK(sc_song_apply_style(s, style, 0, SC_TIER_FULL, false));
    sc_song_set_engine(s, engine);
    CHECK(sc_song_apply_style_sounds(s, style));
    CHECK(sc_song_seat_player(s, 4, SC_SEAT_SECTION, style, SC_TIER_FULL) &&
          sc_song_seat_player(s, 5, SC_SEAT_CHORDS, style, SC_TIER_FULL));
    s->seats[SC_SEAT_LEAD].enabled = 1;
    s->seats[SC_SEAT_LEAD].muted = 0;
    s->seats[SC_SEAT_LEAD].level = 0.15f;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        s->seats[i].print = 1;
        if (s->seats[i].role != SC_SEAT_BASS && s->seats[i].role != SC_SEAT_DRUMS)
            s->seats[i].patch.ensemble = 60;
    }
    s->width = 70;
    sc_song_set_space(s, 90);
    sc_song_set_tone(s, 60);
    s->tempo_bpm = 127.3f;
    sc_song_compile(s);
}

static double worst_mono(const float *a, const float *b, size_t frames)
{
    double worst = 0.0;
    for (size_t i = 0; i < frames; ++i) {
        const double x = 0.5 * ((double)a[2 * i] + (double)a[2 * i + 1]);
        const double y = 0.5 * ((double)b[2 * i] + (double)b[2 * i + 1]);
        worst = fmax(worst, fabs(x - y));
    }
    return worst;
}

/* ---- Where it does nothing --------------------------------------------------------------- */

static void check_nothing(int step)
{
    sc_song s, on;
    int bands = 0;
    sc_song_demo(&s);
    CHECK(s.hardware == 0);
    for (int k = 0; k < sc_style_count(); k += step, ++bands) {
        s.hardware = 1;
        CHECK(sc_song_apply_style(&s, k, 0, 1, false) && s.hardware == 1); /* no style takes it away */
        /* the modern engine: the same samples, one-shots too */
        band(&s, k, SC_ENGINE_WAVE);
        on = s;
        on.hardware = 1;
        const size_t n = RATE * 4;
        float *a = play(&s, n, 256), *b = play(&on, n, 256);
        CHECK_MSG(SAME(a, b, n), "%s on wave differs at %zu", sc_style_id(k), first_diff(a, b, n));
        free(a);
        free(b);
        CHECK(sc_song_space_home(&s) == sc_song_space_home(&on) && sc_song_tone_home(&s) == sc_song_tone_home(&on));
        /* and an old chip in mono without effects: the engines do not answer to it yet. When they do,
         * this is the check that goes. */
        const uint8_t engine = k_old[k / step % OLD_CHIPS];
        band(&s, k, engine);
        s.width = 0;
        s.space = s.tone = -100;
        for (int i = 0; i < SC_MAX_SEATS; ++i)
            s.seats[i].patch.ensemble = 0;
        on = s;
        on.hardware = 1;
        a = play(&s, n, 256);
        b = play(&on, n, 256);
        CHECK_MSG(SAME(a, b, n), "%s on %u, dry and mono, differs at %zu", sc_style_id(k), engine, first_diff(a, b, n));
        free(a);
        free(b);
    }
    for (uint8_t kind = 0; kind < SC_SHOTS_COUNT; ++kind) {
        band(&s, 0, SC_ENGINE_WAVE);
        on = s;
        on.hardware = 1;
        take_buf a = shots(&s, kind), b = shots(&on, kind);
        CHECK(a.n == b.n && SAME(a.x, b.x, a.n));
        free(a.x);
        free(b.x);
    }
    printf("nothing changes: %d styles on the wavetable engine, as many dry in mono\n", bands);
}

/* ---- The stage ----------------------------------------------------------------------------- */

static void check_places(void)
{
    static const struct { int8_t pan; float want; } k[] = {
        { 0, 0.0f }, { 9, 0.0f }, { -9, 0.0f }, { 10, 1.0f }, { -10, -1.0f }, { 30, 1.0f }, { -20, -1.0f },
        { 100, 1.0f }, { -128, -1.0f } };
    static const uint8_t width[] = { 0, 1, 45, 60, 100, 255 };
    sc_song s;
    sc_place at;
    sc_song_demo(&s);
    for (size_t i = 0; i < sizeof k / sizeof k[0]; ++i)
        for (size_t w = 0; w < sizeof width; ++w)
            for (int e = 0; e < SC_ENGINE_COUNT; ++e)
                for (int role = 0; role < SC_SEAT_ROLE_COUNT; ++role) {
                    s.width = width[w];
                    s.seats[0].role = (uint8_t)role;
                    s.seats[0].pan = k[i].pan;
                    s.seats[0].spread = 80;
                    s.seats[0].patch.engine = (uint8_t)e;
                    float pan, spread;
                    sc__seat_stage(&s.seats[0], &pan, &spread);
                    s.hardware = 0;
                    sc__seat_place(&s, 0, &at);
                    CHECK(at.pan == pan && at.spread == spread && at.hard == 0.0f && at.answer == 0.0f);
                    s.hardware = 1;
                    sc__seat_place(&s, 0, &at);
                    const float share = width[w] >= 100 || width[w] == 0 ? 1.0f : (float)width[w] / 100.0f;
                    const float want = role == SC_SEAT_BASS || role == SC_SEAT_DRUMS ? 0.0f : k[i].want;
                    CHECK(fabsf(at.answer * share - (want > 0.0f ? -1.0f : 1.0f)) < 1.0e-6f);
                    if (e == SC_ENGINE_WAVE)
                        CHECK(at.pan == pan && at.spread == spread && at.hard == 0.0f);
                    else
                        CHECK(at.pan == 0.0f && at.spread == 0.0f && fabsf(at.hard * share - want) < 1.0e-6f);
                }
}

/* One player alone, dry: all in one speaker, down to the lows, at any width. */
static void check_one_side(void)
{
    for (int c = 0; c < OLD_CHIPS; ++c)
        for (int dir = -1; dir <= 1; ++dir) {
            sc_song s, mono;
            band(&s, 0, k_old[c]);
            s.hardware = 1;
            s.space = -100;
            for (int i = 0; i < SC_MAX_SEATS; ++i)
                s.seats[i].enabled = i == SC_SEAT_CHORDS;
            s.seats[SC_SEAT_CHORDS].pan = (int8_t)(25 * dir);
            s.width = c & 1 ? 100 : 45;
            mono = s;
            mono.width = 0;
            const size_t n = RATE * 3;
            float *a = play(&s, n, 256), *b = play(&mono, n, 256);
            float in[2] = { 0.0f, 0.0f }, worst = 0.0f;
            for (size_t i = 0; i < n; ++i) {
                in[0] = fmaxf(in[0], fabsf(a[2 * i]));
                in[1] = fmaxf(in[1], fabsf(a[2 * i + 1]));
                CHECK(b[2 * i] == b[2 * i + 1]);
                if (dir)
                    worst = fmaxf(worst, fabsf(a[2 * i + (dir > 0)] - 2.0f * b[2 * i]));
            }
            CHECK(in[0] + in[1] > 0.05f);
            if (dir == 0)
                CHECK_MSG(SAME(a, b, n), "engine %u: the centre is not mono", k_old[c]);
            else
                CHECK_MSG(in[dir < 0] < 1.0e-6f && worst < 2.0e-6f, "engine %u, side %d: other speaker %g, own off by %g",
                          k_old[c], dir, (double)in[dir < 0], (double)worst);
            CHECK(worst_mono(a, b, n) < 1.0e-6);
            free(a);
            free(b);
        }
}

/* The whole band: the mono sum of a wide mix is the mono mix. */
static void check_mono(int step)
{
    double worst = 0.0;
    for (int k = 0; k < sc_style_count(); k += step)
        for (int c = 0; c < OLD_CHIPS; ++c) {
            sc_song s, m;
            band(&s, k, k_old[c]);
            s.hardware = 1;
            m = s;
            m.width = 0;
            const size_t n = RATE * 3;
            float *a = play(&s, n, 256), *b = play(&m, n, 256);
            worst = fmax(worst, worst_mono(a, b, n));
            CHECK(!SAME(a, b, n) && buf_finite(a, 2 * n));
            free(a);
            free(b);
        }
    printf("mono sum against the mono mix: off by %.2g at most\n", worst);
    CHECK(worst < 1.0e-6);
}

/* ---- The echo -------------------------------------------------------------------------------- */

/* A short live note on a seat, with and without echo. The difference is the repeat, and it must be the
 * note itself, late, quieter, in the other speaker, and once. */
static void check_repeat(uint8_t engine, int8_t pan, float bpm, uint8_t swing)
{
    sc_song s;
    sc_song_demo(&s);
    sc_song_set_engine(&s, engine);
    s.hardware = 1;
    s.width = 60;
    s.tempo_bpm = bpm;
    s.swing_pct = swing;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s.seats[i].enabled = i == SC_SEAT_CHORDS;
    sc_seat *st = &s.seats[SC_SEAT_CHORDS];
    st->pan = pan;
    st->room = 100; /* none of these is heard */
    st->tone = 100;
    st->patch.ensemble = 100;
    st->echo = 40;
    sc_echo_cfg c;
    CHECK(sc__echo_config(&s, 0xFFu, RATE, &c) && c.hard && c.repeats == 1 && c.engine == engine);
    CHECK((int64_t)2 * c.delay <= (int64_t)SC_ECHO_SPAN_S * RATE && c.delay > SC_ECHO_BLOCK);
    int64_t ticks = swing >= 54 ? SC_PPQ : 3 * SC_TICKS_PER_16;
    while (sc__tick_frames(&s, RATE, ticks) > c.delay)
        ticks /= 2;
    CHECK(sc__tick_frames(&s, RATE, ticks) == c.delay);

    const size_t D = (size_t)c.delay, n = 4 * D + 4 * RATE;
    float *b[2];
    for (int k = 0; k < 2; ++k) {
        test_engine t = te_make(RATE, 1024u);
        st->echo = k ? 40 : 0;
        te_post_song(&t, &s);
        te_post_note(&t, SC_CMD_NOTE_ON, SC_SEAT_CHORDS, 60, 60000);
        float *head = te_render(&t, 1600, 160);
        te_post_note(&t, SC_CMD_NOTE_OFF, SC_SEAT_CHORDS, 60, 0);
        float *tail = te_render(&t, n - 1600, 512);
        b[k] = malloc(sizeof(float) * 2u * n);
        if (!b[k]) exit(2);
        memcpy(b[k], head, sizeof(float) * 3200u);
        memcpy(b[k] + 3200, tail, sizeof(float) * 2u * (n - 1600));
        CHECK(!sc__room_ringing(&t.e->room) && t.e->room.bank[0].size == 0 && !t.e->ens.seat[0].on);
        free(head);
        free(tail);
        te_free(&t);
    }
    const int own = pan > 0, other = !own && pan ? 1 : pan ? 0 : 1;
    const float gain = c.level * 0.40f;
    float worst = 0.0f, wrong = 0.0f, peak = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float wet = b[1][2 * i + (size_t)other] - b[0][2 * i + (size_t)other];
        const float mono = i < D ? 0.0f : 0.5f * (b[0][2 * (i - D)] + b[0][2 * (i - D) + 1]);
        worst = fmaxf(worst, fabsf(wet - 2.0f * gain * mono));
        wrong = fmaxf(wrong, fabsf(b[1][2 * i + (size_t)!other] - b[0][2 * i + (size_t)!other]));
        peak = fmaxf(peak, fabsf(wet));
    }
    CHECK_MSG(peak > 0.005f && worst < 1.0e-6f && wrong < 1.0e-6f,
              "engine %u pan %d: repeat of %g off by %g, in the wrong speaker %g", engine, pan, (double)peak,
              (double)worst, (double)wrong);
    CHECK(own != other || !pan);
    free(b[0]);
    free(b[1]);
}

static void check_echo(void)
{
    static const float bpm[] = { 20.0f, 61.0f, 118.4f, 400.0f };
    for (int c = 0; c < OLD_CHIPS; ++c)
        for (int k = 0; k < 4; ++k)
            check_repeat(k_old[c], (int8_t)(k % 3 == 0 ? 0 : k == 1 ? -20 : 30), bpm[k], k & 1 ? 62 : 50);

    /* the repeat is quieter than its note at any setting there is */
    sc_song s;
    band(&s, 0, SC_ENGINE_FM);
    s.hardware = 1;
    sc_song_set_space(&s, 100);
    sc_echo_cfg c;
    CHECK(sc__echo_config(&s, 0xFFu, RATE, &c));
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        CHECK(sc__seat_echo(&s, i) * c.level < 0.75f && sc__seat_room(&s, i) == 0.0f && sc__seat_tone(&s, i) == 0.0f);

    /* in a band of both kinds the chords' engine says which echo it is, and the modern seat keeps the rest */
    s.seats[SC_SEAT_LEAD].patch.engine = SC_ENGINE_WAVE;
    CHECK(sc__echo_config(&s, 0xFFu, RATE, &c) && c.hard);
    CHECK(sc__seat_room(&s, SC_SEAT_LEAD) > 0.0f);
    s.seats[SC_SEAT_CHORDS].patch.engine = SC_ENGINE_WAVE;
    CHECK(sc__echo_config(&s, 0xFFu, RATE, &c) && !c.hard && c.repeats > 1);

    /* SPACE is the echo alone, and what was set comes back with the switch */
    for (int k = 0; k < sc_style_count(); ++k) {
        sc_song a, b;
        band(&a, k, SC_ENGINE_CHIP);
        CHECK(sc_song_apply_style(&a, k, 0, 1, false));
        sc_song_set_engine(&a, SC_ENGINE_CHIP);
        b = a;
        b.hardware = 1;
        CHECK(sc_song_tone_home(&b) == 0 && sc_song_space_home(&b) <= sc_song_space_home(&a));
        sc_song_set_space(&b, 0);
        for (int i = 0; i < SC_MAX_SEATS; ++i)
            CHECK(sc__seat_echo(&b, i) == 0.0f);
        sc_song_set_space(&b, 100);
        CHECK(sc__seat_echo(&b, SC_SEAT_CHORDS) >= 0.5f);
        sc_song_set_space(&b, sc_song_space_home(&b));
        b.hardware = 0;
        CHECK(memcmp(&a, &b, sizeof a) == 0);
    }
}

/* ---- Loops, changes, prints --------------------------------------------------------------------- */

static void check_loops(int step)
{
    static const uint32_t blocks[] = { 64u, 333u, 1024u };
    int bands = 0;
    for (int k = 0; k < sc_style_count(); k += step)
        for (int c = 0; c < OLD_CHIPS; ++c, ++bands) {
            sc_song s;
            band(&s, k, k_old[c]);
            s.hardware = 1;
            if (k & 1)
                s.tape = s.vinyl = 50;
            const size_t L = (size_t)sc_song_loop_frames(&s, RATE);
            float *b = play(&s, 3 * L, 256);
            CHECK_MSG(SAME(b + 2 * L, b + 4 * L, L), "%s on %u: pass 2 and 3 differ at %zu", sc_style_id(k), k_old[c],
                      first_diff(b + 2 * L, b + 4 * L, L));
            float *x = play(&s, L, blocks[bands % 3]);
            CHECK_MSG(SAME(b, x, L), "%s on %u: block %u differs", sc_style_id(k), k_old[c], blocks[bands % 3]);
            free(x);
            free(b);
        }
    printf("loops: %d bands, every pass the same\n", bands);
}

/* Switched off and on at bar lines: the same however it is cut, and back where it was after it. */
static void check_switch(void)
{
    for (int c = 0; c < OLD_CHIPS; ++c) {
        sc_song off, on;
        band(&off, 5, k_old[c]);
        off.chord_count = 2; /* two bars: passes to spare */
        sc_song_compile(&off);
        on = off;
        on.hardware = 1;
        const size_t L = (size_t)sc_song_loop_frames(&off, RATE), n = 8 * L;
        const size_t at[4] = { 0, L / 4, L, n };
        const sc_song *const song[3] = { &off, &on, &off };
        static const uint32_t blocks[] = { 256u, 1u, 77u };
        float *first = NULL;
        for (int k = 0; k < 3; ++k) {
            test_engine t = te_make(RATE, 512u);
            float *out = malloc(sizeof(float) * 2u * n);
            if (!out) exit(2);
            te_post_song(&t, song[0]);
            te_post(&t, SC_CMD_PLAY);
            for (int i = 0; i < 3; ++i) {
                if (i) te_post_song(&t, song[i]);
                float *x = te_render(&t, at[i + 1] - at[i], blocks[k]);
                memcpy(out + 2 * at[i], x, sizeof(float) * 2u * (at[i + 1] - at[i]));
                free(x);
            }
            te_free(&t);
            CHECK(buf_finite(out, 2 * n));
            if (!first) {
                first = out;
                continue;
            }
            CHECK_MSG(SAME(first, out, n), "engine %u, block %u: differs at %zu", k_old[c], blocks[k],
                      first_diff(first, out, n));
            free(out);
        }
        float *plain = play(&off, n, 256);
        CHECK(!SAME(first + L, plain + L, L / 2)); /* it was heard */
        CHECK_MSG(SAME(first + 2 * 7 * L, plain + 2 * 7 * L, L), "engine %u: not back where it was, at %zu", k_old[c],
                  first_diff(first + 2 * 7 * L, plain + 2 * 7 * L, L));
        free(plain);
        free(first);
    }
}

static void check_prints(int style, uint8_t engine)
{
    sc_song s, off;
    sc_print p;
    sc_print_plan q;
    band(&s, style, engine);
    s.hardware = 1;
    off = s;
    off.hardware = 0;
    const size_t fade = RATE / 200;
    for (int end = 0; end < 3; ++end) { /* a loop cut at its end, one that rings out, chops */
        const bool chops = end == 2;
        if (chops)
            sc_print_chops(&p, 16);
        else
            sc_print_default(&p);
        p.loops = 2;
        if (!chops)
            p.end = (uint8_t)(end ? SC_PRINT_END_RING : SC_PRINT_END_STOP);
        CHECK(sc_print_plan_make(&s, &p, RATE, &q));
        const size_t L = (size_t)q.loop_frames, D = (size_t)q.preroll_frames;
        take_buf f = file_print(&s, &p);
        CHECK(f.n >= 2 * L && (end || f.n == 2 * L));
        CHECK(!chops || L % 16u == 0);
        take_buf m = file_print(&off, &p); /* the mode is in it, whatever the kind */
        CHECK(!SAME(m.x, f.x, L));
        free(m.x);
        /* chops start from silence, so only their first loop has no echo of the one before */
        CHECK_MSG(chops || SAME(f.x, f.x + 2 * L, L), "%s on %u: loops 1 and 2 of a print differ", sc_style_id(style), engine);
        /* live, after the same band played in the other mode: nothing of that is left in it */
        test_engine t = te_make(RATE, 512u);
        te_post_song(&t, &off);
        te_post(&t, SC_CMD_PLAY);
        free(te_render(&t, 40000, 333));
        te_post_song(&t, &s);
        sc_cmd c;
        memset(&c, 0, sizeof c);
        c.type = SC_CMD_PRINT;
        c.u.print = p;
        CHECK(sc_engine_post(t.e, &c));
        float *l = te_render(&t, fade + D + f.n, 333);
        CHECK_MSG(SAME(l + 2 * (fade + D), f.x, f.n), "%s on %u: the live print differs at %zu of %zu",
                  sc_style_id(style), engine, first_diff(l + 2 * (fade + D), f.x, f.n), f.n);
        free(l);
        te_free(&t);
        /* what is heard: the print is a pass of playback, at a tempo that needs no fitting */
        if (!end) {
            sc_song fit = s;
            fit.tempo_bpm = q.tempo_bpm;
            float *b = play(&fit, 3 * L, 256);
            CHECK((size_t)sc_song_loop_frames(&fit, RATE) == L);
            CHECK_MSG(SAME(b + 4 * L, f.x, L), "%s on %u: print and playback differ at %zu", sc_style_id(style), engine,
                      first_diff(b + 4 * L, f.x, L));
            free(b);
        }
        free(f.x);
    }

    /* stems */
    sc_print_default(&p);
    CHECK(sc_print_plan_make(&s, &p, RATE, &q));
    take_buf mix = file_print(&s, &p);
    float *sum = calloc(mix.n * 2, sizeof(float));
    if (!sum) exit(2);
    int count = 0;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        if (!((q.seats >> i) & 1u))
            continue;
        p.stem = (uint8_t)(1u << i);
        take_buf b = file_print(&s, &p);
        CHECK(b.n == mix.n);
        for (size_t k = 0; k < 2 * mix.n; ++k)
            sum[k] += b.x[k];
        free(b.x);
        ++count;
    }
    float worst = 0.0f;
    for (size_t k = 0; k < 2 * mix.n; ++k)
        worst = fmaxf(worst, fabsf(sum[k] - mix.x[k]));
    printf("%s on %u: %d stems add up to within %.2g\n", sc_style_id(style), engine, count, (double)worst);
    CHECK(count >= 5 && worst < 2.0e-6f);
    free(sum);
    free(mix.x);
}

/* One-shots: the repeat is in them, on its side, and slices end when it does; no other tail. */
static void check_shots(uint8_t engine)
{
    sc_song s, dry;
    sc_shots_plan u, v;
    sc_echo_cfg c;
    band(&s, 3, engine);
    s.hardware = 1;
    dry = s;
    dry.space = -100;
    CHECK(sc_shots_plan_make(&s, SC_SHOTS_CHORDS, RATE, &u));
    CHECK(sc_shots_plan_make(&dry, SC_SHOTS_CHORDS, RATE, &v));
    CHECK(sc__echo_config(&s, 1u << SC_SEAT_CHORDS, RATE, &c) && c.hard);
    CHECK(v.slice_frames == v.hit_frames); /* no room, no ensemble: a dry slice is a bar */
    CHECK(u.slice_frames >= u.hit_frames + (uint64_t)sc__echo_span(&c) &&
          u.slice_frames <= u.hit_frames + (uint64_t)sc__echo_span(&c) + u.hit_frames / 4 + 4);
    take_buf a = shots(&s, SC_SHOTS_CHORDS), again = shots(&s, SC_SHOTS_CHORDS), b = shots(&dry, SC_SHOTS_CHORDS);
    CHECK(a.n == again.n && SAME(a.x, again.x, a.n));
    /* the first chord as a stab: centred, then its repeat from the right */
    const size_t R = (size_t)u.slice_frames, stab = R * (u.slices > 8 && u.hits == u.slices ? 0 : u.slices / 2);
    const float *hit = a.x + 2 * stab;
    float both = 0.0f, left = 0.0f, right = 0.0f;
    for (size_t i = 0; i < (size_t)c.delay; ++i)
        both = fmaxf(both, fabsf(hit[2 * i] - hit[2 * i + 1]));
    for (size_t i = (size_t)c.delay; i < R; ++i) {
        left += hit[2 * i] * hit[2 * i];
        right += hit[2 * i + 1] * hit[2 * i + 1];
    }
    CHECK_MSG(both < 1.0e-6f && right > left && right > 0.0f, "engine %u: apart by %g before the repeat, then %g and %g",
              engine, (double)both, (double)left, (double)right);
    CHECK(buf_peak(b.x, 2 * b.n) > 0.3f);
    for (size_t i = 0; i < b.n; ++i)
        if (b.x[2 * i] != b.x[2 * i + 1]) { CHECK(!"a dry chord is not in the centre"); break; }
    free(a.x);
    free(again.x);
    free(b.x);
    /* the kit: in the centre and without a room, in slices of two seconds */
    CHECK(sc_shots_plan_make(&s, SC_SHOTS_DRUMS, RATE, &u) && u.slice_frames == 2u * RATE);
    a = shots(&s, SC_SHOTS_DRUMS);
    for (size_t i = 0; i < a.n; ++i)
        if (a.x[2 * i] != a.x[2 * i + 1]) { CHECK(!"a drum is not in the centre"); break; }
    free(a.x);
}

/* ---- Who is told ------------------------------------------------------------------------------------ */

static char g_log[64]; /* what a pretend engine and character were asked, in order */
static void note_down(char c) { const size_t n = strlen(g_log); if (n + 1 < sizeof g_log) { g_log[n] = c; g_log[n + 1] = 0; } }
static void fake_tell(void *vs, bool on) { (void)vs; note_down(on ? '1' : '0'); }
static void fake_init(void *cs, uint32_t rate) { (void)cs; (void)rate; note_down('i'); }
static void fake_process(void *cs, float *buf, uint32_t n) { (void)cs; (void)buf; (void)n; }

static int on_voices(const sc_engine *e, int seat, bool on)
{
    int n = 0;
    for (int i = 0; i < SC_MAX_VOICES; ++i)
        n += e->pool.voices[i].active && e->pool.voices[i].seat == seat && (e->pool.voices[i].hardware != 0) == on;
    return n;
}

static void check_told(void)
{
    static sc_voice v; /* the call itself, on an engine that listens */
    sc_engine_api api = *sc_engine_api_get(SC_ENGINE_CHIP);
    api.set_hardware = fake_tell;
    v.api = &api;
    sc_voice_set_hardware(&v, true);
    CHECK(v.hardware == 1);
    sc_voice_set_hardware(&v, false);
    CHECK(v.hardware == 0 && !strcmp(g_log, "10"));

    /* every engine: notes of the band, live ones and drum fills know it from their song */
    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        sc_song s, off;
        band(&s, 0, engine);
        off = s;
        s.hardware = 1;
        const bool want = engine != SC_ENGINE_WAVE;
        test_engine t = te_make(RATE, 512u);
        te_post_song(&t, &s);
        te_post(&t, SC_CMD_PLAY);
        te_post_note(&t, SC_CMD_NOTE_ON, SC_SEAT_LEAD, 71, 50000);
        free(te_render(&t, 6000, 64));
        CHECK(on_voices(t.e, SC_SEAT_LEAD, want) > 0 && on_voices(t.e, SC_SEAT_LEAD, !want) == 0);
        CHECK(on_voices(t.e, SC_SEAT_CHORDS, !want) == 0 && on_voices(t.e, SC_SEAT_BASS, !want) == 0);
        CHECK(t.e->mix[0].hardware == want);
        /* the song changes; the held note stays as it began, new ones do not */
        te_post_song(&t, &off);
        free(te_render(&t, (size_t)sc_song_loop_frames(&s, RATE) / 2, 512));
        CHECK(on_voices(t.e, SC_SEAT_LEAD, want) == 1);
        te_post_note(&t, SC_CMD_NOTE_ON, SC_SEAT_LEAD, 76, 50000);
        free(te_render(&t, 512, 512));
        CHECK(on_voices(t.e, SC_SEAT_LEAD, false) >= 1 && t.e->mix[0].hardware == 0);
        te_free(&t);
    }

    /* a character that listens is told once per change, the seat and its side, and is not started anew.
     * With the mode off the seat is spread again, so its side begins (i), and begins untold: off */
    const sc_character_api fake = { "fake", 0, fake_init, fake_process, fake_tell };
    sc_song s, off;
    band(&s, 0, SC_ENGINE_CHIP);
    off = s;
    s.hardware = 1;
    test_engine t = te_make(RATE, 512u);
    te_post_song(&t, &off);
    free(te_render(&t, 512, 512));
    t.e->mix[0].capi = &fake;
    g_log[0] = 0;
    te_post_song(&t, &s);
    free(te_render(&t, 2048, 512));
    CHECK_MSG(!strcmp(g_log, "11"), "told %s", g_log);
    te_post_song(&t, &off);
    free(te_render(&t, 2048, 512));
    CHECK_MSG(!strcmp(g_log, "110i"), "told %s", g_log);
    te_free(&t);
}

int main(int argc, char **argv)
{
    const bool all = argc > 1 && !strcmp(argv[1], "all");
    const int step = all ? 1 : 7;
    check_places();
    check_nothing(step);
    check_one_side();
    check_mono(step);
    check_echo();
    check_loops(step);
    check_switch();
    for (int c = 0; c < OLD_CHIPS; ++c) {
        for (int k = all ? 0 : c; k < sc_style_count(); k += all ? 6 : sc_style_count())
            check_prints(k, k_old[c]);
        check_shots(k_old[c]);
    }
    check_told();
    return test_finish("test_hardware");
}
