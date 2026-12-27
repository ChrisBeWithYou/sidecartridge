/* Chip engine: duty cycles, stepped triangle bass, noise, envelope, vibrato,
 * click-free note on and off. Rendered offline through the public API. */
#include "test_util.h"
#include "sc_internal.h"

#define RATE 48000u

/* A stopped song that only supplies patches: live notes use its part settings. */
static void patch_song(sc_song *s, uint8_t part, float tone, float shape, float motion)
{
    sc_song_demo(s);
    for (int p = 0; p < SC_MAX_SEATS; ++p) {
        s->seats[p].muted = 0;
        s->seats[p].level = 1.0f / SC_OUTPUT_GAIN; /* the sound itself, not the limiter */
        s->seats[p].patch.character = SC_CHAR_CLEAN;
    }
    s->seats[part].patch.macros[SC_MACRO_TONE] = tone;
    s->seats[part].patch.macros[SC_MACRO_SHAPE] = shape;
    s->seats[part].patch.macros[SC_MACRO_MOTION] = motion;
}

static float *play_note(uint8_t part, uint8_t pitch, float tone, float shape, float motion,
                        size_t frames)
{
    test_engine t = te_make(RATE, 512u);
    sc_song s;
    patch_song(&s, part, tone, shape, motion);
    te_post_song(&t, &s);
    free(te_render(&t, 960, 480)); /* let part gains settle */
    te_post_note(&t, SC_CMD_NOTE_ON, part, pitch, 65535);
    float *b = te_render(&t, frames, 512);
    te_free(&t);
    return b;
}

static double fraction_high(const float *b, size_t from, size_t to)
{
    float lo = 1e9f, hi = -1e9f;
    for (size_t i = from; i < to; ++i) {
        if (b[2 * i] < lo) lo = b[2 * i];
        if (b[2 * i] > hi) hi = b[2 * i];
    }
    float mid = 0.5f * (lo + hi);
    size_t n = 0;
    for (size_t i = from; i < to; ++i)
        n += b[2 * i] > mid;
    return (double)n / (double)(to - from);
}

/* Rising crossings of the midpoint: returns count, fills min and max interval. */
static int crossings(const float *b, size_t from, size_t to, int *mn, int *mx)
{
    int count = 0;
    long last = -1;
    *mn = 1 << 30;
    *mx = 0;
    for (size_t i = from + 1; i < to; ++i) {
        if (b[2 * (i - 1)] <= 0.0f && b[2 * i] > 0.0f) {
            if (last >= 0) {
                int d = (int)((long)i - last);
                if (d < *mn) *mn = d;
                if (d > *mx) *mx = d;
            }
            last = (long)i;
            ++count;
        }
    }
    return count;
}

/* ---- The signature sounds, ids 104 to 111 ---- */

#define FRAME (RATE / 60u) /* the chip's program tick */

/* One voice through the plug interface. */
static float *sig(uint8_t id, uint8_t pitch, uint16_t vel, const float m[SC_MACROS], size_t hold,
                  size_t n, uint32_t block)
{
    const sc_engine_api *api = sc_engine_api_get(SC_ENGINE_CHIP);
    union { double d; void *p; uint8_t b[SC_VOICE_STATE_MAX]; } v;
    memset(&v, 0, sizeof v);
    float *x = calloc(n, sizeof(float));
    if (!x) exit(2);
    api->voice_init(v.b, RATE);
    api->note_on(v.b, id, pitch, vel, m);
    for (size_t at = 0; at < n;) {
        if (at == hold) api->note_off(v.b);
        size_t k = (at < hold ? hold : n) - at;
        if (k > block) k = block;
        api->render(v.b, x + at, (uint32_t)k);
        at += k;
    }
    return x;
}

/* Energy, share of time in the upper half, and rising edges, of program tick f. The level needs a
 * moment to settle after a tick, so its start is left out. */
typedef struct tick_look { double rms, duty, hz; } tick_look;
static tick_look look(const float *x, int f)
{
    const float *w = x + (size_t)f * FRAME + 120;
    const int n = (int)FRAME - 120;
    float lo = w[0], hi = w[0];
    double e = 0.0;
    for (int i = 0; i < n; ++i) {
        if (w[i] < lo) lo = w[i];
        if (w[i] > hi) hi = w[i];
        e += (double)w[i] * w[i];
    }
    const float mid = 0.5f * (lo + hi);
    int first = -1, last = -1, count = 0, up = 0;
    for (int i = 1; i < n; ++i)
        if (w[i - 1] <= mid && w[i] > mid) {
            if (first < 0) first = i;
            else ++count;
            last = i;
        }
    for (int i = first < 0 ? 0 : first; i < last; ++i) /* whole cycles only */
        up += w[i] > mid;
    tick_look r = { sqrt(e / n), last > first ? (double)up / (last - first) : 0.0,
                    last > first ? (double)RATE * count / (last - first) : 0.0 };
    return r;
}

