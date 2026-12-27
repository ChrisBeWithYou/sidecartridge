/* Chords of a step or two and a half that are cut, patterns an octave up or down, and single notes and
 * pairs of a chord. */
#include "test_util.h"
#include "band_plan.h"
#include "parts_tables.h"
#include "sc_internal.h"

#define RATE 48000u
#define BAR  SC_TICKS_PER_BAR
#define CAP  2048

/* The highest note an octave up may bring, by engine (engine_top in band_plan.c). */
static const int tops[SC_ENGINE_COUNT] = { 91, 98, 96, 96, 91, 96, 96, 96, 96 };

static sc_band_plan g_plan;
static sc_note g_n[CAP], g_low[CAP];

static void song(sc_song *s, int comp, int engine)
{
    sc_song_demo(s);
    CHECK(sc_song_apply_style(s, PARTS_STYLE, FEEL_PLAIN, SC_TIER_GROOVE, false));
    sc_song_set_engine(s, (uint8_t)engine);
    s->seats[SC_SEAT_CHORDS].feel.pattern = (uint8_t)(comp + 1);
}

static int notes(const sc_song *s, sc_note *out)
{
    int n = 0;
    sc_band_plan_build(&g_plan, s);
    for (int64_t t = 0; t < g_plan.tl.total_ticks; t += SC_TICKS_PER_16)
        n += sc_band_seat_notes(&g_plan, s, SC_SEAT_CHORDS, t, t + SC_TICKS_PER_16, RATE, out + n, CAP - n);
    CHECK(n < CAP);
    return n;
}

/* A step for a cut, two and a half for a long one, and the next hit ends either. The seat's length
 * setting, which shortens a held chord, does not come into it. */
static void test_ticks(void)
{
    static const struct { int at, length; } want[] = { { 0, 240 }, { 960, 600 }, { 1920, 240 }, { 2160, 0 }, { 2880, 240 } };
    sc_song s;
    song(&s, COMP_LENGTHS, SC_ENGINE_CHIP);
    s.seats[SC_SEAT_CHORDS].feel.loose_ms = s.seats[SC_SEAT_CHORDS].feel.strum_ms = 0;
    for (int pct = 60; pct <= 100; pct += 20) {
        s.seats[SC_SEAT_CHORDS].feel.length_pct = (uint8_t)pct;
        const int n = notes(&s, g_n);
        int seen = 0;
        for (int i = 0; i < n; ++i) {
            int k = 0;
            while (k < 5 && want[k].at != g_n[i].tick % BAR)
                ++k;
            CHECK(k < 5);
            if (k < 5 && want[k].length)
                CHECK_MSG(g_n[i].length_ticks == want[k].length, "at %d: %d ticks", want[k].at, (int)g_n[i].length_ticks);
            else
                CHECK(g_n[i].length_ticks < 200); /* the stab, as it was */
            seen |= 1 << k;
        }
        CHECK(seen == 31);
    }
}

/* What is heard: one chord, from its start to where it is 20 and 40 dB under its loudest. */
static void test_heard(void)
{
    static const char *const names[] = { "8-bit", "FM", "wavetable", "6581", "4-bit", "sampler", "disc", "2-op", "cart" };
    static const struct { int step; const char *name; } hit[] = { { 9, "stab" }, { 0, "cut" }, { 4, "long" } };
    for (int b = 0; b < 2; ++b)
        for (int engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
            double heard[3];
            const float bpm = b ? 124.0f : 90.0f;
            printf("  %3.0f BPM %-10s", (double)bpm, names[engine]);
            for (int k = 0; k < 3; ++k) {
                sc_song s;
                song(&s, COMP_LENGTHS, engine);
                s.tempo_bpm = bpm;
                for (int i = 0; i < SC_MAX_SEATS; ++i) {
                    s.seats[i].echo = s.seats[i].room = 0;
                    s.seats[i].feel.loose_ms = s.seats[i].feel.strum_ms = 0;
                    s.seats[i].feel.timing_ms = 0;
                    if (i != SC_SEAT_CHORDS)
                        s.seats[i].enabled = 0;
                }
                s.seats[SC_SEAT_CHORDS].patch.macros[SC_MACRO_SHAPE] = 0.55f;
                notes(&s, g_n);
                int32_t length = 0;
                for (int i = 0; i < 40; ++i)
                    if (g_n[i].tick == hit[k].step * SC_TICKS_PER_16)
                        length = g_n[i].length_ticks;
                test_engine t = te_make(RATE, 512u);
                te_post_song(&t, &s);
                sc_engine_render(t.e, (float[2 * 64]){ 0 }, 64); /* takes the song; the engine is stopped */
                te_post_note(&t, SC_CMD_NOTE_ON, SC_SEAT_CHORDS, 60, 50000);
                const size_t held = (size_t)(length / (double)SC_PPQ * 60.0 / (double)bpm * RATE + 0.5);
                float *a = te_render(&t, held, 512);
                te_post_note(&t, SC_CMD_NOTE_OFF, SC_SEAT_CHORDS, 60, 0);
                float *z = te_render(&t, 2 * RATE, 512);
                const float peak = buf_peak(a, 2 * held);
                size_t last20 = 0, last40 = 0;
                for (size_t i = 0; i < 2 * RATE; ++i) {
                    if (fabsf(z[2 * i]) > 0.1f * peak) last20 = i;
                    if (fabsf(z[2 * i]) > 0.01f * peak) last40 = i;
                }
                heard[k] = (double)(held + last20) * 1000.0 / RATE;
                printf("  %s %3.0f ms +%3.0f (+%4.0f to -40 dB)", hit[k].name, held * 1000.0 / RATE,
                       (double)last20 * 1000.0 / RATE, (double)last40 * 1000.0 / RATE);
                CHECK(peak > 0.001f);
                free(a);
                free(z);
                te_free(&t);
            }
            printf("\n");
            CHECK(heard[0] < heard[1] && heard[1] < heard[2]);
        }
}

