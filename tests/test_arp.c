/* The fast chip arpeggio (sc_arp.h): a chord folded into one note, the steps on their exact frames,
 * and what every engine makes of them: the right pitches, no click, the same note from any voice and at
 * any block size, and an end like that of a plain note. Then the band, the seats and the prints. */
#include "test_util.h"

#include "band_comp.h"
#include "band_tables.h"
#include "sc_arp.h"
#include "sc_internal.h"

#define VEL 48000u

static const char *const k_engine[SC_ENGINE_COUNT] = { "8-bit", "FM", "wave", "6581", "4-bit", "sampler", "disc", "2-op", "cart" };

/* ---- From a chord to a note ------------------------------------------------------------------ */

static void fold(const uint8_t *midi, int n, int low, int count, const int8_t *semi)
{
    sc_arp a;
    CHECK(sc__arp_fold(&a, midi, n, 50) == low);
    CHECK_MSG(a.count == count, "%d notes instead of %d", a.count, count);
    CHECK(!count || a.rate == 50);
    for (int i = 0; i < count; ++i)
        CHECK_MSG(a.semi[i] == semi[i], "note %d is %d up, not %d", i, a.semi[i], semi[i]);
}

static void test_fold(void)
{
    fold((const uint8_t[]){ 60, 64, 67 }, 3, 60, 3, (const int8_t[]){ 0, 4, 7 });
    fold((const uint8_t[]){ 67, 60, 70, 64 }, 4, 60, 4, (const int8_t[]){ 0, 4, 7, 10 }); /* any order */
    fold((const uint8_t[]){ 60, 60, 67 }, 3, 60, 3, (const int8_t[]){ 0, 7, 12 });        /* twice is once */
    fold((const uint8_t[]){ 48, 67 }, 2, 48, 3, (const int8_t[]){ 0, 12, 19 });
    fold((const uint8_t[]){ 48, 60 }, 2, 48, 2, (const int8_t[]){ 0, 12 });
    fold((const uint8_t[]){ 60 }, 1, 60, 0, NULL); /* a plain note */
    fold((const uint8_t[]){ 48, 55, 60, 64, 72 }, 5, 48, 4, (const int8_t[]){ 0, 7, 16, 24 });  /* an octave goes */
    fold((const uint8_t[]){ 48, 52, 55, 59, 62 }, 5, 48, 4, (const int8_t[]){ 0, 4, 11, 14 }); /* then a fifth */
    sc_arp a;
    CHECK(sc__arp_fold(&a, NULL, 0, 0) == -1 && a.count == 0);

    sc_note n[5];
    memset(n, 0, sizeof n);
    for (int i = 0; i < 5; ++i) {
        n[i].tick = i == 4 ? 480 : 0;
        n[i].pitch = (uint8_t)(60 + 4 * i);
        n[i].voice_index = (uint8_t)i;
        n[i].voice_count = i < 3 ? 3 : 1;
        n[i].velocity = (uint16_t)(1000 * (i + 1));
        n[i].length_ticks = 100;
        n[i].offset_frames = 10 * i;
    }
    CHECK(sc__arp_merge(n, 5, 0) == 3);
    CHECK(n[0].arp.count == 3 && n[0].pitch == 60 && n[0].voice_count == 1 && n[0].velocity == 3000 &&
          n[0].offset_frames == 0 && n[0].arp.lifted);
    CHECK(n[1].pitch == 72 && !n[1].arp.count && n[2].tick == 480 && !n[2].arp.count);

    CHECK(sc__arp_hz(0, SC_ENGINE_SID) == 50 && sc__arp_hz(0, SC_ENGINE_CHIP) == 60);
    CHECK(sc__arp_hz(25, SC_ENGINE_CHIP) == 25 && sc__arp_hz(255, SC_ENGINE_FM) == SC_ARP_RATE_MAX);
}

/* ---- One voice ---------------------------------------------------------------------------------- */

/* How far a step may be off. A voice of detuned oscillators goes silent where they cancel out and has no pitch
 * there, so for those (`beats`) it is what half of the steps keep to. */
typedef struct sound { uint8_t engine, voice; double cents; bool beats; } sound;