static double semis(double hz, double ref) { return 12.0 * log2(hz / ref); }

static const float k_home[SC_MACROS] = { 0.3f, 0.25f, 0.0f, 0.0f };
#define C5 523.2511306

static void test_flip_lead(void)
{
    static const double want[16] = { .125, .125, .5, .5, .125, .125, .5, .5, .25, .25, .25, .25, .125, .125, .125, .125 };
    float *x = sig(SC_VOICE_FLIP_LEAD, 72, 50000, k_home, RATE, RATE, 512);
    for (int f = 0; f < 40; ++f) /* the second half goes round */
        CHECK_MSG(fabs(look(x, f).duty - want[f < 16 ? f : 8 + (f - 8) % 8]) < 0.03, "tick %d duty %f", f, look(x, f).duty);
    free(x);
}

static void test_hard_pluck(void)
{
    float *x = sig(SC_VOICE_HARD_PLUCK, 72, 50000, k_home, RATE / 2, RATE / 2, 512);
    CHECK(fabs(semis(look(x, 0).hz, C5) + 12.0) < 0.4 && fabs(semis(look(x, 1).hz, C5) + 12.0) < 0.4);
    for (int f = 2; f < 10; ++f)
        CHECK(fabs(semis(look(x, f).hz, C5)) < 0.4 && fabs(look(x, f).duty - 0.125) < 0.03);
    CHECK_MSG(look(x, 12).rms < 0.55 * look(x, 2).rms, "falls to %f", look(x, 12).rms / look(x, 2).rms);
    free(x);
}

/* One level: hard and soft notes are as loud, a held note does not fall, a ghost is short. The
 * noise under the start does follow velocity. */
static void test_kick_bass(void)
{
    float *hard = sig(SC_VOICE_KICK_BASS, 45, 65535, k_home, RATE, RATE, 512);
    float *soft = sig(SC_VOICE_KICK_BASS, 45, 36000, k_home, RATE, RATE, 512);
    float *ghost = sig(SC_VOICE_KICK_BASS, 45, 24000, k_home, RATE, RATE, 512);
    double a = 0.0, b = 0.0, c = 0.0, g = 0.0, start = 0.0;
    for (size_t i = 0; i < RATE / 5; ++i) {
        a += pow(hard[RATE / 10 + i], 2.0);
        b += pow(hard[RATE * 7 / 10 + i], 2.0);
        c += pow(soft[RATE / 10 + i], 2.0);
        g += pow(ghost[RATE / 10 + i], 2.0);
    }
    for (size_t i = 0; i < 1200; ++i)
        start += fabs((double)hard[i] - soft[i]);
    CHECK_MSG(fabs(b / a - 1.0) < 0.02 && fabs(c / a - 1.0) < 0.001, "level %f %f", b / a, c / a);
    CHECK(g == 0.0 && start > 1.0);
    /* it falls into its note like a drum: half a cycle is far shorter at the start */
    int zero[3] = { 0 }, k = 0;
    for (size_t i = 1700; i < RATE && k < 3; ++i) /* the noise is over */
        if (hard[i - 1] <= 0.0f && hard[i] > 0.0f) zero[k++] = (int)i;
    const double late = (double)RATE / (zero[2] - zero[1]);
    CHECK_MSG(fabs(semis(late, 110.0)) < 1.5, "settles at %f Hz", late);
    free(hard); free(soft); free(ghost);
}

/* The register's cycle is the note's: every period is the last one again, and the spectrum is flat
 * where a pulse falls away. */
