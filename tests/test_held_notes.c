/* Notes that are held for longer than a bar: a tied bass, a pedal under every chord, a pad's drone. */
#include "test_util.h"
#include "band_plan.h"
#include "parts_tables.h"
#include "sc_chord_model.h"
#include "sc_internal.h"

#define RATE 48000u
#define BAR  SC_TICKS_PER_BAR
#define CAP  2048

static sc_band_plan g_plan;
static sc_note g_n[CAP];

static void chord(sc_song *s, int i, uint8_t degree, uint8_t bass_iv, int bars_16ths, uint8_t push)
{
    sc_slot f;
    sc_chord *c = &s->chords[i];
    memset(&f, 0, sizeof f);
    f.degree = degree;
    f.bass_iv = bass_iv;
    memset(c, 0, sizeof *c);
    sc_slot_pack(c->h, &f);
    c->top_tone = -1;
    c->top_octave = 4;
    c->length_16ths = (uint16_t)bars_16ths;
    c->push = push;
    s->chord_count = (uint8_t)(i + 1);
}

/* I for two bars, IV, V for two bars, I again: eight bars in C. */
static void song(sc_song *s, int feel, int figure)
{
    sc_song_demo(s);
    s->key_root = 0;
    s->key_mode = SC_MODE_MAJOR;
    chord(s, 0, 0, 0, 32, SC_PUSH_NONE);
    chord(s, 1, 3, 0, 32, SC_PUSH_NONE);
    chord(s, 2, 4, 0, 32, SC_PUSH_NONE);
    chord(s, 3, 0, 0, 32, SC_PUSH_NONE);
    sc_song_compile(s);
    CHECK(sc_song_apply_style(s, PARTS_STYLE, feel, SC_TIER_GROOVE, false));
    s->seats[SC_SEAT_ARP].enabled = 0;
    if (figure >= 0)
        s->seats[SC_SEAT_BASS].feel.pattern = (uint8_t)(figure + 1);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s->seats[i].feel.loose_ms = 0;
}

static int bass(const sc_song *s)
{
    int n = 0;
    sc_band_plan_build(&g_plan, s);
    for (int64_t t = 0; t < g_plan.tl.total_ticks; t += SC_TICKS_PER_16)
        n += sc_band_seat_notes(&g_plan, s, SC_SEAT_BASS, t, t + SC_TICKS_PER_16, RATE, g_n + n, CAP - n);
    return n;
}

static bool is(int i, int64_t tick, int32_t length, int pitch)
{
    if (g_n[i].tick == tick && g_n[i].length_ticks == length && g_n[i].pitch == pitch)
        return true;
    fprintf(stderr, "note %d: tick %d length %d pitch %d\n", i, (int)g_n[i].tick, (int)g_n[i].length_ticks,
            g_n[i].pitch);
    return false;
}

static void test_tie(void)
{
    sc_song s;
    const int c = sc_band_bass_root(0, 0), f = sc_band_bass_root(5, 0), g = sc_band_bass_root(7, 0);
    song(&s, FEEL_SECOND, BASS_HELD);
    CHECK(bass(&s) == 8); /* as it was: struck every bar */
    song(&s, FEEL_SECOND, BASS_TIE);
    CHECK(bass(&s) == 4);
    CHECK(is(0, 0, 2 * BAR, c) && is(1, 2 * BAR, 2 * BAR, f) && is(2, 4 * BAR, 2 * BAR, g) &&
          is(3, 6 * BAR, 2 * BAR, c));

    /* one bass under two chords rings through the change; the loop end is a new strike */
    chord(&s, 1, 0, 0, 32, SC_PUSH_NONE);
    s.chord_count = 4;
    sc_song_compile(&s);
    CHECK(bass(&s) == 3 && is(0, 0, 4 * BAR, c) && is(1, 4 * BAR, 2 * BAR, g) && is(2, 6 * BAR, 2 * BAR, c));

    /* another note of the figure ends it, and it is struck again after that */
    song(&s, FEEL_SECOND, BASS_TIE_FIFTH);
    CHECK(bass(&s) == 12);
    CHECK(is(0, 0, BAR, c) && g_n[1].tick == BAR && g_n[2].tick == BAR + BAR / 2 && g_n[2].pitch == c + 7 &&
          is(3, 2 * BAR, BAR, f));

    /* the first chord early, over the loop end: struck there, held to the next strike */
    song(&s, FEEL_SECOND, BASS_TIE);
    s.chords[0].push = SC_PUSH_8TH;
    sc_song_compile(&s);
    const int n = bass(&s);
    CHECK(n == 5 && g_n[n - 1].tick == 8 * BAR - SC_PPQ / 2 && g_n[n - 1].pitch == c);
    CHECK(g_n[0].tick == BAR && g_n[n - 1].length_ticks == SC_PPQ / 2 + BAR);

    /* 32 bars: longer than a 16-bit length */
    song(&s, FEEL_SECOND, BASS_TIE);
    chord(&s, 0, 0, 0, 32 * 16, SC_PUSH_NONE);
    sc_song_compile(&s);
    CHECK(bass(&s) == 1 && is(0, 0, 32 * BAR, c));

    /* the bare band: nothing to thin out */
    song(&s, FEEL_SECOND, BASS_TIE);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s.seats[i].feel.busy = SC_BUSY_BARE;
    CHECK(bass(&s) == 4 && g_n[1].length_ticks == 2 * BAR);
}