static const sound k_sound[] = {
    { SC_ENGINE_CHIP, SC_VOICE_ARP_CHORD, 2, false }, { SC_ENGINE_CHIP, SC_SEAT_CHORDS, 2, false },
    { SC_ENGINE_FM,   SC_VOICE_ARP_CHORD, 2, false }, { SC_ENGINE_FM,   SC_SEAT_CHORDS, 2, false },
    { SC_ENGINE_WAVE, SC_VOICE_ORGAN, 4, false },     { SC_ENGINE_WAVE, SC_SEAT_CHORDS, 8, true },
    { SC_ENGINE_SID,  SC_VOICE_ARP_CHORD, 2, false }, { SC_ENGINE_SID,  SC_SEAT_CHORDS, 8, true },
    { SC_ENGINE_QUAD, SC_VOICE_ARP_CHORD, 2, false }, { SC_ENGINE_QUAD, SC_SEAT_CHORDS, 2, false },
};
#define SOUNDS (sizeof k_sound / sizeof k_sound[0])

static const sc_arp k_chord = { 60, 4, { 0, 4, 7, 11 }, 0 };

static sc_patch patch_of(const sound *s)
{
    sc_patch p;
    memset(&p, 0, sizeof p);
    p.engine = s->engine;
    p.macros[SC_MACRO_TONE] = 0.3f;
    p.macros[SC_MACRO_SHAPE] = 0.25f;
    return p;
}

static sc_voice *start(sc_voice_pool *pool, const sound *s, uint8_t pitch, const sc_arp *arp, bool hardware)
{
    const sc_patch p = patch_of(s);
    sc_voice *v = sc_voice_start(pool, &p, 0, s->voice, 1, pitch, VEL, INT64_MAX, false, 0);
    sc_voice_set_hardware(v, hardware);
    if (arp)
        sc_voice_set_arp(v, arp);
    return v;
}

/* `n` frames in blocks of `block`, 0: of all sizes. Returns the frame it ended by, or n. */
static uint32_t run(sc_voice *v, uint32_t rate, float *x, uint32_t n, uint32_t block)
{
    uint32_t at = 0, odd = 1;
    memset(x, 0, n * sizeof *x);
    while (at < n) {
        uint32_t len = block ? block : odd;
        odd = odd * 5u % 251u;
        if (len > n - at) len = n - at;
        const bool more = sc_voice_render(v, rate, x + at, len);
        at += len;
        if (!more)
            return at;
    }
    return n;
}

static float *play(const sound *s, uint8_t pitch, const sc_arp *arp, uint32_t rate, uint32_t n, uint32_t block,
                   bool hardware)
{
    static sc_voice_pool pool;
    float *x = malloc(n * sizeof *x);
    if (!x) exit(2);
    sc_voice_pool_init(&pool, rate);
    run(start(&pool, s, pitch, arp, hardware), rate, x, n, block);
    return x;
}

/* The core tells the engine at the exact frame, whatever the blocks. */
static uint32_t g_frames, g_steps, g_wrong, g_rate, g_hz;
static void spy_arp(void *vs, int8_t semi)
{
    (void)vs;
    g_wrong += g_frames != (uint64_t)g_steps * g_rate / g_hz || semi != k_chord.semi[g_steps % k_chord.count];
    ++g_steps;
}
static bool spy_render(void *vs, float *buf, uint32_t frames)
{
    (void)vs;
    (void)buf;
    g_wrong += frames == 0;
    g_frames += frames;
    return true;
}
static void spy_off(void *vs) { (void)vs; }

static void test_clock(void)
{
    static const uint32_t rates[] = { 32000, 44100, 48000 }, blocks[] = { 0, 1, 64, 512, 4096 };
    static const uint8_t hz[] = { 60, 50, 30, 25, 0 };
    static float x[4096];
    static sc_voice_pool pool;
    sc_engine_api spy = *sc_engine_api_get(SC_ENGINE_CHIP);
    spy.set_arp = spy_arp;
    spy.render = spy_render;
    spy.note_off = spy_off;
    for (int r = 0; r < 3; ++r)
        for (int b = 0; b < 5; ++b)
            for (int h = 0; h < 5; ++h) {
                const sound s = { SC_ENGINE_CHIP, SC_SEAT_CHORDS, 0, false };
                sc_arp a = k_chord;
                a.rate = hz[h];
                sc_voice_pool_init(&pool, rates[r]);
                sc_voice *v = start(&pool, &s, 60, NULL, false);
                v->api = &spy;
                g_frames = g_steps = g_wrong = 0;
                g_rate = rates[r];
                g_hz = hz[h] ? hz[h] : 60;
                sc_voice_set_arp(v, &a);
                for (uint32_t at = 0, odd = 1; at < 10 * g_rate;) {
                    const uint32_t n = blocks[b] ? blocks[b] : odd;
                    odd = odd * 5u % 251u;
                    sc_voice_render(v, g_rate, x, n);
                    at += n;
                }
                CHECK_MSG(g_wrong == 0, "%u of %u steps, %u Hz, blocks %u, rate %u", g_wrong, g_steps, g_hz,
                          blocks[b], g_rate);
                CHECK(g_steps == (uint32_t)((uint64_t)g_frames * g_hz / g_rate) + 1u);
            }
}