static void test_tin_buzz(void)
{
    const float m[SC_MACROS] = { 0.3f, 0.0f, 0.0f, 0.0f };
    static const uint8_t pitch[3] = { 60, 72, 84 };
    for (int k = 0; k < 3; ++k) {
        float *x = sig(SC_VOICE_TIN_BUZZ, pitch[k], 50000, m, RATE, RATE, 512);
        const double hz = 440.0 * pow(2.0, (pitch[k] - 69) / 12.0);
        double h[13] = { 0.0 }, all = 0.0, sum = 0.0;
        const size_t from = RATE / 40, n = RATE / 12;
        for (size_t i = 0; i < n; ++i) all += (double)x[from + i] * x[from + i];
        for (int q = 1; q <= 12; ++q) {
            double re = 0.0, im = 0.0;
            for (size_t i = 0; i < n; ++i) {
                const double w = 6.283185307179586 * q * hz * (double)i / RATE;
                re += x[from + i] * cos(w);
                im += x[from + i] * sin(w);
            }
            h[q] = 2.0 * (re * re + im * im) / ((double)n * (double)n);
            sum += h[q];
        }
        CHECK_MSG(h[8] > 0.25 * h[1] && h[1] > 0.0, "harmonic 8 against 1: %f", h[8] / h[1]);
        CHECK_MSG(sum * (double)n / all > (k == 0 ? 0.2 : k == 1 ? 0.4 : 0.7), "in tune: %f", sum * (double)n / all);
        free(x);
    }
}

static void test_chord_buzz(void)
{
    static const double step[3] = { 0.0, 7.0, 12.0 };
    float *x = sig(SC_VOICE_CHORD_BUZZ, 72, 50000, k_home, RATE, RATE, 512);
    for (int f = 0; f < 45; ++f)
        CHECK_MSG(fabs(semis(look(x, f).hz, C5) - step[f % 3]) < 0.4, "tick %d at %f", f, semis(look(x, f).hz, C5));
    free(x);
}

/* Held it is one note; let go, it comes back twice, quieter, with silence between. */
static void test_echo_lead(void)
{
    const size_t hold = 24u * FRAME, n = RATE * 5u / 4u;
    float *x = sig(SC_VOICE_ECHO_LEAD, 72, 50000, k_home, hold, n, 512), *wet;
    const double note = look(x, 20).rms, one = look(x, 30).rms, two = look(x, 41).rms;
    CHECK_MSG(one > 0.3 * note && one < 0.6 * note && two > 0.1 * note && two < 0.6 * one, "%f %f %f", note, one, two);
    CHECK(look(x, 25).rms < 0.05 * two && look(x, 37).rms == 0.0 && look(x, 48).rms == 0.0);
    CHECK(fabs(semis(look(x, 30).hz, C5)) < 0.6);
    const float space[SC_MACROS] = { 0.3f, 0.25f, 0.0f, 1.0f };
    wet = sig(SC_VOICE_ECHO_LEAD, 72, 50000, space, hold, n, 512);
    CHECK(look(wet, 30).rms > 1.4 * one && look(wet, 41).rms > 1.4 * two);
    CHECK(!memcmp(wet, x, hold * sizeof(float))); /* Space is the echo and nothing else */
    free(x); free(wet);
}

static void test_trill_lead(void)
{
    float *x = sig(SC_VOICE_TRILL_LEAD, 72, 50000, k_home, RATE, RATE, 512);
    for (int f = 0; f < 15; ++f)
        CHECK_MSG(fabs(semis(look(x, f).hz, C5) + (f < 8 && f % 4 >= 2 ? 1.0 : 0.0)) < 0.2, "tick %d", f);
    int up = 0, down = 0, turns = 0, was = 0;
    for (int f = 17; f < 59; ++f) { /* two pitches, nothing between */
        const double s = semis(look(x, f).hz, C5);
        CHECK_MSG(fabs(fabs(s) - 0.25) < 0.15, "vibrato tick %d at %f", f, s);
        const int is = s > 0.0 ? 1 : -1;
        up += is > 0; down += is < 0; turns += was && is != was;
        was = is;
    }
    CHECK_MSG(abs(up - down) <= 6 && turns >= 8 && turns <= 12, "%d up %d down %d turns", up, down, turns);
    free(x);
}

/* Still for five ticks, then the same interval down on every tick; faster with Motion, and silent
 * once the channel's longest period is passed. */
static void test_dive_stab(void)
{
    const float still[SC_MACROS] = { 0.3f, 0.0f, 0.0f, 0.0f }, fast[SC_MACROS] = { 0.3f, 0.0f, 1.0f, 0.0f };
    float *x = sig(SC_VOICE_DIVE_STAB, 72, 50000, still, RATE / 20, RATE, 512);
    float *y = sig(SC_VOICE_DIVE_STAB, 60, 50000, fast, RATE / 20, RATE, 512);
    for (int f = 0; f < 5; ++f)
        CHECK(fabs(semis(look(x, f).hz, C5)) < 0.2);
    for (int f = 7; f < 20; ++f)
        CHECK_MSG(fabs(semis(look(x, f).hz, C5) + 0.5368 * (f - 5)) < 0.4, "tick %d at %f", f, semis(look(x, f).hz, C5));
    CHECK(semis(look(y, 9).hz, C5 / 2.0) < -6.0);
    CHECK(look(x, 20).rms > 0.0 && look(y, 25).rms == 0.0);
    free(x); free(y);
}

