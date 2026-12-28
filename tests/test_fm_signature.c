/* The FM engine's signature sounds: brighter than their nearest older relatives by a stated measure,
 * not thinner up the keyboard, the same at every sample rate, on their pitch, usable at every macro
 * corner, and exact from loop to loop.
 *
 * "Edge" is the energy above a frequency as a part of all energy, in dB, up to 14 kHz: in the attack
 * (first 60 ms) or in the body (250 to 450 ms). */
#include "test_util.h"
#include "sc_internal.h"

#define PI 3.14159265358979
#define TOP_HZ 14000.0

typedef struct sound { uint8_t id, home, pitch; } sound;
static const sound k_new[] = {
    { SC_VOICE_SNAP_BASS, SC_SEAT_BASS, 36 },      { SC_VOICE_BOUNCE_BASS, SC_SEAT_BASS, 36 },
    { SC_VOICE_GRIT_BASS, SC_SEAT_BASS, 36 },      { SC_VOICE_GLASS_KEYS, SC_SEAT_CHORDS, 60 },
    { SC_VOICE_BITE_BRASS, SC_SEAT_SECTION, 64 },  { SC_VOICE_METAL_BELL, SC_SEAT_ARP, 72 },
    { SC_VOICE_LOG_MALLET, SC_SEAT_ARP, 72 },      { SC_VOICE_SCREAM_LEAD, SC_SEAT_LEAD, 76 },
    { SC_VOICE_HOLLOW_ORGAN, SC_SEAT_CHORDS, 60 }, { SC_VOICE_TWANG_PLUCK, SC_SEAT_CHORDS, 60 },
    { SC_VOICE_THIN_STRINGS, SC_SEAT_SECTION, 64 }, { SC_VOICE_TWIN_SQUARE, SC_SEAT_LEAD, 76 },
};
enum { NEW_COUNT = sizeof k_new / sizeof k_new[0] };

static double pitch_hz(int pitch) { return 440.0 * pow(2.0, (pitch - 69) / 12.0); }

/* One second: half held, half released. tone < 0 leaves the sound's own macros. */
static float *note(uint8_t id, uint8_t home, int pitch, uint32_t rate, float tone, float shape)
{
    const sc_engine_api *api = sc_engine_api_get(SC_ENGINE_FM);
    union { double d; void *p; uint8_t b[SC_VOICE_STATE_MAX]; } v;
    sc_seat s;
    sc_seat_default(&s, home);
    s.patch.engine = SC_ENGINE_FM;
    if (SC_VOICE_IS_INSTRUMENT(id)) CHECK(sc_seat_set_voice(&s, id));
    if (tone >= 0.0f) s.patch.macros[SC_MACRO_TONE] = tone;
    if (shape >= 0.0f) s.patch.macros[SC_MACRO_SHAPE] = shape;
    float *x = calloc(rate, sizeof(float));
    if (!x) exit(2);
    memset(&v, 0, sizeof v);
    api->voice_init(v.b, rate);
    api->note_on(v.b, id, (uint8_t)pitch, 50000, s.patch.macros);
    api->render(v.b, x, rate / 2);
    api->note_off(v.b);
    api->render(v.b, x + rate / 2, rate - rate / 2);
    return x;
}

/* Energy above `above` Hz, and energy away from every multiple of f0, in dB of the whole. */
static void measure(const float *x, uint32_t rate, double from, double to, double f0, double above,
                    double *edge, double *off)
{
    const int a = (int)(from * rate), n = (int)((to - from) * rate);
    double all = 1e-20, high = 1e-20, stray = 1e-20;
    for (int k = 1; (double)k * rate / n < TOP_HZ; ++k) {
        const double w = 2.0 * PI * k / n, c = 2.0 * cos(w), f = (double)k * rate / n;
        double s1 = 0.0, s2 = 0.0;
        for (int i = 0; i < n; ++i) {
            const double s = x[a + i] * (0.5 - 0.5 * cos(2.0 * PI * i / n)) + c * s1 - s2;
            s2 = s1;
            s1 = s;
        }
        const double e = s1 * s1 + s2 * s2 - c * s1 * s2;
        all += e;
        if (f > above) high += e;
        if (fabs(f - f0 * floor(f / f0 + 0.5)) > 12.5 + 0.0075 * f) stray += e;
    }
    if (edge) *edge = 10.0 * log10(high / all);
    if (off) *off = 10.0 * log10(stray / all);
}