/* How unlike itself x is `lag` frames later. */
static double unlike(const float *x, uint32_t n, uint32_t lag)
{
    double d = 0.0;
    for (uint32_t i = 0; i + lag < n; ++i)
        d += (double)(x[i] - x[i + lag]) * (double)(x[i] - x[i + lag]);
    return d / (double)(n - lag);
}

/* Cents between what x holds for n frames and `hz`: the lag of so many periods at which it is most itself. */
static double cents_off(const float *x, uint32_t n, uint32_t rate, double hz)
{
    const double period = (double)rate / hz;
    int periods = (int)(0.6 * (double)n / period);
    if (periods < 1) periods = 1;
    const double want = periods * period;
    uint32_t lo = (uint32_t)(want * 0.965), hi = (uint32_t)(want * 1.035) + 1u, best = lo;
    double least = 1e30;
    for (uint32_t l = lo; l <= hi; ++l) {
        const double d = unlike(x, n, l);
        if (d < least) {
            least = d;
            best = l;
        }
    }
    const double a = unlike(x, n, best - 1), c = unlike(x, n, best + 1), b = least;
    const double lag = best + (a + c - 2.0 * b > 0.0 ? 0.5 * (a - c) / (a + c - 2.0 * b) : 0.0);
    return 1200.0 * log2(want / lag);
}

static int by_size(const void *a, const void *b)
{
    const double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}

static void test_pitch(void)
{
    static double off[1024];
    static const uint8_t hz[] = { 60, 50, 30, 25 };
    static const uint32_t rates[] = { 32000, 44100, 48000 };
    for (size_t k = 0; k < SOUNDS; ++k) {
        int n_off = 0;
        for (int h = 0; h < 4; ++h)
            for (int r = 0; r < 3; ++r) {
                const uint32_t rate = rates[r], n = rate / 2;
                sc_arp a = k_chord;
                a.rate = hz[h];
                float *x = play(&k_sound[k], 72, &a, rate, n, 512, false);
                for (uint32_t s = 2; (uint64_t)(s + 1) * rate / hz[h] <= n; ++s) {
                    const uint32_t from = (uint32_t)((uint64_t)s * rate / hz[h]) + rate / 1000u; /* past the change */
                    const uint32_t to = (uint32_t)((uint64_t)(s + 1) * rate / hz[h]);
                    const double want = 440.0 * pow(2.0, (72 + a.semi[s % a.count] - 69) / 12.0);
                    off[n_off++] = fabs(cents_off(x + from, to - from, rate, want));
                }
                free(x);
            }
        qsort(off, (size_t)n_off, sizeof off[0], by_size);
        const double worst = off[k_sound[k].beats ? n_off / 2 : n_off - 1];
        printf("  %-5s voice %3u: within %.1f cents\n", k_engine[k_sound[k].engine], k_sound[k].voice, worst);
        CHECK_MSG(worst <= k_sound[k].cents, "%s voice %u is %.1f cents off", k_engine[k_sound[k].engine],
                  k_sound[k].voice, worst);
    }
}

/* A note with both: the glide lies on top of the step the voice stands on. One glide is so slow that it stays
 * five semitones under the note for as long as this listens, one is over before it does. */
