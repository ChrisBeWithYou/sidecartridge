/* A feel in which the chords and the bass are behind the beat, in every bar by another amount. */
#include "test_util.h"
#include "band_plan.h"
#include "parts_tables.h"
#include "sc_internal.h"

#define RATE 48000u
#define BAR  SC_TICKS_PER_BAR
#define CAP  4096

static sc_band_plan g_plan;
static sc_note g_n[CAP], g_again[CAP];

static int notes(const sc_song *s, int seat, sc_note *out)
{
    int n = 0;
    sc_band_plan_build(&g_plan, s);
    for (int64_t t = 0; t < g_plan.tl.total_ticks; t += SC_TICKS_PER_16)
        n += sc_band_seat_notes(&g_plan, s, seat, t, t + SC_TICKS_PER_16, RATE, out + n, CAP - n);
    CHECK(n > 0 && n < CAP);
    return n;
}

static double ms(const sc_note *n) { return n->offset_frames * 1000.0 / RATE; }

static void song(sc_song *s, float bpm, int engine)
{
    sc_song_demo(s);
    s->tempo_bpm = bpm;
    CHECK(sc_song_apply_style(s, PARTS_STYLE, FEEL_DRAG, SC_TIER_GROOVE, false));
    sc_song_set_engine(s, (uint8_t)engine);
}

/* What the feel asks for is what is played, on every engine alike, and the bass has its own amount. */
static void test_amount(void)
{
    static const uint8_t seats[] = { SC_SEAT_CHORDS, SC_SEAT_ARP, SC_SEAT_BASS };
    for (int engine = 0; engine < SC_ENGINE_COUNT; ++engine)
        for (int k = 0; k < 3; ++k) {
            sc_song s;
            song(&s, 88.0f, engine);
            sc_seat *st = &s.seats[seats[k]];
            const double lo = k == 2 ? 5.0 : 22.0, hi = k == 2 ? 15.0 : 30.0;
            CHECK(st->feel.drag_lo_ms == (uint8_t)lo && st->feel.drag_hi_ms == (uint8_t)hi);
            st->feel.loose_ms = st->feel.strum_ms = 0;
            int others = 0, bars = 0, last_bar = -1;
            double last = -1.0;
            const int n = notes(&s, seats[k], g_n);
            for (int i = 0; i < n; ++i) {
                const int bar = (int)(g_n[i].tick / BAR);
                if (g_n[i].tick == 0) {
                    CHECK(g_n[i].offset_frames == 0); /* where a sampler cuts */
                    continue;
                }
                CHECK_MSG(ms(&g_n[i]) >= lo - 0.03 && ms(&g_n[i]) <= hi + 0.03, "%.2f ms", ms(&g_n[i]));
                if (bar == last_bar) {
                    CHECK(ms(&g_n[i]) == last); /* one bar, one amount */
                } else {
                    others += last_bar >= 0 && ms(&g_n[i]) != last;
                    ++bars;
                }
                last_bar = bar;
                last = ms(&g_n[i]);
            }
            CHECK(bars >= 3 && others >= bars - 2); /* now and then two bars draw the same */
        }
}

/* Loose hands on top: never early, never as far as the next 16th, at any tempo and for any take. */
static void test_limits(void)
{
    static const float bpm[] = { 60.0f, 88.0f, 124.0f, 180.0f, 240.0f };
    for (int b = 0; b < 5; ++b)
        for (int engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
            const double sixteenth = 15000.0 / bpm[b];
            double least = 1e9, most = 0.0, sum = 0.0;
            long count = 0;
            for (uint32_t take = 0; take < 40; ++take) {
                sc_song s;
                song(&s, bpm[b], engine);
                sc_seat *st = &s.seats[SC_SEAT_CHORDS];
                st->take_seed = take * 0x9e3779b9u;
                st->feel.loose_ms = 12;
                st->feel.drag_lo_ms = 15;
                st->feel.drag_hi_ms = 40;
                st->feel.strum_ms = take % 2 ? 30 : 0;
                const int n = notes(&s, SC_SEAT_CHORDS, g_n);
                CHECK(notes(&s, SC_SEAT_CHORDS, g_again) == n && !memcmp(g_n, g_again, (size_t)n * sizeof *g_n));
                for (int i = 0; i < n; ++i) {
                    if (g_n[i].tick == 0) {
                        CHECK(g_n[i].offset_frames == 0);
                        continue;
                    }
                    least = fmin(least, ms(&g_n[i]));
                    most = fmax(most, ms(&g_n[i]));
                    sum += ms(&g_n[i]);
                    ++count;
                }
            }
            CHECK(least >= 0.0 && most <= 60.03 && most <= 0.4501 * sixteenth + 0.03);
            if (engine == 0)
                printf("  %3.0f BPM: 15 to 40 ms asked for, 12 loose: %.1f to %.1f, %.1f on average (a 16th is %.0f)\n",
                       (double)bpm[b], least, most, sum / (double)count, sixteenth);
        }
}

/* Switched off, a drag is not there; switched on it changes when notes are played, not which. */
static void test_off(void)
{
    sc_song s, off;
    song(&s, 88.0f, SC_ENGINE_FM);
    off = s;
    off.seats[SC_SEAT_CHORDS].feel.drag_lo_ms = off.seats[SC_SEAT_CHORDS].feel.drag_hi_ms = 0;
    const int n = notes(&s, SC_SEAT_CHORDS, g_n);
    CHECK(notes(&off, SC_SEAT_CHORDS, g_again) == n);
    for (int i = 0; i < n; ++i)
        CHECK(g_n[i].tick == g_again[i].tick && g_n[i].pitch == g_again[i].pitch &&
              g_n[i].velocity == g_again[i].velocity && ms(&g_again[i]) <= 25.03);
    off.seats[SC_SEAT_CHORDS].feel.drag_lo_ms = 9; /* the least alone says nothing */
    static sc_note third[CAP];
    CHECK(notes(&off, SC_SEAT_CHORDS, third) == n && !memcmp(third, g_again, (size_t)n * sizeof *third));
}

static void test_loops(void)
{
    for (int engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        sc_song s;
        song(&s, 88.0f, engine);
        const size_t n = (size_t)sc_song_loop_frames(&s, RATE);
        test_engine t = te_make(RATE, 512u);
        te_post_song(&t, &s);
        te_post(&t, SC_CMD_PLAY);
        float *b = te_render(&t, 3 * n, 512);
        CHECK(!memcmp(b + 2 * n, b + 4 * n, 2 * n * sizeof *b));
        CHECK(buf_peak(b, 6 * n) > 0.05f);
        free(b);
        te_free(&t);
    }
}

int main(void)
{
    test_amount();
    test_limits();
    test_off();
    test_loops();
    return test_finish("test_drag");
}