/* All of them: any block size, every macro corner, every rate it may be asked for, and a loop that
 * comes round the same with the sound on each seat. */
static void test_signatures(void)
{
    for (int id = SC_VOICE_FLIP_LEAD; id <= SC_VOICE_DIVE_STAB; ++id) {
        CHECK(sc_voice_name(SC_ENGINE_CHIP, (uint8_t)id) != NULL);
        for (int c = 0; c < 16; ++c) {
            const float m[SC_MACROS] = { (float)(c & 1), (float)((c >> 1) & 1), (float)((c >> 2) & 1), (float)((c >> 3) & 1) };
            const uint8_t p = (uint8_t)(24 + 6 * c);
            const size_t n = 3u * RATE;
            float *a = sig((uint8_t)id, p, 65535, m, RATE / 4, n, 512), *b = sig((uint8_t)id, p, 65535, m, RATE / 4, n, 61);
            float peak = 0.0f;
            for (size_t i = 0; i < n; ++i) {
                CHECK(isfinite(a[i]));
                if (fabsf(a[i]) > peak) peak = fabsf(a[i]);
            }
            CHECK_MSG(!memcmp(a, b, n * sizeof(float)), "%d corner %d: block size", id, c);
            CHECK_MSG(peak > 0.05f && peak < 2.2f && a[n - 1] == 0.0f, "%d corner %d: peak %f", id, c, (double)peak);
            free(a); free(b);
        }
        static const uint32_t rate[3] = { 48000u, 44100u, 32000u };
        for (int r = 0; r < 3; ++r) {
            sc_song s;
            sc_song_demo(&s);
            for (int i = 0; i < SC_MAX_SEATS; ++i)
                if (s.seats[i].role != SC_SEAT_DRUMS)
                    CHECK(sc_seat_set_voice(&s.seats[i], (uint8_t)id));
            const size_t L = (size_t)sc_song_loop_frames(&s, rate[r]);
            test_engine t = te_make(rate[r], 512u);
            te_post_song(&t, &s);
            te_post(&t, SC_CMD_PLAY);
            float *b = te_render(&t, 3 * L, 512);
            CHECK_MSG(!memcmp(b + 2 * L, b + 4 * L, sizeof(float) * 2 * L), "%d does not repeat at %u", id, rate[r]);
            CHECK(buf_finite(b, 6 * L));
            free(b);
            te_free(&t);
        }
    }
}