static void test_glide(void)
{
    static double off[256];
    static sc_voice_pool pool;
    const uint32_t rate = 48000, n = rate, hz = 25;
    sc_arp a = k_chord;
    a.rate = (uint8_t)hz;
    for (size_t k = 0; k < SOUNDS; ++k)
        for (int over = 0; over < 2; ++over) {
            float *x[2];
            for (int b = 0; b < 2; ++b) {
                x[b] = malloc(n * sizeof **x);
                sc_voice_pool_init(&pool, rate);
                sc_voice *v = start(&pool, &k_sound[k], 72, &a, false);
                sc_voice_set_glide(v, over ? -12 : -5, over ? rate / 20 : 1 << 30);
                run(v, rate, x[b], n, b ? 0 : 512);
            }
            CHECK(!memcmp(x[0], x[1], n * sizeof **x));
            int n_off = 0;
            for (uint32_t s = 2; (s + 1) * rate / hz <= n / 2; ++s) {
                const uint32_t from = s * rate / hz + rate / 50u, to = (s + 1) * rate / hz;
                const double want = 440.0 * pow(2.0, (72 + a.semi[s % a.count] - (over ? 0 : 5) - 69) / 12.0);
                off[n_off++] = fabs(cents_off(x[0] + from, to - from, rate, want));
            }
            qsort(off, (size_t)n_off, sizeof off[0], by_size);
            const double worst = off[k_sound[k].beats ? n_off / 2 : n_off - 1];
            CHECK_MSG(worst <= k_sound[k].cents, "%s voice %u, glide %s: %.1f cents off", k_engine[k_sound[k].engine],
                      k_sound[k].voice, over ? "over" : "on", worst);
            free(x[0]);
            free(x[1]);
        }
}

static float steepest(const float *x, uint32_t n)
{
    float m = 0.0f;
    for (uint32_t i = 1; i < n; ++i)
        m = fmaxf(m, fabsf(x[i] - x[i - 1]));
    return m;
}

/* The bound: no two samples further apart than in the steepest of the chord's notes held alone, and 10 %. */
static void test_click(void)
{
    const uint32_t rate = 48000, n = 24000;
    for (size_t k = 0; k < SOUNDS; ++k) {
        float held = 0.0f;
        for (int i = 0; i < k_chord.count; ++i) {
            float *x = play(&k_sound[k], (uint8_t)(60 + k_chord.semi[i]), NULL, rate, n, 512, false);
            held = fmaxf(held, steepest(x, n));
            free(x);
        }
        float *x = play(&k_sound[k], 60, &k_chord, rate, n, 512, false);
        const float jump = steepest(x, n);
        printf("  %-5s voice %3u: steepest %.4f, held %.4f\n", k_engine[k_sound[k].engine], k_sound[k].voice,
               (double)jump, (double)held);
        CHECK_MSG(jump <= 1.10f * held, "%s voice %u: %f against %f", k_engine[k_sound[k].engine], k_sound[k].voice,
                  (double)jump, (double)held);
        CHECK(buf_finite(x, n) && buf_peak(x, n) > 0.02f);
        free(x);
    }
}

static void test_same_note(void)
{
    static sc_voice_pool pool;
    const uint32_t rate = 44100, n = 30000, gone = rate / 400u; /* 2.5 ms: the old note has faded */
    for (size_t k = 0; k < SOUNDS; ++k)
        for (int hardware = 0; hardware < 2; ++hardware) {
            const sound *s = &k_sound[k];
            float *x = play(s, 57, &k_chord, rate, n, 512, hardware != 0);
            static const uint32_t blocks[] = { 0, 1, 64, 4096 };
            for (int b = 0; b < 4; ++b) {
                float *y = play(s, 57, &k_chord, rate, n, blocks[b], hardware != 0);
                CHECK_MSG(!memcmp(x, y, n * sizeof *x), "%s voice %u, blocks %u", k_engine[s->engine], s->voice,
                          blocks[b]);
                free(y);
            }
            /* from a voice that is taken in the middle of something else */
            for (int was = 0; was < 2; ++was) {
                static float old[5000], y[30000];
                sc_voice_pool_init(&pool, rate);
                run(start(&pool, s, 64, was ? &k_chord : NULL, hardware != 0), rate, old, 3000 + 777u * (unsigned)was, 512);
                sc_voice *v = start(&pool, s, 57, &k_chord, hardware != 0);
                CHECK(sc_voice_count_active(&pool) == 1);
                run(v, rate, y, n, 512);
                float far = 0.0f;
                for (uint32_t i = gone; i < n; ++i)
                    far = fmaxf(far, fabsf(x[i] - y[i]));
                CHECK_MSG(far == 0.0f, "%s voice %u after another note: %g", k_engine[s->engine], s->voice, (double)far);
            }
            free(x);
        }
}