static double edge_of(uint8_t id, uint8_t home, int pitch, uint32_t rate, bool body, double above)
{
    double e;
    float *x = note(id, home, pitch, rate, -1.0f, -1.0f);
    measure(x, rate, body ? 0.25 : 0.0, body ? 0.45 : 0.06, pitch_hz(pitch), above, &e, NULL);
    free(x);
    return e;
}

/* Each against the older FM sound nearest to it, on one note. above 0 = four times the pitch. */
static void test_relatives(void)
{
    static const struct { uint8_t at, old; bool body; double above, by, least; } k[] = {
        { 0, SC_VOICE_SLAP, false, 0.0, 6.0, -7.0 },
        { 1, SC_VOICE_SYNTH_BASS, false, 2000.0, 15.0, -22.0 },
        { 2, SC_VOICE_SYNTH_BASS, true, 0.0, 6.0, -14.0 },
        { 3, SC_SEAT_CHORDS, false, 0.0, 6.0, -10.0 },
        { 4, SC_VOICE_BRASS, false, 0.0, 5.0, -12.0 },
        { 5, SC_VOICE_BELLS, false, 0.0, 3.0, -5.5 },
        { 6, SC_VOICE_MARIMBA, false, 0.0, 6.0, -12.5 },
        { 7, SC_SEAT_LEAD, true, 0.0, 6.0, -6.5 },
        { 8, SC_VOICE_ORGAN, false, 0.0, 15.0, -12.0 },
        { 9, SC_VOICE_STEEL, false, 0.0, 4.0, -7.5 },
        { 10, SC_VOICE_STRINGS, true, 0.0, 2.5, -8.0 },
        { 11, SC_VOICE_SQUARE, false, 0.0, 4.0, -10.0 },
    };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; ++i) {
        const sound *s = &k_new[k[i].at];
        const double above = k[i].above > 0.0 ? k[i].above : 4.0 * pitch_hz(s->pitch);
        const double is = edge_of(s->id, s->home, s->pitch, 48000, k[i].body, above);
        const double was = edge_of(k[i].old, s->home, s->pitch, 48000, k[i].body, above);
        CHECK_MSG(is > was + k[i].by && is > k[i].least, "%s: edge %.1f dB, %s %.1f dB",
                  sc_voice_name(SC_ENGINE_FM, s->id), is, sc_voice_name(SC_ENGINE_FM, k[i].old), was);
    }
}

static void test_keyboard_and_rates(void)
{
    static const uint32_t rates[2] = { 44100, 32000 };
    for (int i = 0; i < NEW_COUNT; ++i) {
        const sound *s = &k_new[i];
        const char *name = sc_voice_name(SC_ENGINE_FM, s->id);
        const double f0 = pitch_hz(s->pitch);
        const double e = edge_of(s->id, s->home, s->pitch, 48000, false, 4.0 * f0);
        const double up = edge_of(s->id, s->home, s->pitch + 12, 48000, false, 8.0 * f0);
        CHECK_MSG(up > e - 3.5, "%s thins out: %.1f dB, an octave up %.1f dB", name, e, up);
        for (int r = 0; r < 2; ++r) {
            const double other = edge_of(s->id, s->home, s->pitch, rates[r], false, 4.0 * f0);
            CHECK_MSG(fabs(other - e) < 0.5, "%s at %u Hz: %.1f dB, not %.1f dB", name, rates[r], other, e);
        }
    }
}