/* Tied notes that glide: over one chord there is one note, and the next chord's takes over from it. */
static void test_tie_and_glide(void)
{
    sc_song s;
    const int c = sc_band_bass_root(0, 0), f = sc_band_bass_root(5, 0), g = sc_band_bass_root(7, 0);
    song(&s, FEEL_SECOND, BASS_TIE_GLIDE);
    CHECK(bass(&s) == 4);
    CHECK(is(0, 0, 2 * BAR, c) && is(1, 2 * BAR, 2 * BAR, f) && is(2, 4 * BAR, 2 * BAR, g) &&
          is(3, 6 * BAR, 2 * BAR, c));
    CHECK(!g_n[0].glide_ticks && !(g_n[0].flags & SC_NOTE_LEGATO)); /* after the same note: a strike */
    for (int i = 1; i < 4; ++i)
        CHECK(g_n[i].glide_ticks == SC_TICKS_PER_16 * 2 && g_n[i].glide_semis == g_n[i - 1].pitch - g_n[i].pitch &&
              g_n[i].flags & SC_NOTE_LEGATO && g_n[i].flags & SC_NOTE_FULL);

    song(&s, FEEL_SECOND, BASS_TIE_SCOOP); /* a scoop is a stroke, so every bar has its own */
    CHECK(bass(&s) == 8);
    for (int i = 0; i < 8; ++i)
        CHECK(g_n[i].glide_semis == -2 && g_n[i].glide_ticks == SC_TICKS_PER_16 && g_n[i].length_ticks == BAR &&
              !(g_n[i].flags & SC_NOTE_LEGATO));

    song(&s, FEEL_SECOND, BASS_TIE_GLIDE); /* a tied line is a slow one already: the bare band keeps its glides out */
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s.seats[i].feel.busy = SC_BUSY_BARE;
    CHECK(bass(&s) == 4 && g_n[1].length_ticks == 2 * BAR);
}

static void test_pedal(void)
{
    sc_song s;
    for (int key = 0; key < 12; ++key)
        for (int mode = 0; mode < SC_MODE_COUNT; ++mode) {
            const int tonic = sc_band_bass_root(key, 0), fifth = sc_band_bass_root(key + sc__scale[mode][4], 0);
            song(&s, FEEL_SECOND, BASS_PEDAL);
            s.key_root = (uint8_t)key;
            s.key_mode = (uint8_t)mode;
            sc_song_compile(&s);
            CHECK(bass(&s) == 1 && is(0, 0, 8 * BAR, tonic)); /* also where it is a tone of the chord */
            s.seats[SC_SEAT_BASS].feel.pattern = BASS_PEDAL_FIFTH + 1;
            CHECK(bass(&s) == 1 && is(0, 0, 8 * BAR, fifth));
            s.seats[SC_SEAT_BASS].feel.pattern = BASS_PEDAL_BEATS + 1;
            const int n = bass(&s);
            CHECK(n == 32);
            for (int i = 0; i < n; ++i)
                CHECK(g_n[i].pitch == tonic);
        }
    /* a chord that says its bass has it, on every strike, and the pedal comes back after it */
    song(&s, FEEL_SECOND, BASS_PEDAL_BEATS);
    chord(&s, 1, 3, 7, 32, SC_PUSH_NONE); /* IV over its fifth, C: a tone of the chord */
    chord(&s, 2, 4, 4, 32, SC_PUSH_NONE); /* V over its third, B */
    s.chord_count = 4;
    sc_song_compile(&s);
    const int n = bass(&s);
    CHECK(n == 32);
    for (int i = 0; i < n; ++i)
        CHECK(g_n[i].pitch % 12 == (i / 8 == 2 ? 11 : 0));
}