/* It goes round until it has faded, and it has faded when a plain note would have. */
static void test_release(void)
{
    static sc_voice_pool pool;
    static float x[96000];
    const uint32_t rate = 48000;
    for (size_t k = 0; k < SOUNDS; ++k)
        for (int hardware = 0; hardware < 2; ++hardware) {
            uint32_t end[2];
            for (int arp = 0; arp < 2; ++arp) {
                sc_voice_pool_init(&pool, rate);
                sc_voice *v = start(&pool, &k_sound[k], 60, arp ? &k_chord : NULL, hardware != 0);
                run(v, rate, x, 24000, 480);
                sc_voice_release(&pool, v);
                end[arp] = run(v, rate, x, 96000, 48);
                CHECK_MSG(end[arp] < 96000, "%s voice %u never ends", k_engine[k_sound[k].engine], k_sound[k].voice);
                CHECK(x[end[arp] - 1] == 0.0f || end[arp] % 48 == 0);
                CHECK(!sc_voice_render(v, rate, x, 48) && buf_peak(x, 1) == buf_peak(x, 1));
            }
            const int apart = (int)end[1] - (int)end[0];
            CHECK_MSG(abs(apart) <= (int)rate / 100, "%s voice %u ends %d frames apart", k_engine[k_sound[k].engine],
                      k_sound[k].voice, apart);
        }
}

/* A plain note beside a held one, on its lowest pitch, leaves it be. */
static void test_pool(void)
{
    static sc_voice_pool pool;
    static float x[480];
    const sound *s = &k_sound[0];
    const sc_patch p = patch_of(s);
    sc_voice_pool_init(&pool, 48000);
    sc_voice *a = sc_voice_start(&pool, &p, 2, s->voice, 8, 60, VEL, INT64_MAX, false, 0);
    sc_voice_set_arp(a, &k_chord);
    sc_voice *plain = sc_voice_start(&pool, &p, 2, s->voice, 8, 60, VEL, INT64_MAX, false, 0);
    CHECK(plain != a && !a->released && !plain->arp.count);
    run(a, 48000, x, 480, 64);
    /* and a voice that was one is a plain one again, or begins at its first step */
    sc_voice *b = sc_voice_start(&pool, &p, 2, s->voice, 2, 65, VEL, INT64_MAX, false, 0);
    CHECK(b == a && !b->arp.count);
    sc_voice_set_arp(b, &k_chord);
    CHECK(b->arp_age == 0 && b->arp_step == 0);
}

/* ---- The band ------------------------------------------------------------------------------------ */

static uint8_t arp_pattern(void)
{
    for (int k = 1; k <= SC_BAND_COMP_COUNT; ++k)
        if (!strcmp(sc_pattern_id(SC_SEAT_CHORDS, (uint8_t)k), "arp_chord"))
            return (uint8_t)k;
    CHECK(false);
    return 0;
}

/* Chords alone, four bars: by the part, or by the instrument over an ordinary part. */
static void chords_song(sc_song *s, uint8_t engine, bool part)
{
    sc_song_demo(s);
    sc_song_apply_style(s, 1, 0, SC_TIER_GROOVE, false);
    sc_song_set_engine(s, engine);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s->seats[i].enabled = s->seats[i].role == SC_SEAT_CHORDS && i == sc_song_find_seat(s, SC_SEAT_CHORDS);
    sc_seat *st = &s->seats[sc_song_find_seat(s, SC_SEAT_CHORDS)];
    st->level = 0.3f;
    if (part)
        st->feel.pattern = arp_pattern();
    else
        CHECK(sc_seat_set_voice(st, SC_VOICE_ARP_CHORD));
    sc_song_compile(s);
}