/* Strong feedback has to growl on the note, not hiss. The bell's partials are off the pitch by design. */
static void test_on_pitch(void)
{
    static const uint32_t rates[3] = { 48000, 44100, 32000 };
    for (int i = 0; i < NEW_COUNT; ++i) {
        const sound *s = &k_new[i];
        if (s->id == SC_VOICE_METAL_BELL) continue;
        for (int r = 0; r < 3; ++r)
            for (int t = 0; t < 2; ++t) {
                double off;
                float *x = note(s->id, s->home, s->pitch, rates[r], t ? 1.0f : -1.0f, -1.0f);
                measure(x, rates[r], 0.25, 0.45, pitch_hz(s->pitch), TOP_HZ, NULL, &off);
                CHECK_MSG(off < (t ? -15.0 : -20.0), "%s off its pitch: %.1f dB at %u Hz, tone %d",
                          sc_voice_name(SC_ENGINE_FM, s->id), off, rates[r], t);
                free(x);
            }
    }
}

static void test_macros(void)
{
    for (int i = 0; i < NEW_COUNT; ++i) {
        const sound *s = &k_new[i];
        const char *name = sc_voice_name(SC_ENGINE_FM, s->id);
        for (int o = -12; o <= 12; o += 12) {
            double level[3];
            for (int t = 0; t < 3; ++t) {
                float *x = note(s->id, s->home, s->pitch + o, 48000, t == 0 ? -1.0f : (float)(t - 1), -1.0f);
                level[t] = 0.0;
                for (int k = 0; k < 48000; ++k) level[t] += (double)x[k] * x[k];
                free(x);
            }
            for (int t = 1; t < 3; ++t)
                CHECK_MSG(fabs(10.0 * log10(level[t] / level[0])) < 2.0, "%s: tone %d moves the level", name, t - 1);
            for (int c = 0; c < 4; ++c) {
                float *x = note(s->id, s->home, s->pitch + o, 48000, (float)(c & 1), (float)(c >> 1));
                const float peak = buf_peak(x, 48000);
                CHECK_MSG(buf_finite(x, 48000) && peak > 0.1f && peak < 1.3f, "%s corner %d: %f", name, c, (double)peak);
                free(x);
            }
        }
    }
}

/* One partial of a held note. */
static double partial(const float *x, double hz, double rate)
{
    const int n = 9600;
    double re = 0.0, im = 0.0;
    for (int i = 0; i < n; ++i) {
        const double w = x[4800 + i] * (0.5 - 0.5 * cos(2.0 * PI * i / n)), at = 2.0 * PI * hz * i / rate;
        re += w * cos(at);
        im += w * sin(at);
    }
    return sqrt(re * re + im * im);
}

static double second_partial(const float *x, int pitch, double rate)
{
    const double f = pitch_hz(pitch), two = 2.0 * f < 0.5 * rate ? 2.0 * f : rate - 2.0 * f; /* folded */
    return 20.0 * log10(partial(x, two, rate) / partial(x, f, rate));
}

/* The organ's first operator is heard itself. Its feedback is 0.12 cycles, times Tone, times velocity, and
 * nothing else: at full velocity no pitch takes any away. Its second partial comes of nothing but that (the
 * other pipes are at 3, 5 and 8), so it has to be that of one plain operator with so much feedback. */