static void test_drone(void)
{
    sc_song s;
    song(&s, FEEL_DRONE, -1);
    const sc_seat *pad = &s.seats[SC_SEAT_SECTION];
    CHECK(pad->feel.pattern == 2 && pad->voice_cap == 5);
    for (int fifth = 0; fifth < 2; ++fifth) {
        s.seats[SC_SEAT_SECTION].feel.pattern = (uint8_t)(2 + fifth);
        sc_band_plan_build(&g_plan, &s);
        const int want = fifth ? 43 : 48;
        int n = 0, drones = 0;
        for (int64_t t = 0; t < g_plan.tl.total_ticks; t += SC_TICKS_PER_16)
            n += sc_band_seat_notes(&g_plan, &s, SC_SEAT_SECTION, t, t + SC_TICKS_PER_16, RATE, g_n + n, CAP - n);
        for (int i = 0; i < n; ++i)
            if (g_n[i].pitch == want) {
                ++drones;
                CHECK(g_n[i].tick == 0 && g_n[i].length_ticks == 8 * BAR);
            }
        CHECK(drones == 1 && n > 4 * 2);
    }
}

/* ---- As it is heard ------------------------------------------------------------------------------ */

static float rms(const float *b, size_t from, size_t n)
{
    double sum = 0.0;
    for (size_t i = from; i < from + n; ++i) {
        const double m = 0.5 * ((double)b[2 * i] + (double)b[2 * i + 1]);
        sum += m * m;
    }
    return (float)sqrt(sum / (double)n);
}

/* The largest step from one frame to the next. */
static float step(const float *b, size_t from, size_t n)
{
    float most = 0.0f;
    for (size_t i = from; i < from + n; ++i)
        most = fmaxf(most, fabsf(b[2 * i] - b[2 * i - 2]));
    return most;
}

static void solo(sc_song *s, int seat)
{
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        s->seats[i].enabled = i == seat;
        s->seats[i].echo = s->seats[i].room = 0;
    }
    s->seats[seat].level = 0.2f;
}

/* Loops are the same, the loop end has one strike and no click, and the note is there all the way. */
static void test_heard(void)
{
    for (int engine = 0; engine < SC_ENGINE_COUNT; ++engine)
        for (int k = 0; k < 2; ++k) {
            const int seat = k ? SC_SEAT_SECTION : SC_SEAT_BASS;
            sc_song s;
            song(&s, k ? FEEL_DRONE : FEEL_SECOND, BASS_PEDAL);
            sc_song_set_engine(&s, (uint8_t)engine);
            solo(&s, seat);
            const size_t n = (size_t)sc_song_loop_frames(&s, RATE), bar = n / 8;
            test_engine t = te_make(RATE, 512u);
            te_post_song(&t, &s);
            te_post(&t, SC_CMD_PLAY);
            float *b = te_render(&t, 3 * n, 512);
            CHECK(!memcmp(b + 2 * n, b + 4 * n, 2 * n * sizeof *b));
            const float early = rms(b, bar, bar), late = rms(b, 7 * bar, bar);
            /* the basses of the FM engines, the wavetable engine and the samplers are plucked and die away under a long note */
            const bool plucked = !k && (engine == SC_ENGINE_FM || engine == SC_ENGINE_WAVE || engine == SC_ENGINE_SAMPLER ||
                                       engine == SC_ENGINE_DISC || engine == SC_ENGINE_OPL || engine == SC_ENGINE_CART);
            CHECK_MSG(early > 0.01f && (plucked || late > 0.7f * early), "engine %d seat %d: %.4f after a bar, %.4f after seven",
                      engine, seat, (double)early, (double)late);
            const float seam = step(b, n - 480, 4800), start = step(b, 1, 4800), usual = step(b, bar, 4 * bar);
            CHECK_MSG(seam < 1.5f * fmaxf(start, usual), "engine %d seat %d: a step of %.3f at the seam, %.3f before",
                      engine, seat, (double)seam, (double)fmaxf(start, usual));
            /* not two notes at once: no louder than the note begins, or than it is later if it is slow to speak */
            const float once = fmaxf(buf_peak(b, 9600), buf_peak(b + 2 * bar, 9600));
            CHECK_MSG(buf_peak(b + 2 * n, 9600) < 1.5f * once, "engine %d seat %d: %.3f and %.3f", engine, seat,
                      (double)buf_peak(b + 2 * n, 9600), (double)once);
            sc_stats st;
            sc_engine_stats(t.e, &st);
            CHECK(st.voices_stolen == 0);
            free(b);
            te_free(&t);
            printf("  engine %d %s: %.4f after a bar, %.4f after seven\n", engine, k ? "drone" : "bass", (double)early,
                   (double)late);
        }
}