static void test_songs(void)
{
    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine)
        for (int part = 0; part < 2; ++part)
            for (int tier = 0; tier < 2; ++tier) {
                const bool arps = part || engine != SC_ENGINE_WAVE; /* which has no such instrument */
                sc_song s;
                chords_song(&s, engine, part != 0);
                const int seat = sc_song_find_seat(&s, SC_SEAT_CHORDS);
                if (tier) s.seats[seat].feel.busy = SC_BUSY_BARE;
                CHECK(sc__seat_arps(&s, seat) == arps);
                test_engine e = te_make(48000, 512);
                te_post_song(&e, &s);
                te_post(&e, SC_CMD_PLAY);
                const uint32_t loop = (uint32_t)sc_song_loop_frames(&s, 48000);
                float *first = te_render(&e, loop, 256);
                int most = 0, sounding = 0;
                float *x[2];
                for (int k = 0; k < 2; ++k) {
                    x[k] = malloc(2u * sizeof(float) * loop);
                    for (uint32_t at = 0; at < loop; at += 128) {
                        sc_engine_render(e.e, x[k] + 2u * at, loop - at < 128 ? loop - at : 128);
                        int held = 0;
                        for (int i = 0; i < SC_MAX_VOICES; ++i) {
                            const sc_voice *v = &e.e->pool.voices[i];
                            held += v->active && !v->released;
                            CHECK(!v->active || (v->arp.count != 0) == arps);
                        }
                        most = held > most ? held : most;
                        sounding += held > 0;
                    }
                }
                CHECK_MSG(arps ? most == 1 : most >= 3, "%s: %d voices", k_engine[engine], most);
                CHECK(sounding > 0 && buf_peak(x[0], 2u * loop) > 0.01f);
                CHECK_MSG(!memcmp(x[0], x[1], 2u * sizeof(float) * loop), "%s: the loop differs", k_engine[engine]);
                free(x[0]);
                free(x[1]);
                free(first);
                te_free(&e);
            }
}

/* The same part on the arp's seat, as a second one beside the chords: its own few notes on one voice. */
static void test_second_part(void)
{
    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine)
        for (int bare = 0; bare < 2; ++bare) {
            sc_song s;
            chords_song(&s, engine, false);
            sc_seat *st = &s.seats[SC_SEAT_ARP];
            const int keys = sc_song_find_seat(&s, SC_SEAT_CHORDS);
            (void)sc_seat_set_voice(&s.seats[keys], 0);
            CHECK(st->role == SC_SEAT_ARP);
            st->enabled = 1;
            st->level = 0.2f;
            st->feel.pattern = arp_pattern();
            st->feel.drag_hi_ms = 30;
            if (bare)
                s.seats[keys].feel.busy = st->feel.busy = SC_BUSY_BARE;
            CHECK(sc__seat_arps(&s, SC_SEAT_ARP) && !sc__seat_arps(&s, keys));
            sc_song_compile(&s);
            const uint32_t loop = (uint32_t)sc_song_loop_frames(&s, 48000);
            float *x[2];
            for (int k = 0; k < 2; ++k) {
                test_engine e = te_make(48000, 512);
                te_post_song(&e, &s);
                te_post(&e, SC_CMD_PLAY);
                x[k] = te_render(&e, 3 * loop, k ? 111 : 512);
                te_free(&e);
            }
            CHECK(!memcmp(x[0], x[1], 6u * sizeof(float) * loop));
            CHECK(!memcmp(x[0] + 2u * loop, x[0] + 4u * loop, 2u * sizeof(float) * loop));
            free(x[0]);
            free(x[1]);
            test_engine e = te_make(48000, 512);
            te_post_song(&e, &s);
            te_post(&e, SC_CMD_PLAY);
            int most = 0, steps = 0;
            for (uint32_t at = 0; at < loop; at += 256) {
                int held = 0;
                free(te_render(&e, 256, 256));
                for (int i = 0; i < SC_MAX_VOICES; ++i) {
                    const sc_voice *v = &e.e->pool.voices[i];
                    if (!v->active || v->seat != SC_SEAT_ARP)
                        continue;
                    held += !v->released;
                    steps = v->arp.count > steps ? v->arp.count : steps;
                    CHECK(v->arp.count > 0);
                }
                most = held > most ? held : most;
            }
            CHECK_MSG(bare ? most == 0 : most == 1 && steps >= 3, "%s: %d voices of %d steps", k_engine[engine], most, steps);
            te_free(&e);
        }
}

/* What the interface is told: every note of the chord, on and off. */
static void test_reported(void)
{
    sc_song s;
    chords_song(&s, SC_ENGINE_CHIP, true);
    s.seats[sc_song_find_seat(&s, SC_SEAT_CHORDS)].patch.macros[SC_MACRO_SHAPE] = 0.0f; /* held to its end */
    test_engine e = te_make(48000, 512);
    void *mem = malloc(sc_ui_ring_size());
    sc_ui_ring *ring = sc_ui_ring_init(mem, sc_ui_ring_size());
    sc_engine_set_ui_ring(e.e, ring);
    te_post_song(&e, &s);
    te_post(&e, SC_CMD_PLAY);
    int on = 0, balance[128] = { 0 };
    for (int k = 0; k < 40; ++k) {
        free(te_render(&e, 4800, 480));
        sc_ui_event ev;
        while (sc_ui_ring_pop(ring, &ev)) {
            if (ev.type == SC_UI_NOTE_ON) ++on, ++balance[ev.pitch];
            if (ev.type == SC_UI_NOTE_OFF) --balance[ev.pitch];
        }
    }
    CHECK(on >= 3);
    for (int i = 0; i < 128; ++i)
        CHECK(balance[i] == 0 || balance[i] == 1);
    te_free(&e);
    free(mem);
}

