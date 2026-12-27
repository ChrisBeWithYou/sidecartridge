/* Chip engine on a drums seat: every drum voice sounds, ends in exact silence, is
 * deterministic, follows velocity, and sits in the right part of the spectrum. */
#include "test_util.h"
#include "sc_internal.h"
#include "band_tables.h"

#define RATE  48000u
#define SEAT  7u
#define LEAD  600u          /* frames rendered before the hit, to settle the seat gain */
#define LONG  (4u * RATE)

/* Velocities the drummer uses, from the band table's hit percentages. */
#define V_ACCENT ((uint16_t)(65535u * 95u / 100u))
#define V_NORMAL ((uint16_t)(65535u * 78u / 100u))
#define V_GHOST  ((uint16_t)(65535u * 32u / 100u))
#define V_CHORD  47000u     /* a medium-accent chord note */

enum { IDS = SC_BAND_DV_COUNT };

static const char *const k_name[IDS] = {
    "kick", "snare", "cross-stick", "closed hat", "open hat", "pedal hat", "ride", "crash",
    "low tom", "mid tom", "high tom", "floor tom"
};

/* Longest time to exact silence at the default patch and normal velocity, ms. */
static const int k_max_ms[IDS] = { 300, 230, 60, 80, 450, 70, 550, 1450, 380, 340, 300, 440 };

static void drum_song(sc_song *s, float tone, float shape, float motion)
{
    sc_song_demo(s);
    sc_seat_default(&s->seats[SEAT], SC_SEAT_DRUMS);
    s->seats[SEAT].level = 1.0f / SC_OUTPUT_GAIN; /* the sound itself, not the limiter */
    s->seats[SEAT].patch.character = SC_CHAR_CLEAN; /* no DC blocker: zeros stay zeros */
    s->seats[SEAT].patch.macros[SC_MACRO_TONE] = tone;
    s->seats[SEAT].patch.macros[SC_MACRO_SHAPE] = shape;
    s->seats[SEAT].patch.macros[SC_MACRO_MOTION] = motion;
    s->seats[0].level = 1.0f / SC_OUTPUT_GAIN;
    s->seats[0].muted = 0;
    s->seats[0].patch.character = SC_CHAR_CLEAN;
}

static void drum_song_default(sc_song *s)
{
    sc_seat d;
    sc_seat_default(&d, SC_SEAT_DRUMS);
    drum_song(s, d.patch.macros[0], d.patch.macros[1], d.patch.macros[2]);
}

static float *hit(const sc_song *s, uint32_t rate, uint32_t block, uint8_t id, uint16_t vel,
                  size_t frames)
{
    test_engine t = te_make(rate, 512u);
    te_post_song(&t, s);
    free(te_render(&t, LEAD, LEAD > 512u ? 512u : LEAD));
    te_post_note(&t, SC_CMD_NOTE_ON, SEAT, id, vel);
    float *b = te_render(&t, frames, block);
    sc_stats st;
    sc_engine_stats(t.e, &st);
    if (frames >= 3u * rate)
        CHECK_MSG(st.voices_active == 0, "id %d still holds a voice", id);
    te_free(&t);
    return b;
}

/* Frames up to and including the last non-zero sample. */
static size_t length_of(const float *b, size_t frames)
{
    while (frames > 0 && b[2 * (frames - 1)] == 0.0f)
        --frames;
    return frames;
}

static double energy(const float *b, size_t frames)
{
    double e = 0.0;
    for (size_t i = 0; i < frames; ++i)
        e += (double)b[2 * i] * b[2 * i];
    return e;
}

/* First-difference energy over energy: near 0 for low sounds, 2 for white noise,
 * toward 4 for the top of the band. */
static double brightness(const float *b, size_t frames)
{
    double d = 0.0;
    for (size_t i = 1; i < frames; ++i) {
        double x = (double)b[2 * i] - b[2 * (i - 1)];
        d += x * x;
    }
    return d / (energy(b, frames) + 1e-30);
}

static float max_step(const float *b, size_t from, size_t to)
{
    float m = 0.0f;
    for (size_t i = from; i < to; ++i) {
        float d = fabsf(b[2 * i] - b[2 * (i - 1)]);
        if (d > m) m = d;
    }
    return m;
}