static void test_touch(void)
{
    const sc_engine_api *api = sc_engine_api_get(SC_ENGINE_FM);
    static const uint16_t vel[4] = { 65535, 50000, 32768, 16384 };
    static const float tones[3] = { 0.0f, 0.3f, 1.0f };
    static const double by[3] = { 0.35, 1.0, 2.2 };
    static const struct { uint32_t rate; int pitch; } at[4] = { { 48000, 60 }, { 44100, 84 }, { 32000, 60 }, { 32000, 125 } };
    static float x[14400], y[14400];
    double worst = 0.0;
    for (int a = 0; a < 4; ++a)
        for (int t = 0; t < 3; ++t)
            for (int k = 0; k < 4; ++k) {
                const float macros[SC_MACROS] = { tones[t], 0.25f, 0.0f, 0.0f };
                const double rate = at[a].rate, cycles = 0.12 * by[t] * vel[k] / 65535.0;
                union { double d; void *p; uint8_t b[SC_VOICE_STATE_MAX]; } v;
                memset(&v, 0, sizeof v);
                memset(x, 0, sizeof x);
                api->voice_init(v.b, at[a].rate);
                api->note_on(v.b, SC_VOICE_HOLLOW_ORGAN, (uint8_t)at[a].pitch, vel[k], macros);
                api->render(v.b, x, 14400);
                double y1 = 0.0, y2 = 0.0;
                for (int i = 0; i < 14400; ++i) {
                    const double now = sin(2.0 * PI * (fmod(i * pitch_hz(at[a].pitch) / rate, 1.0) + 0.5 * cycles * (y1 + y2)));
                    y2 = y1;
                    y1 = now;
                    y[i] = (float)now;
                }
                const double is = second_partial(x, at[a].pitch, rate), want = second_partial(y, at[a].pitch, rate);
                worst = fabs(is - want) > worst ? fabs(is - want) : worst;
                CHECK_MSG(fabs(is - want) < 0.5, "tone organ, key %d at %.0f Hz, tone %.1f, velocity %u: second partial %.1f dB, not %.1f",
                          at[a].pitch, rate, (double)tones[t], vel[k], is, want);
            }
    printf("tone organ: second partial within %.2f dB of the plain operator\n", worst);
}

/* A band of the new sounds, three loops, with the voice pool in use. */
static void test_loops(void)
{
    static const uint32_t rates[2] = { 48000, 44100 };
    for (int set = 0; set < NEW_COUNT; ++set)
        for (int r = 0; r < 2; ++r) {
            sc_song s;
            sc_song_demo(&s);
            sc_song_apply_style(&s, set % sc_style_count(), 0, 1, false);
            sc_song_set_engine(&s, SC_ENGINE_FM);
            for (int i = 0; i < SC_MAX_SEATS; ++i)
                if (s.seats[i].enabled && s.seats[i].role != SC_SEAT_DRUMS)
                    CHECK(sc_seat_set_voice(&s.seats[i], k_new[(set + i) % NEW_COUNT].id));
            const size_t n = (size_t)sc_song_loop_frames(&s, rates[r]);
            test_engine t = te_make(rates[r], 512u);
            te_post_song(&t, &s);
            te_post(&t, SC_CMD_PLAY);
            float *b = te_render(&t, 3 * n, 512);
            CHECK(!memcmp(b + 2 * n, b + 4 * n, sizeof(float) * 2 * n));
            CHECK(buf_finite(b, 6 * n) && buf_peak(b, 6 * n) > 0.01f);
            free(b);
            te_free(&t);
        }
}

/* The FM chip's own style table asks only for sounds the engine has. */
static void test_style_table(void)
{
    int used = 0;
    for (int st = 0; st < sc_style_count(); ++st) {
        sc_song s;
        sc_song_demo(&s);
        sc_song_apply_style(&s, st, 0, 1, false);
        sc_song_set_engine(&s, SC_ENGINE_FM);
        CHECK(sc_song_apply_style_sounds(&s, st));
        for (int i = 0; i < SC_MAX_SEATS; ++i) {
            const uint8_t v = s.seats[i].patch.voice;
            if (!s.seats[i].enabled || !SC_VOICE_IS_INSTRUMENT(v)) continue;
            CHECK_MSG(sc_voice_name(SC_ENGINE_FM, v) != NULL, "%s asks for %u", sc_style_id(st), v);
            for (int k = 0; k < NEW_COUNT; ++k) used += k_new[k].id == v;
        }
    }
    CHECK_MSG(used >= 40, "%d seats start with a signature sound", used);
}

int main(void)
{
    test_relatives();
    test_keyboard_and_rates();
    test_on_pitch();
    test_macros();
    test_touch();
    test_loops();
    test_style_table();
    return test_finish("test_fm_signature");
}
