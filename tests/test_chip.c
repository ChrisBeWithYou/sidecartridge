/* Chip engine: duty cycles, stepped triangle bass, noise, envelope, vibrato,
 * click-free note on and off. Rendered offline through the public API. */
#include "test_util.h"

#define RATE 48000u

/* A stopped song that only supplies patches: live notes use its part settings. */
static void patch_song(sc_song *s, uint8_t part, float tone, float shape, float motion)
{
    sc_song_demo(s);
    for (int p = 0; p < SC_MAX_PARTS; ++p) {
        s->parts[p].muted = 0;
        s->parts[p].level = 1.0f;
        s->parts[p].patch.character = SC_CHAR_CLEAN;
    }
    s->parts[part].patch.macros[SC_MACRO_TONE] = tone;
    s->parts[part].patch.macros[SC_MACRO_SHAPE] = shape;
    s->parts[part].patch.macros[SC_MACRO_MOTION] = motion;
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

int main(void)
{
    /* Duty zones of the Tone macro. */
    const float tones[4] = { 0.1f, 0.3f, 0.5f, 0.7f };
    const double duty[4] = { 0.125, 0.25, 0.5, 0.75 };
    for (int z = 0; z < 4; ++z) {
        float *b = play_note(SC_PART_CHORDS, 57, tones[z], 0.0f, 0.0f, RATE / 2);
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
        float *b = play_note(SC_PART_BASS, 36, 0.3f, 0.0f, 0.0f, RATE / 2);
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
        float *b = play_note(SC_PART_LEAD, 60, 0.9f, 0.0f, 0.0f, RATE / 2);
        int mn, mx;
        crossings(b, RATE / 10, RATE / 2, &mn, &mx);
        CHECK(buf_peak(b, RATE) > 0.05f);
        CHECK_MSG(mx > 4 * mn, "noise intervals %d..%d", mn, mx);
        free(b);
    }

    /* Shape: no decay at 0, clear decay at 0.8. */
    {
        float *hold = play_note(SC_PART_CHORDS, 69, 0.5f, 0.0f, 0.0f, RATE);
        float *dec = play_note(SC_PART_CHORDS, 69, 0.5f, 0.8f, 0.0f, RATE);
        float h0 = buf_peak(hold + 2 * 2400, 4800), h1 = buf_peak(hold + 2 * 40000, 4800);
        float d0 = buf_peak(dec + 2 * 2400, 4800), d1 = buf_peak(dec + 2 * 40000, 4800);
        CHECK_MSG(fabsf(h0 - h1) < 1e-4f, "hold %f -> %f", (double)h0, (double)h1);
        CHECK_MSG(d1 < 0.5f * d0, "decay %f -> %f", (double)d0, (double)d1);
        free(hold);
        free(dec);
    }

    /* Motion: steady pitch before the vibrato onset, wobble after it. */
    {
        float *b = play_note(SC_PART_CHORDS, 69, 0.5f, 0.0f, 1.0f, RATE);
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
        patch_song(&s, SC_PART_CHORDS, 0.1f, 0.0f, 0.0f);
        s.parts[SC_PART_CHORDS].patch.character = SC_CHAR_NATIVE;
        te_post_song(&t, &s);
        te_post_note(&t, SC_CMD_NOTE_ON, SC_PART_CHORDS, 57, 65535);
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
        patch_song(&s, SC_PART_CHORDS, 0.5f, 0.0f, 0.0f);
        te_post_song(&t, &s);
        free(te_render(&t, 960, 480));
        te_post_note(&t, SC_CMD_NOTE_ON, SC_PART_CHORDS, 69, 65535);
        float *on = te_render(&t, 4800, 64);
        float sustain = buf_peak(on + 2 * 2400, 4800);
        te_post_note(&t, SC_CMD_NOTE_OFF, SC_PART_CHORDS, 69, 0);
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