int main(void)
{
    sc_song s;
    drum_song_default(&s);

    /* Reference: one chord note at the same seat level. */
    float chord_peak;
    {
        test_engine t = te_make(RATE, 512u);
        te_post_song(&t, &s);
        free(te_render(&t, LEAD, 512));
        te_post_note(&t, SC_CMD_NOTE_ON, 0, 60, V_CHORD);
        float *b = te_render(&t, RATE / 2, 512);
        chord_peak = buf_peak(b, RATE);
        free(b);
        te_free(&t);
    }
    printf("chord note peak %.3f\n", (double)chord_peak);

    double bright[IDS];
    float peak[IDS];
    for (uint8_t id = 0; id < IDS; ++id) {
        float *b = hit(&s, RATE, 512, id, V_NORMAL, LONG);
        size_t len = length_of(b, LONG);
        peak[id] = buf_peak(b, 2 * LONG);
        bright[id] = brightness(b, len);
        printf("%-11s peak %.3f (%+.1f dB to chord)  %4.0f ms  brightness %.3f\n", k_name[id],
               (double)peak[id], 20.0 * log10((double)(peak[id] / chord_peak)),
               1000.0 * (double)len / RATE, bright[id]);
        CHECK(buf_finite(b, 2 * LONG));
        CHECK_MSG(peak[id] > 0.05f && peak[id] < 0.7f, "%s peak %f", k_name[id], (double)peak[id]);
        CHECK_MSG(len > RATE / 50 && len <= (size_t)k_max_ms[id] * RATE / 1000, "%s length %zu",
                  k_name[id], len);
        /* Starts from zero and lands on zero without a jump. */
        CHECK_MSG(fabsf(b[0]) < 0.1f, "%s first sample %f", k_name[id], (double)b[0]);
        CHECK_MSG(max_step(b, len - 24, len + 1) < 0.05f, "%s ends with a step", k_name[id]);

        /* Same samples from another engine and other block sizes. */
        float *b2 = hit(&s, RATE, 77, id, V_NORMAL, LONG);
        CHECK_MSG(memcmp(b, b2, sizeof(float) * 2 * LONG) == 0, "%s not deterministic", k_name[id]);
        free(b2);

        /* Velocity tiers: at least 2 dB, then at least 8 dB apart. */
        float *acc = hit(&s, RATE, 512, id, V_ACCENT, LONG);
        float *gho = hit(&s, RATE, 512, id, V_GHOST, LONG);
        double en = energy(b, LONG), ea = energy(acc, LONG), eg = energy(gho, LONG);
        CHECK_MSG(ea > 1.58 * en, "%s accent/normal energy %f", k_name[id], ea / en);
        CHECK_MSG(en > 6.3 * eg && eg > 0.0, "%s normal/ghost energy %f", k_name[id], en / eg);
        CHECK(buf_peak(gho, 2 * LONG) > 0.01f);
        free(acc);
        free(gho);
        free(b);
    }

    /* Kick and snare need no special case in the mix: within 3 dB of a chord note. */
    CHECK(peak[SC_BAND_DV_KICK] > 0.708f * chord_peak && peak[SC_BAND_DV_KICK] < 1.413f * chord_peak);
    CHECK(peak[SC_BAND_DV_SNARE] > 0.708f * chord_peak && peak[SC_BAND_DV_SNARE] < 1.413f * chord_peak);

    /* Spectrum: kick and toms low, snare between, hats and ride high; toms in order. */
    CHECK(bright[SC_BAND_DV_KICK] < 0.05);
    CHECK(bright[SC_BAND_DV_TOM_HI] < 0.05);
    CHECK(bright[SC_BAND_DV_TOM_FLOOR] < bright[SC_BAND_DV_TOM_LOW]);
    CHECK(bright[SC_BAND_DV_TOM_LOW] < bright[SC_BAND_DV_TOM_MID]);
    CHECK(bright[SC_BAND_DV_TOM_MID] < bright[SC_BAND_DV_TOM_HI]);
    CHECK(bright[SC_BAND_DV_SNARE] > 10.0 * bright[SC_BAND_DV_KICK]);
    CHECK(bright[SC_BAND_DV_HH_CLOSED] > 1.5 && bright[SC_BAND_DV_HH_OPEN] > 1.5);
    CHECK(bright[SC_BAND_DV_HH_CLOSED] > 2.0 * bright[SC_BAND_DV_SNARE]);
    CHECK(bright[SC_BAND_DV_HH_PEDAL] < bright[SC_BAND_DV_HH_CLOSED]);
    CHECK(bright[SC_BAND_DV_RIDE] > 1.5);

    /* Unknown ids: the same quiet hat, below the closed hat but audible. */
    {
        const uint8_t unknown[4] = { SC_BAND_DV_ALL, SC_BAND_DV_ALL + 1, 60, 127 };
        float *first = hit(&s, RATE, 512, unknown[0], V_NORMAL, LONG);
        float p = buf_peak(first, 2 * LONG);
        CHECK_MSG(p > 0.02f && p < 0.75f * peak[SC_BAND_DV_HH_CLOSED], "unknown peak %f", (double)p);
        for (int i = 1; i < 4; ++i) {
            float *b = hit(&s, RATE, 512, unknown[i], V_NORMAL, LONG);
            CHECK(memcmp(first, b, sizeof(float) * 2 * LONG) == 0);
            free(b);
        }
        free(first);
    }

    /* Macro corners at every supported rate: finite, audible, bounded, and over. */
    const uint32_t rates[3] = { 48000u, 44100u, 32000u };
    for (int r = 0; r < 3; ++r)
        for (int m = 0; m < 8; ++m)
            for (uint8_t id = 0; id < IDS; ++id) {
                sc_song c;
                drum_song(&c, m & 1 ? 1.0f : 0.0f, m & 2 ? 1.0f : 0.0f, m & 4 ? 1.0f : 0.0f);
                size_t n = 3u * rates[r];
                float *b = hit(&c, rates[r], 512, id, 65535, n);
                float p = buf_peak(b, 2 * n);
                size_t len = length_of(b, n);
                CHECK_MSG(buf_finite(b, 2 * n) && p > 0.05f && p < 0.94f,
                          "%s corner %d rate %u peak %f", k_name[id], m, rates[r], (double)p);
                CHECK_MSG(len > 0 && len < n, "%s corner %d length %zu", k_name[id], m, len);
                CHECK_MSG(max_step(b, len - 16, len + 1) < 0.08f, "%s corner %d ends with a step",
                          k_name[id], m);
                free(b);
            }

    /* Macro directions. */
    {
        sc_song a, b;
        drum_song(&a, 0.0f, 0.25f, 0.0f);
        drum_song(&b, 1.0f, 0.25f, 0.0f);
        float *lo = hit(&a, RATE, 512, SC_BAND_DV_SNARE, V_NORMAL, LONG);
        float *hi = hit(&b, RATE, 512, SC_BAND_DV_SNARE, V_NORMAL, LONG);
        CHECK(brightness(hi, LONG) > 1.3 * brightness(lo, LONG));
        free(lo);
        free(hi);
        drum_song(&a, 0.3f, 0.0f, 0.0f);
        drum_song(&b, 0.3f, 1.0f, 0.0f);
        lo = hit(&a, RATE, 512, SC_BAND_DV_CRASH, V_NORMAL, LONG);
        hi = hit(&b, RATE, 512, SC_BAND_DV_CRASH, V_NORMAL, LONG);
        CHECK(length_of(lo, LONG) > 2 * length_of(hi, LONG));
        free(lo);
        free(hi);
    }

    /* Note off: ignored by the snare, closes the open hat quickly. */
    for (int k = 0; k < 2; ++k) {
        uint8_t id = k ? SC_BAND_DV_HH_OPEN : SC_BAND_DV_SNARE;
        float *full = hit(&s, RATE, 480, id, V_NORMAL, LONG);
        test_engine t = te_make(RATE, 512u);
        te_post_song(&t, &s);
        free(te_render(&t, LEAD, 512));
        te_post_note(&t, SC_CMD_NOTE_ON, SEAT, id, V_NORMAL);
        float *head = te_render(&t, 2400, 480);
        te_post_note(&t, SC_CMD_NOTE_OFF, SEAT, id, 0);
        float *tail = te_render(&t, RATE, 480);
        CHECK(memcmp(head, full, sizeof(float) * 2 * 2400) == 0);
        if (k) {
            CHECK(buf_peak(tail, 2 * 48) > 0.0f);
            CHECK(buf_peak(tail + 2 * 720, 2 * (RATE - 720)) == 0.0f); /* gone in 15 ms */
        } else {
            CHECK(memcmp(tail, full + 2 * 2400, sizeof(float) * 2 * RATE) == 0);
        }
        free(full);
        free(head);
        free(tail);
        te_free(&t);
    }

    /* A closed hat on the same tick as an open hat does not cut it. */
    {
        float *open = hit(&s, RATE, 480, SC_BAND_DV_HH_OPEN, V_NORMAL, RATE);
        test_engine t = te_make(RATE, 512u);
        te_post_song(&t, &s);
        free(te_render(&t, LEAD, 512));
        te_post_note(&t, SC_CMD_NOTE_ON, SEAT, SC_BAND_DV_HH_OPEN, V_NORMAL);
        te_post_note(&t, SC_CMD_NOTE_ON, SEAT, SC_BAND_DV_HH_CLOSED, V_NORMAL);
        float *both = te_render(&t, RATE, 480);
        CHECK(memcmp(both, open, sizeof(float) * 2 * 1000) != 0);
        /* once the closed hat is over, only the open one is left, untouched */
        CHECK(memcmp(both + 2 * 4800, open + 2 * 4800, sizeof(float) * 2 * (RATE - 4800)) == 0);
        CHECK(buf_peak(both + 2 * 4800, 4800) > 0.02f);
        free(open);
        free(both);
        te_free(&t);
    }

    /* A new macro setting posted mid-hit leaves the sounding hit alone. */
    {
        sc_song other;
        drum_song(&other, 1.0f, 1.0f, 1.0f);
        float *full = hit(&s, RATE, 480, SC_BAND_DV_CRASH, V_NORMAL, LONG);
        test_engine t = te_make(RATE, 512u);
        te_post_song(&t, &s);
        free(te_render(&t, LEAD, 512));
        te_post_note(&t, SC_CMD_NOTE_ON, SEAT, SC_BAND_DV_CRASH, V_NORMAL);
        float *a = te_render(&t, 4800, 480);
        te_post_song(&t, &other);
        float *b = te_render(&t, RATE, 480);
        CHECK(memcmp(a, full, sizeof(float) * 2 * 4800) == 0);
        CHECK(memcmp(b, full + 2 * 4800, sizeof(float) * 2 * RATE) == 0);
        free(full);
        free(a);
        free(b);
        te_free(&t);
    }

    /* Stealing with a cap of one: a low tom taken by a pedal hat (small steps of its
     * own) must not jump at the hand-over, and the voice still ends. */
    {
        sc_song c;
        drum_song_default(&c);
        c.seats[SEAT].voice_cap = 1;
        float *alone = hit(&c, RATE, 512, SC_BAND_DV_HH_PEDAL, V_NORMAL, LONG);
        test_engine t = te_make(RATE, 512u);
        te_post_song(&t, &c);
        free(te_render(&t, LEAD, 512));
        te_post_note(&t, SC_CMD_NOTE_ON, SEAT, SC_BAND_DV_TOM_LOW, 65535);
        float *a = te_render(&t, 1000, 500);
        te_post_note(&t, SC_CMD_NOTE_ON, SEAT, SC_BAND_DV_HH_PEDAL, V_NORMAL);
        float *b = te_render(&t, LONG, 512);
        CHECK(fabsf(a[2 * 999]) > 0.1f); /* the hand-over happens at a real level */
        CHECK_MSG(fabsf(b[0] - a[2 * 999]) < 0.05f, "hand-over step %f",
                  (double)fabsf(b[0] - a[2 * 999]));
        /* After the 2 ms fade the hit is exactly the hit on its own. */
        CHECK(memcmp(b + 2 * 120, alone + 2 * 120, sizeof(float) * 2 * (LONG - 120)) == 0);
        free(alone);
        free(a);
        free(b);
        te_free(&t);
    }
    /* And a chord note that takes a drum's voice: fill the pool with crashes. */
    {
        test_engine t = te_make(RATE, 512u);
        sc_song c;
        drum_song_default(&c);
        c.seats[SEAT].level = 0.02f;
        c.seats[0].level = 0.2f;
        te_post_song(&t, &c);
        for (int i = 0; i < SC_MAX_VOICES; ++i)
            te_post_note(&t, SC_CMD_NOTE_ON, SEAT, SC_BAND_DV_CRASH, V_NORMAL);
        free(te_render(&t, 480, 480));
        te_post_note(&t, SC_CMD_NOTE_ON, 0, 60, V_CHORD);
        float *a = te_render(&t, 3 * RATE, 512);
        CHECK(buf_finite(a, 6 * RATE));
        /* the crashes are over by 1.5 s; the held chord note is not */
        CHECK(buf_peak(a + 3 * RATE, RATE / 2) > 0.001f);
        te_post_note(&t, SC_CMD_NOTE_OFF, 0, 60, 0);
        float *b = te_render(&t, RATE, 512);
        CHECK(buf_peak(b + RATE, RATE) == 0.0f);
        free(a);
        free(b);
        te_free(&t);
    }
    return test_finish("test_chip_drums");
}