/* Tied and gliding: one voice at a time, no hole where one takes over, any block size, every loop the same. */
static void test_glide_heard(void)
{
    for (int engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        sc_song s;
        song(&s, FEEL_SECOND, BASS_TIE_GLIDE);
        sc_song_set_engine(&s, (uint8_t)engine);
        solo(&s, SC_SEAT_BASS);
        const size_t n = (size_t)sc_song_loop_frames(&s, RATE), bar = n / 8;
        float *b[2];
        for (int k = 0; k < 2; ++k) {
            test_engine t = te_make(RATE, 512u);
            te_post_song(&t, &s);
            te_post(&t, SC_CMD_PLAY);
            b[k] = te_render(&t, 3 * n, k ? 77 : 512);
            te_free(&t);
        }
        CHECK(!memcmp(b[0], b[1], 6 * n * sizeof **b));
        CHECK(!memcmp(b[0] + 2 * n, b[0] + 4 * n, 2 * n * sizeof **b));
        for (size_t at = 2; at < 8; at += 2) {
            const float before = rms(b[0], at * bar - 2400, 2400), after = rms(b[0], at * bar, 2400);
            CHECK_MSG(after > 0.5f * before && after > 0.001f, "engine %d bar %d: %.4f, then %.4f", engine, (int)at, (double)before,
                      (double)after);
        }
        free(b[0]);
        free(b[1]);
        test_engine t = te_make(RATE, 512u);
        te_post_song(&t, &s);
        te_post(&t, SC_CMD_PLAY);
        for (size_t at = 0; at < n; at += 512) {
            int held = 0;
            free(te_render(&t, 512, 512));
            for (int i = 0; i < SC_MAX_VOICES; ++i)
                held += t.e->pool.voices[i].active && !t.e->pool.voices[i].released;
            CHECK(held <= 1);
        }
        te_free(&t);
    }
}

/* A song that comes in at a bar line in the middle of a long note: the old one ends there and the new one
 * is struck, not first at the loop start; if nothing about the note is different it rings on. */
static void test_new_song(void)
{
    sc_song a, b, c;
    song(&a, FEEL_SECOND, BASS_PEDAL);
    solo(&a, SC_SEAT_BASS);
    b = a;
    b.key_root = 6;
    sc_song_compile(&b);
    c = a;
    c.seats[SC_SEAT_CHORDS].level = 0.01f;
    const size_t bar = (size_t)sc_song_loop_frames(&a, RATE) / 8;
    for (int k = 0; k < 2; ++k) {
        test_engine t = te_make(RATE, 512u);
        te_post_song(&t, &a);
        te_post(&t, SC_CMD_PLAY);
        free(te_render(&t, bar * 5 / 2, 512));
        te_post_song(&t, k ? &c : &b);
        free(te_render(&t, bar, 512));
        int held = 0, pitch = 0, orders = 0;
        for (int i = 0; i < SC_MAX_VOICES; ++i) {
            const sc_voice *v = &t.e->pool.voices[i];
            if (v->active && !v->released) {
                ++held;
                pitch = v->pitch;
                orders = (int)v->start_order;
            }
        }
        CHECK(t.e->song_serial == 2 && held == 1);
        CHECK(pitch == sc_band_bass_root(k ? 0 : 6, 0));
        CHECK(k == 0 || orders == 1); /* never struck again */
        te_free(&t);
    }
}

/* test_held_notes basses: which bass sounds last under a long note, for who writes a style. The level in the
 * eighth bar against the second, at 112 BPM. */
static void list_basses(void)
{
    for (int engine = 0; engine < SC_ENGINE_COUNT; ++engine)
        for (int id = 0; id < SC_VOICE_BANK2_END; ++id) {
            if (id && (!SC_VOICE_IS_INSTRUMENT(id) || sc_voice_family_of((uint8_t)id) != SC_FAMILY_BASS))
                continue;
            const char *name = id ? sc_voice_name((uint8_t)engine, (uint8_t)id) : "the role's own";
            sc_song s;
            song(&s, FEEL_SECOND, BASS_PEDAL);
            sc_song_set_engine(&s, (uint8_t)engine);
            (void)sc_seat_set_voice(&s.seats[SC_SEAT_BASS], (uint8_t)id);
            s.seats[SC_SEAT_BASS].patch.macros[SC_MACRO_SHAPE] = 0.0f;
            solo(&s, SC_SEAT_BASS);
            const size_t bar = (size_t)sc_song_loop_frames(&s, RATE) / 8;
            test_engine t = te_make(RATE, 512u);
            te_post_song(&t, &s);
            te_post(&t, SC_CMD_PLAY);
            float *b = te_render(&t, 8 * bar, 512);
            printf("%d %-16s %s %.0f dB\n", engine, name ? name : "(a stand-in)",
                   rms(b, 7 * bar, bar) > 0.35f * rms(b, bar, bar) ? "HOLDS" : "fades",
                   20.0 * log10((double)rms(b, 7 * bar, bar) / ((double)rms(b, bar, bar) + 1e-9) + 1e-9));
            free(b);
            te_free(&t);
        }
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "basses")) {
        list_basses();
        return 0;
    }
    test_tie();
    test_tie_and_glide();
    test_pedal();
    test_drone();
    test_heard();
    test_glide_heard();
    test_new_song();
    return test_finish("test_held_notes");
}