int main(void)
{
    test_flip_lead();
    test_hard_pluck();
    test_kick_bass();
    test_tin_buzz();
    test_chord_buzz();
    test_echo_lead();
    test_trill_lead();
    test_dive_stab();
    test_signatures();

    /* Duty zones of the Tone macro. */
    const float tones[4] = { 0.1f, 0.3f, 0.5f, 0.7f };
    const double duty[4] = { 0.125, 0.25, 0.5, 0.75 };
    for (int z = 0; z < 4; ++z) {
        float *b = play_note(SC_SEAT_CHORDS, 57, tones[z], 0.0f, 0.0f, RATE / 2);
        double f = fraction_high(b, RATE / 10, RATE / 2);
        CHECK_MSG(fabs(f - duty[z]) < 0.03, "zone %d duty %.3f want %.3f", z, f, duty[z]);
        CHECK(buf_finite(b, RATE));
        CHECK(buf_peak(b, RATE) < 0.95f);
        int mn, mx;
        int n = crossings(b, RATE / 10, RATE / 2, &mn, &mx);
        /* A3 = 220 Hz over 0.4 s */
        CHECK_MSG(n >= 86 && n <= 90, "zone %d crossings %d", z, n);
        free(b);
    }

    /* Bass part uses the 16-level triangle: count distinct plateau levels. */
    {
        float *b = play_note(SC_SEAT_BASS, 36, 0.3f, 0.0f, 0.0f, RATE / 2);
        float levels[64];
        int nlev = 0;
        size_t run = 1;
        for (size_t i = RATE / 10 + 1; i < RATE / 2; ++i) {
            if (b[2 * i] == b[2 * (i - 1)]) {
                if (++run == 8) {
                    float v = b[2 * i];
                    bool seen = false;
                    for (int k = 0; k < nlev; ++k)
                        if (levels[k] == v) seen = true;
                    if (!seen && nlev < 64) levels[nlev++] = v;
                }
            } else {
                run = 1;
            }
        }
        CHECK_MSG(nlev >= 15 && nlev <= 16, "triangle plateau levels %d", nlev);
        free(b);
    }

    /* Noise through Tone: aperiodic, so crossing intervals vary widely. */
    {
        float *b = play_note(SC_SEAT_LEAD, 60, 0.9f, 0.0f, 0.0f, RATE / 2);
        int mn, mx;
        crossings(b, RATE / 10, RATE / 2, &mn, &mx);
        CHECK(buf_peak(b, RATE) > 0.05f);
        CHECK_MSG(mx > 4 * mn, "noise intervals %d..%d", mn, mx);
        free(b);
    }

    /* Shape: no decay at 0, clear decay at 0.8. */
    {
        float *hold = play_note(SC_SEAT_CHORDS, 69, 0.5f, 0.0f, 0.0f, RATE);
        float *dec = play_note(SC_SEAT_CHORDS, 69, 0.5f, 0.8f, 0.0f, RATE);
        float h0 = buf_peak(hold + 2 * 2400, 4800), h1 = buf_peak(hold + 2 * 40000, 4800);
        float d0 = buf_peak(dec + 2 * 2400, 4800), d1 = buf_peak(dec + 2 * 40000, 4800);
        CHECK_MSG(fabsf(h0 - h1) < 1e-4f, "hold %f -> %f", (double)h0, (double)h1);
        CHECK_MSG(d1 < 0.5f * d0, "decay %f -> %f", (double)d0, (double)d1);
        free(hold);
        free(dec);
    }

    /* Motion: steady pitch before the vibrato onset, wobble after it. */
    {
        float *b = play_note(SC_SEAT_CHORDS, 69, 0.5f, 0.0f, 1.0f, RATE);
        int mn, mx;
        crossings(b, 2400, RATE / 5, &mn, &mx);
        CHECK_MSG(mx - mn <= 1, "before onset %d..%d", mn, mx);
        crossings(b, (size_t)(RATE * 0.6), RATE, &mn, &mx);
        CHECK_MSG(mx - mn >= 4, "after onset %d..%d", mn, mx);
        free(b);
    }

    /* Native character: the DC blocker removes the offset of a narrow pulse. */
    {
        test_engine t = te_make(RATE, 512u);
        sc_song s;
        patch_song(&s, SC_SEAT_CHORDS, 0.1f, 0.0f, 0.0f);
        s.seats[SC_SEAT_CHORDS].patch.character = SC_CHAR_NATIVE;
        te_post_song(&t, &s);
        te_post_note(&t, SC_CMD_NOTE_ON, SC_SEAT_CHORDS, 57, 65535);
        float *b = te_render(&t, 2 * RATE, 512);
        double sum = 0.0;
        for (size_t i = RATE; i < 2 * RATE; ++i)
            sum += b[2 * i];
        double mean = sum / RATE;
        CHECK_MSG(fabs(mean) < 1e-3, "native mean %f", mean);
        free(b);
        te_free(&t);
    }

    /* Click-free note off: the release ramp is gradual, then exact silence. */
    {
        test_engine t = te_make(RATE, 64u);
        sc_song s;
        patch_song(&s, SC_SEAT_CHORDS, 0.5f, 0.0f, 0.0f);
        te_post_song(&t, &s);
        free(te_render(&t, 960, 480));
        te_post_note(&t, SC_CMD_NOTE_ON, SC_SEAT_CHORDS, 69, 65535);
        float *on = te_render(&t, 4800, 64);
        float sustain = buf_peak(on + 2 * 2400, 4800);
        te_post_note(&t, SC_CMD_NOTE_OFF, SC_SEAT_CHORDS, 69, 0);
        float *off = te_render(&t, 4800, 64);
        float first_ms = buf_peak(off, 2 * 48);
        float mid = buf_peak(off + 2 * 240, 2 * 48);
        CHECK_MSG(first_ms > 0.8f * sustain, "level fell at once: %f of %f",
                  (double)first_ms, (double)sustain);
        CHECK_MSG(mid < 0.75f * sustain && mid > 0.25f * sustain, "mid release %f",
                  (double)mid);
        CHECK(buf_peak(off + 2 * 1200, 2 * 3600) == 0.0f);
        free(on);
        free(off);
        te_free(&t);
    }
    return test_finish("test_chip");
}