/* An octave of its own: the same line up or down, inside the engine and clear of the bass. */
static void test_octave(void)
{
    int up2[SC_ENGINE_COUNT] = { 0 };
    for (int engine = 0; engine < SC_ENGINE_COUNT; ++engine)
        for (int prog = 0; prog < SC_BAND_PROG_COUNT; ++prog) {
            sc_song s;
            song(&s, COMP_HOLD, engine);
            sc_song_apply_progression(&s, prog);
            const int n = notes(&s, g_low);
            static const struct { int comp, most; } moved[] = { { COMP_UP2, 24 }, { COMP_DOWN, -12 } };
            for (int k = 0; k < 2; ++k) {
                s.seats[SC_SEAT_CHORDS].feel.pattern = (uint8_t)(moved[k].comp + 1);
                CHECK(notes(&s, g_n) == n);
                const int by = g_n[0].pitch - g_low[0].pitch;
                CHECK(by % 12 == 0 && abs(by) <= abs(moved[k].most) && by * moved[k].most >= 0);
                for (int i = 0; i < n; ++i) {
                    CHECK(g_n[i].pitch - g_low[i].pitch == by); /* one amount for the whole loop */
                    CHECK(g_n[i].tick == g_low[i].tick && g_n[i].length_ticks == g_low[i].length_ticks);
                    CHECK(by <= 0 || g_n[i].pitch <= tops[engine]);
                }
                up2[engine] += k == 0 && by == 24;
            }
        }
    printf("  two octaves up are two on");
    for (int engine = 0; engine < SC_ENGINE_COUNT; ++engine)
        printf(" %d", up2[engine]);
    printf(" of %d progressions, by engine\n", SC_BAND_PROG_COUNT);
}

/* One note after the other from the bottom, and two together. */
static void test_single_notes(void)
{
    sc_song s;
    for (int prog = 0; prog < SC_BAND_PROG_COUNT; ++prog)
        for (int rich = 0; rich <= 4; ++rich) {
            song(&s, COMP_LINE, SC_ENGINE_CHIP);
            sc_song_apply_progression(&s, prog);
            s.seats[SC_SEAT_CHORDS].richness = (uint8_t)rich;
            const int n = notes(&s, g_n);
            for (int i = 0; i + 5 < n; ++i) {
                if (g_n[i].tick % BAR != 0 || g_n[i + 5].tick - g_n[i].tick != 1920)
                    continue; /* not a whole bar of one chord */
                const int a = g_n[i].pitch, b = g_n[i + 1].pitch, c = g_n[i + 2].pitch, d = g_n[i + 3].pitch;
                CHECK(a < b && b <= c && c <= d);
                const int lo = g_n[i + 4].pitch, hi = g_n[i + 5].pitch;
                CHECK(hi == d && lo < hi && hi - lo >= 3 && lo >= a);
            }
        }
}

/* The top the octaves stop at is still a note of the right pitch and loud enough on every engine. */
static void test_top(void)
{
    for (int engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        double level[2];
        int cents = 0;
        for (int k = 0; k < 2; ++k) {
            const int pitch = k ? tops[engine] : 72;
            sc_song s;
            song(&s, COMP_HOLD, engine);
            s.seats[SC_SEAT_CHORDS].echo = s.seats[SC_SEAT_CHORDS].room = 0;
            test_engine t = te_make(RATE, 512u);
            te_post_song(&t, &s);
            free(te_render(&t, 64, 64));
            te_post_note(&t, SC_CMD_NOTE_ON, SC_SEAT_CHORDS, (uint8_t)pitch, 50000);
            float *b = te_render(&t, RATE / 2, 512);
            double sum = 0.0, best = 0.0;
            for (size_t i = 0; i < RATE / 4; ++i)
                sum += (double)(b[2 * i] + b[2 * i + 1]) * (double)(b[2 * i] + b[2 * i + 1]) / 4.0;
            level[k] = sqrt(sum / (RATE / 4));
            for (int c = -60; c <= 60 && k; c += 5) { /* the partial at the note, by single-bin transforms */
                const double w = 2.0 * 3.14159265358979 * 440.0 * pow(2.0, (pitch - 69 + c / 100.0) / 12.0) / RATE;
                double re = 0.0, im = 0.0;
                for (int i = 0; i < 9600; ++i) {
                    const double win = 0.5 - 0.5 * cos(2.0 * 3.14159265358979 * i / 9600.0);
                    re += win * (double)(b[2 * i] + b[2 * i + 1]) * cos(w * i);
                    im += win * (double)(b[2 * i] + b[2 * i + 1]) * sin(w * i);
                }
                if (re * re + im * im > best) {
                    best = re * re + im * im;
                    cents = c;
                }
            }
            free(b);
            te_free(&t);
        }
        printf("  engine %d: note %d is %.1f dB against note 72, %+d cents\n", engine, tops[engine],
               20.0 * log10(level[1] / level[0]), cents);
        CHECK(level[1] > 0.35 * level[0] && abs(cents) <= 35);
    }
}

int main(void)
{
    test_ticks();
    test_heard();
    test_octave();
    test_single_notes();
    test_top();
    return test_finish("test_chord_lengths");
}