static double level_of(uint8_t engine, uint8_t voice, bool part)
{
    sc_song s;
    chords_song(&s, engine, part);
    sc_seat *st = &s.seats[sc_song_find_seat(&s, SC_SEAT_CHORDS)];
    if (!voice) memset(&st->patch.voice, 0, sizeof st->patch.voice);
    else CHECK(sc_seat_set_voice(st, voice));
    st->patch.macros[SC_MACRO_SHAPE] = 0.25f;
    test_engine e = te_make(48000, 512);
    te_post_song(&e, &s);
    te_post(&e, SC_CMD_PLAY);
    const uint32_t n = (uint32_t)sc_song_loop_frames(&s, 48000);
    float *x = te_render(&e, n, 512);
    double sum = 0.0;
    for (uint32_t i = 0; i < 2 * n; ++i)
        sum += (double)x[i] * (double)x[i];
    free(x);
    te_free(&e);
    return 10.0 * log10(sum / (2.0 * n) + 1e-20);
}

/* The instrument is as loud as the seat's own sound over a part of chords, where it plays one voice for three,
 * and no louder over a part that is one voice already. Over the parts of all styles they are within 1.3 dB on average;
 * one part alone may be further off, by how long its chords are. */
static void test_level(void)
{
    static const uint8_t engines[] = { SC_ENGINE_CHIP, SC_ENGINE_FM, SC_ENGINE_SID };
    for (int i = 0; i < 3; ++i) /* the 4-bit engine's own chords fade while they are held: no measure for it */
        for (int part = 0; part < 2; ++part) {
            const double over = level_of(engines[i], SC_VOICE_ARP_CHORD, part != 0) - level_of(engines[i], 0, part != 0);
            CHECK_MSG(fabs(over) < 3.5, "%s, part %d: %.1f dB over", k_engine[engines[i]], part, over);
        }
}

typedef struct tape { float *x; uint64_t n, cap; } tape;
static bool record(void *user, const float *stereo, uint32_t frames)
{
    tape *t = user;
    if (t->n + frames > t->cap)
        return false;
    memcpy(t->x + 2u * t->n, stereo, 2u * sizeof(float) * frames);
    t->n += frames;
    return true;
}

/* If it is on, it prints: chord one-shots of such a seat are arp chords too, and one voice each. */
static void test_shots(void)
{
    float *x[2];
    uint64_t len = 0;
    for (int k = 0; k < 2; ++k) {
        sc_song s;
        chords_song(&s, SC_ENGINE_CHIP, true);
        sc_seat *st = &s.seats[sc_song_find_seat(&s, SC_SEAT_CHORDS)];
        if (k) /* any other part */
            st->feel.pattern = 1;
        sc_shots_plan plan;
        CHECK(sc_shots_plan_make(&s, SC_SHOTS_CHORDS, 48000, &plan) && plan.frames > 0);
        tape t = { malloc(2u * sizeof(float) * (size_t)plan.frames), 0, plan.frames };
        test_engine e = te_make(48000, 512);
        CHECK(sc_shots_render(e.e, &s, SC_SHOTS_CHORDS, record, &t) == plan.frames);
        x[k] = t.x;
        CHECK(!k || len == t.n);
        len = t.n;
        CHECK(buf_peak(t.x, 2u * (size_t)t.n) > 0.1f);
        te_free(&e);
    }
    CHECK(memcmp(x[0], x[1], 2u * sizeof(float) * (size_t)len) != 0);
    free(x[0]);
    free(x[1]);
}

int main(void)
{
    test_fold();
    test_clock();
    test_pitch();
    test_glide();
    test_click();
    test_same_note();
    test_release();
    test_pool();
    test_songs();
    test_second_part();
    test_level();
    test_reported();
    test_shots();
    return test_finish("test_arp");
}
