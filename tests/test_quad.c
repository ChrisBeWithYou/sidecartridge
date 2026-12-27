/* Four-channel engine: every role sounds, ends in exact silence and repeats bit for bit; the steps
 * of its waves and levels, macros, repeats, drum kit, folded partials, and the loudness of each role
 * against the FM engine. Kept short: it runs under an emulator too. */
#include "test_util.h"
#include "sc_internal.h"
#include "band_tables.h"
#include "sc_quad.h"
#include "sc_quad_waves.h"

#define RATE 48000u
#define VEL  50000u

static const char *const k_role[SC_SEAT_ROLE_COUNT] = {
    "chords", "bass", "arp", "lead", "section", "drums"
};
static const uint8_t k_pitch[SC_SEAT_ROLE_COUNT] = { 60, 36, 72, 76, 64, 0 };

/* Seat 0 plays `role` alone at level 1, stopped, for live notes. Without the native character,
 * whose DC blocker takes a second to come to rest; test_character looks at that. */
static void role_song(sc_song *s, uint8_t engine, uint8_t role)
{
    sc_song_demo(s);
    sc_seat_default(&s->seats[0], role);
    s->seats[0].level = 1.0f / SC_OUTPUT_GAIN; /* the sound itself, not the limiter */
    sc_song_set_engine(s, engine);
    s->seats[0].patch.character = SC_CHAR_CLEAN;
}

/* Holds a note for `hold` frames, then lets go; returns total frames. */
static float *note(const sc_song *s, uint32_t rate, uint32_t block, uint8_t pitch, uint16_t vel,
                   size_t hold, size_t total)
{
    test_engine t = te_make(rate, 512u);
    te_post_song(&t, s);
    free(te_render(&t, 600, 300)); /* settle the seat gain */
    te_post_note(&t, SC_CMD_NOTE_ON, 0, pitch, vel);
    float *a = te_render(&t, hold, block);
    te_post_note(&t, SC_CMD_NOTE_OFF, 0, pitch, 0);
    float *b = te_render(&t, total - hold, block);
    float *out = (float *)malloc(sizeof(float) * 2u * total);
    if (!out) exit(2);
    memcpy(out, a, sizeof(float) * 2u * hold);
    memcpy(out + 2 * hold, b, sizeof(float) * 2u * (total - hold));
    sc_stats st;
    sc_engine_stats(t.e, &st);
    if (total - hold >= 3u * rate)
        CHECK_MSG(st.voices_active == 0, "pitch %d still holds a voice", pitch);
    free(a);
    free(b);
    te_free(&t);
    return out;
}

static double energy(const float *b, size_t from, size_t to)
{
    double e = 0.0;
    for (size_t i = from; i < to; ++i)
        e += (double)b[2 * i] * b[2 * i];
    return e;
}

/* First-difference energy over energy: 0 for low sounds, 2 for white noise. */
static double brightness(const float *b, size_t from, size_t to)
{
    double d = 0.0;
    for (size_t i = from + 1; i < to; ++i) {
        const double x = (double)b[2 * i] - b[2 * (i - 1)];
        d += x * x;
    }
    return d / (energy(b, from, to) + 1e-30);
}

static size_t length_of(const float *b, size_t frames)
{
    while (frames > 0 && b[2 * (frames - 1)] == 0.0f)
        --frames;
    return frames;
}

static bool clean_numbers(const float *b, size_t samples)
{
    for (size_t i = 0; i < samples; ++i)
        if (!isfinite(b[i]) || (b[i] != 0.0f && fabsf(b[i]) < 1.1754944e-38f))
            return false;
    return true;
}

static void test_api(void)
{
    const sc_engine_api *api = sc_engine_api_get(SC_ENGINE_QUAD);
    CHECK(api == &sc_quad_engine);
    CHECK(api->voice_state_size <= SC_VOICE_STATE_MAX);
    CHECK(api->native_character != SC_CHAR_CLEAN);
    const sc_character_api *own = sc_character_api_get(api->native_character);
    CHECK(own && own->state_size <= SC_CHAR_STATE_MAX);
    CHECK(api->voice_cost < sc_engine_api_get(SC_ENGINE_FM)->voice_cost);
    CHECK(!strcmp(sc_engine_label(SC_ENGINE_QUAD), "4-BIT WAVE"));
    CHECK(!strcmp(sc_voice_label(SC_ENGINE_QUAD, SC_SEAT_CHORDS), "STEP KEYS"));
    printf("voice state %u of %u bytes\n", (unsigned)api->voice_state_size,
           (unsigned)SC_VOICE_STATE_MAX);

    /* The engine without a note is silent, and so is one whose note has ended. */
    sc_song s;
    role_song(&s, SC_ENGINE_QUAD, SC_SEAT_CHORDS);
    test_engine t = te_make(RATE, 512u);
    te_post_song(&t, &s);
    float *b = te_render(&t, RATE, 512);
    CHECK(buf_peak(b, 2 * RATE) == 0.0f);
    free(b);
    te_free(&t);
}

/* The plug interface itself: a voice sounds until note off, then reports silence and adds
 * nothing more. */
static void test_voice(void)
{
    const float macros[SC_MACROS] = { 0.3f, 0.25f, 0.3f, 0.0f };
    for (uint8_t role = 0; role < SC_SEAT_DRUMS; ++role) {
        union { double align; void *p; uint8_t bytes[SC_VOICE_STATE_MAX]; } vs;
        float buf[256];
        memset(buf, 0, sizeof buf);
        sc_quad_engine.voice_init(vs.bytes, RATE);
        CHECK(!sc_quad_engine.render(vs.bytes, buf, 256u) && buf[0] == 0.0f && buf[255] == 0.0f);
        sc_quad_engine.note_on(vs.bytes, role, k_pitch[role], VEL, macros);
        for (int k = 0; k < 40; ++k)
            CHECK(sc_quad_engine.render(vs.bytes, buf, 256u));
        sc_quad_engine.note_off(vs.bytes);
        int blocks = 1;
        while (blocks < 1000 && sc_quad_engine.render(vs.bytes, buf, 256u))
            ++blocks;
        CHECK_MSG(blocks * 256 < (int)RATE, "%s: %d blocks after note off", k_role[role], blocks);
        memset(buf, 0, sizeof buf);
        CHECK(!sc_quad_engine.render(vs.bytes, buf, 256u));
        CHECK(buf[0] == 0.0f && buf[255] == 0.0f);
    }
}

static void test_roles(void)
{
    static const uint32_t rates[3] = { 48000u, 44100u, 32000u };
    for (uint8_t role = 0; role < SC_SEAT_DRUMS; ++role) {
        sc_song s;
        role_song(&s, SC_ENGINE_QUAD, role);
        for (int r = 0; r < 3; ++r) {
            const size_t hold = rates[r] / 2u, n = 4u * rates[r];
            float *a = note(&s, rates[r], 512, k_pitch[role], VEL, hold, n);
            float *b = note(&s, rates[r], 77, k_pitch[role], VEL, hold, n);
            const float p = buf_peak(a, 2 * n);
            if (r == 0)
                printf("%-7s peak %.3f  brightness %.4f  %4.0f ms after note off\n", k_role[role],
                       (double)p, brightness(a, 0, hold),
                       1000.0 * (double)(length_of(a, n) - hold) / rates[r]);
            CHECK_MSG(p > 0.1f && p < 0.98f, "%s peak %f", k_role[role], (double)p);
            CHECK_MSG(clean_numbers(a, 2 * n), "%s: NaN or denormal", k_role[role]);
            CHECK_MSG(!memcmp(a, b, sizeof(float) * 2 * n), "%s differs by block size",
                      k_role[role]);
            CHECK_MSG(fabsf(a[0]) < 0.02f, "%s starts with a step", k_role[role]);
            CHECK_MSG(length_of(a, n) < hold + rates[r], "%s rings on", k_role[role]);
            free(a);
            free(b);
        }
        float *soft = note(&s, RATE, 512, k_pitch[role], 16000, RATE / 4, RATE);
        float *hard = note(&s, RATE, 512, k_pitch[role], 65535, RATE / 4, RATE);
        CHECK(energy(hard, 0, RATE) > 8.0 * energy(soft, 0, RATE));
        if (role == SC_SEAT_CHORDS || role == SC_SEAT_BASS) /* a soft note leaves out the brightest wave */
            CHECK_MSG(brightness(hard, 0, RATE / 8) > 1.03 * brightness(soft, 0, RATE / 8),
                      "%s: velocity does not brighten", k_role[role]);
        free(soft);
        free(hard);
    }
}

static float *macro_note(uint8_t role, int macro, float value, size_t hold, size_t total)
{
    sc_song s;
    role_song(&s, SC_ENGINE_QUAD, role);
    s.seats[0].patch.macros[macro] = value;
    return note(&s, RATE, 512, k_pitch[role], VEL, hold, total);
}

static void test_macros(void)
{
    for (uint8_t role = 0; role < SC_SEAT_DRUMS; ++role) {
        const size_t hold = RATE / 2u, n = 4u * RATE;
        double db[2];
        float *lo = macro_note(role, SC_MACRO_TONE, 0.0f, hold, n);
        float *hi = macro_note(role, SC_MACRO_TONE, 1.0f, hold, n);
        CHECK_MSG(brightness(hi, 0, hold) > 1.25 * brightness(lo, 0, hold), "%s: Tone %f to %f", k_role[role],
                  brightness(lo, 0, hold), brightness(hi, 0, hold));
        db[0] = 10.0 * log10(energy(hi, 0, hold) / energy(lo, 0, hold));
        free(lo);
        free(hi);
        lo = macro_note(role, SC_MACRO_SHAPE, 0.0f, hold, n);
        hi = macro_note(role, SC_MACRO_SHAPE, 1.0f, hold, n);
        db[1] = 10.0 * log10(energy(hi, 0, hold) / energy(lo, 0, hold));
        CHECK_MSG(energy(hi, hold / 2, hold) < 0.8 * energy(lo, hold / 2, hold), "%s: Shape", k_role[role]);
        printf("%-7s Tone 0 to 1 %+.1f dB, Shape 0 to 1 %+.1f dB\n", k_role[role], db[0], db[1]);
        CHECK_MSG(fabs(db[0]) < 2.5 && db[1] > -9.0, "%s: level moves %.1f %.1f dB", k_role[role], db[0], db[1]);
        free(lo);
        free(hi);

        lo = macro_note(role, SC_MACRO_MOTION, 0.0f, hold, n);
        hi = macro_note(role, SC_MACRO_MOTION, 1.0f, hold, n);
        CHECK_MSG(memcmp(lo, hi, sizeof(float) * 2 * hold) != 0, "%s: Motion", k_role[role]);
        free(lo);
        free(hi);

        /* Space is the note again, after a gap and quietly. */
        lo = macro_note(role, SC_MACRO_SPACE, 0.0f, 9600, n);
        hi = macro_note(role, SC_MACRO_SPACE, 1.0f, 9600, n);
        const size_t dry = length_of(lo, n);
        CHECK_MSG(!memcmp(lo, hi, sizeof(float) * 2 * dry), "%s: Space before the repeat", k_role[role]);
        CHECK_MSG(length_of(hi, n) > dry + RATE / 4 && length_of(hi, n) < 3u * RATE, "%s: Space ends", k_role[role]);
        CHECK_MSG(buf_peak(hi + 2 * dry, 2 * 9600) > 0.05f * buf_peak(lo, 2 * dry) &&
                  buf_peak(hi + 2 * dry, 2 * (n - dry)) < 0.6f * buf_peak(lo, 2 * dry), "%s: repeats", k_role[role]);
        free(lo);
        free(hi);
    }

    /* Keys and macros at every corner, and values outside 0..1 and NaN: finite, bounded, never
     * silent. Straight at the plug interface, so nothing can hide behind the limiter. */
    static float buf[4096];
    static const float odd[3] = { -5.0f, 1.0e9f, NAN };
    float loudest = 0.0f;
    for (uint8_t role = 0; role < SC_SEAT_ROLE_COUNT; ++role)
        for (int pitch = 0; pitch < 128; pitch += pitch < 12 ? 1 : 5)
            for (int corner = 0; corner < 19; ++corner) {
                union { double align; void *p; uint8_t bytes[SC_VOICE_STATE_MAX]; } vs;
                float macros[SC_MACROS];
                for (int m = 0; m < SC_MACROS; ++m)
                    macros[m] = corner >= 16 ? odd[corner - 16] : (corner >> m) & 1 ? 1.0f : 0.0f;
                memset(buf, 0, sizeof buf);
                sc_quad_engine.voice_init(vs.bytes, corner & 1 ? 32000u : RATE);
                sc_quad_engine.note_on(vs.bytes, role, (uint8_t)pitch, 65535u, macros);
                (void)sc_quad_engine.render(vs.bytes, buf, 3000u);
                sc_quad_engine.note_off(vs.bytes);
                (void)sc_quad_engine.render(vs.bytes, buf + 3000, 1096u);
                const float p = buf_peak(buf, 4096);
                CHECK_MSG(buf_finite(buf, 4096) && p > 0.005f && p < 2.0f,
                          "%s pitch %d corner %d peak %f", k_role[role], pitch, corner, (double)p);
                if (p > loudest) loudest = p;
            }
    printf("loudest single voice at any key and corner: %.2f\n", (double)loudest);
}

/* What makes it this chip. The waves are 32 steps of 16 levels and free of DC; a low note shows
 * those levels and no others between its edges; the wave channel fades by halves, a pulse in
 * fifteenths. */
static void test_steps(void)
{
    const float macros[SC_MACROS] = { 0.3f, 0.25f, 0.0f, 0.0f };
    union { double align; void *p; uint8_t bytes[SC_VOICE_STATE_MAX]; } vs;
    static float x[2 * RATE];
    for (int w = 0; w < QUAD_WAVES; ++w) {
        int lo = 9999, hi = -9999, sum = 0;
        for (int i = 0; i < 32; ++i) {
            const int s = k_quad_wave[w][i];
            lo = s < lo ? s : lo;
            hi = s > hi ? s : hi;
            sum += s;
        }
        CHECK(sum == 0 && hi - lo == 15 * 32);
        for (int i = 0; i < 32; ++i)
            CHECK((k_quad_wave[w][i] - lo) % 32 == 0);
    }

    /* The drawn sine at 32.7 Hz, 46 samples a step. */
    memset(x, 0, sizeof x);
    sc_quad_engine.voice_init(vs.bytes, RATE);
    sc_quad_engine.note_on(vs.bytes, SC_VOICE_SUB, 24, 65535u, macros);
    (void)sc_quad_engine.render(vs.bytes, x, RATE);
    float level[64];
    int levels = 0, flat = 0;
    const int from = (int)RATE / 2, to = from + 4410; /* three cycles */
    for (int i = from; i < to; ++i) {
        if (x[i] != x[i - 1] || x[i] != x[i + 1])
            continue;
        ++flat;
        int k = 0;
        while (k < levels && level[k] != x[i])
            ++k;
        if (k == levels && levels < 64)
            level[levels++] = x[i];
    }
    printf("a held low sine stands still for %d of %d samples, on %d levels\n", flat, to - from, levels);
    CHECK(flat > (to - from) * 8 / 10 && levels >= 8 && levels <= 16);

    /* Levels over time: the peak of each cycle, against the first. */
    static const uint8_t voice[2] = { SC_SEAT_CHORDS, SC_SEAT_ARP };
    for (int k = 0; k < 2; ++k) {
        const uint32_t cycle = 184; /* pitch 60 */
        memset(x, 0, sizeof x);
        sc_quad_engine.voice_init(vs.bytes, RATE);
        sc_quad_engine.note_on(vs.bytes, voice[k], 60, 65535u, macros);
        (void)sc_quad_engine.render(vs.bytes, x, 2u * RATE);
        float was = 0.0f;
        int found = 0;
        for (uint32_t at = (k ? 20u : 54u) * cycle; at + 2 * cycle < 2u * RATE; at += cycle) {
            const float p = buf_peak(x + at, cycle), q = buf_peak(x + at + cycle, cycle);
            if (p < 0.01f || fabsf(p - q) > 0.002f)
                continue; /* on its way */
            if (found && fabsf(p - was) < 0.004f)
                continue;
            if (found)
                CHECK_MSG(k ? fabsf(was - p) < 0.09f * x[1] + 0.06f : fabsf(p / was - 0.5f) < 0.02f,
                          "voice %u falls from %f to %f", voice[k], (double)was, (double)p);
            was = p;
            ++found;
        }
        printf("voice %u stands on %d levels while it fades\n", voice[k], found);
        CHECK(k ? found >= 3 && found <= 15 : found >= 2 && found <= 3);
    }
}

/* Notes up to 3 kHz: what does not lie on a harmonic has folded back. Hann window, one DFT bin at
 * a time. Below the note, where it would sing a wrong pitch, less than -55 dB (the window's own
 * floor); in all, up to 15 kHz, less than -30 dB for a wave and -22 dB for the thinnest pulse at
 * 32000 Hz, high above the note. */
static void test_folding(void)
{
    enum { N = 4096 };
    static const uint8_t sound[5] = { SC_VOICE_ORGAN, SC_VOICE_SUB, SC_VOICE_SQUARE, SC_SEAT_BASS, SC_SEAT_LEAD };
    static const uint8_t pitch[3] = { 84, 91, 101 };
    static const uint32_t rates[2] = { 48000u, 32000u };
    static double cosine[N];
    for (int i = 0; i < N; ++i)
        cosine[i] = cos(6.283185307179586 * i / N);
    for (int v = 0; v < 5; ++v) {
        double worst = -200.0, worst_low = -200.0;
        for (int r = 0; r < 2; ++r)
            for (int k = 0; k < 3; ++k) {
                const float macros[SC_MACROS] = { 1.0f, 0.0f, 0.0f, 0.0f };
                union { double align; void *p; uint8_t bytes[SC_VOICE_STATE_MAX]; } vs;
                static float b[12000 + N];
                memset(b, 0, sizeof b);
                sc_quad_engine.voice_init(vs.bytes, rates[r]);
                sc_quad_engine.note_on(vs.bytes, sound[v], pitch[k], VEL, macros);
                (void)sc_quad_engine.render(vs.bytes, b, 6000u); /* before the vibrato */
                const double f0 = 440.0 * pow(2.0, (pitch[k] - 69) / 12.0), bin_hz = (double)rates[r] / N;
                double on = 0.0, off = 0.0, below = 0.0;
                for (int q = 4; q * bin_hz < 15000.0; ++q) {
                    double re = 0.0, im = 0.0;
                    for (int i = 0; i < N; ++i) {
                        const double y = (double)b[1900 + i] * (0.5 - 0.5 * cosine[i]);
                        re += y * cosine[(q * i) % N];
                        im += y * cosine[(q * i + N / 4) % N];
                    }
                    const double hz = q * bin_hz, e = re * re + im * im, h = floor(hz / f0 + 0.5);
                    if (h >= 1.0 && fabs(hz - h * f0) < 4.0 * bin_hz)
                        on += e;
                    else
                        off += e;
                    if (hz < 0.9 * f0 - 4.0 * bin_hz)
                        below += e;
                }
                CHECK_MSG(on > 0.0, "voice %u is silent at pitch %d", sound[v], (int)pitch[k]);
                if (!(on > 0.0))
                    continue;
                const double db = 10.0 * log10(off / on + 1e-20), low = 10.0 * log10(below / on + 1e-20);
                CHECK_MSG(isfinite(on) && isfinite(db) && isfinite(low), "voice %u at pitch %d cannot be measured",
                          sound[v], (int)pitch[k]);
                if (db > worst) worst = db;
                if (low > worst_low) worst_low = low;
            }
        printf("voice %2u: %.0f dB off the harmonics, %.0f dB below the note\n", sound[v], worst, worst_low);
        const bool pulse = sound[v] == SC_VOICE_SQUARE || sound[v] == SC_SEAT_LEAD;
        CHECK_MSG(worst < (pulse ? -22.0 : -30.0) && worst_low < -55.0, "voice %u folds back", sound[v]);
    }
}

/* Drum noise comes at the chip's clocks only: Tone moves it in jumps. */
static void test_register(void)
{
    static float x[24][2400];
    int kinds = 0;
    for (int k = 0; k < 24; ++k) {
        const float macros[SC_MACROS] = { 0.30f + 0.7f * (float)k / 23.0f, 0.25f, 0.0f, 0.0f };
        union { double align; void *p; uint8_t bytes[SC_VOICE_STATE_MAX]; } vs;
        sc_quad_engine.voice_init(vs.bytes, RATE);
        sc_quad_engine.note_on(vs.bytes, SC_VOICE_KIT + SC_KIT_BRUSH, SC_BAND_DV_SNARE, VEL, macros);
        (void)sc_quad_engine.render(vs.bytes, x[k], 2400u);
        kinds += k == 0 || memcmp(x[k], x[k - 1], sizeof x[k]) != 0;
    }
    printf("%d noise clocks in an octave of Tone\n", kinds);
    CHECK(kinds >= 4 && kinds <= 12);
}

static void test_drums(void)
{
    double bright[SC_BAND_DV_COUNT];
    float closed_peak = 0.0f;
    sc_song s, fm;
    role_song(&s, SC_ENGINE_QUAD, SC_SEAT_DRUMS);
    role_song(&fm, SC_ENGINE_FM, SC_SEAT_DRUMS);
    const uint16_t vel = (uint16_t)(65535u * 78u / 100u), ghost = (uint16_t)(65535u * 32u / 100u);
    for (uint8_t id = 0; id < SC_BAND_DV_COUNT; ++id) {
        const size_t n = 3u * RATE;
        float *b = note(&s, RATE, 512, id, vel, 2 * RATE, n);
        float *again = note(&s, RATE, 77, id, vel, 2 * RATE, n);
        float *soft = note(&s, RATE, 512, id, ghost, 2 * RATE, n);
        float *ref = note(&fm, RATE, 512, id, vel, 2 * RATE, n);
        const size_t len = length_of(b, n);
        const float p = buf_peak(b, 2 * n);
        const double db = 10.0 * log10(energy(b, 0, n) / energy(ref, 0, n));
        bright[id] = brightness(b, 0, len);
        printf("drum %2d: peak %.3f  %4.0f ms (FM %4.0f)  brightness %.3f (%.3f)  %+.1f dB\n", id,
               (double)p, 1000.0 * (double)len / RATE,
               1000.0 * (double)length_of(ref, n) / RATE, bright[id],
               brightness(ref, 0, length_of(ref, n)), db);
        CHECK(clean_numbers(b, 2 * n) && !memcmp(b, again, sizeof(float) * 2 * n));
        CHECK_MSG(p > 0.05f && p < 0.75f, "drum %d peak %f", id, (double)p);
        CHECK_MSG(len > RATE / 50 && len < 3u * RATE / 2u, "drum %d length %zu", id, len);
        CHECK_MSG(energy(b, 0, n) > 6.3 * energy(soft, 0, n) && buf_peak(soft, 2 * n) > 0.01f,
                  "drum %d ghost", id);
        CHECK_MSG(fabs(db) < 1.5, "drum %d is %.1f dB from the FM kit", id, db);
        if (id == SC_BAND_DV_HH_CLOSED)
            closed_peak = p;
        free(b);
        free(again);
        free(soft);
        free(ref);
    }
    CHECK(bright[SC_BAND_DV_KICK] < 0.05 && bright[SC_BAND_DV_TOM_HI] < 0.05);
    CHECK(bright[SC_BAND_DV_TOM_FLOOR] < bright[SC_BAND_DV_TOM_LOW]);
    CHECK(bright[SC_BAND_DV_TOM_LOW] < bright[SC_BAND_DV_TOM_MID]);
    CHECK(bright[SC_BAND_DV_TOM_MID] < bright[SC_BAND_DV_TOM_HI]);
    CHECK(bright[SC_BAND_DV_SNARE] > 10.0 * bright[SC_BAND_DV_KICK]);
    CHECK(bright[SC_BAND_DV_HH_CLOSED] > 1.2 && bright[SC_BAND_DV_HH_OPEN] > 1.2);
    CHECK(bright[SC_BAND_DV_HH_CLOSED] > 1.5 * bright[SC_BAND_DV_SNARE]);

    /* Unknown ids share one quiet hat. */
    float *u = note(&s, RATE, 512, SC_BAND_DV_ALL, vel, RATE, 4 * RATE);
    float *v = note(&s, RATE, 512, 127, vel, RATE, 4 * RATE);
    CHECK(!memcmp(u, v, sizeof(float) * 8 * RATE));
    CHECK(buf_peak(u, 8 * RATE) > 0.02f && buf_peak(u, 8 * RATE) < 0.75f * closed_peak);
    free(u);
    free(v);

    /* Note off closes the open hat and nothing else. */
    for (int k = 0; k < 2; ++k) {
        const uint8_t id = k ? SC_BAND_DV_HH_OPEN : SC_BAND_DV_SNARE;
        float *full = note(&s, RATE, 480, id, vel, RATE, 4 * RATE);
        float *cut = note(&s, RATE, 480, id, vel, 2400, 4 * RATE);
        CHECK(!memcmp(full, cut, sizeof(float) * 2 * 2400));
        if (k)
            CHECK(buf_peak(cut + 2 * (2400 + 960), 2 * RATE) == 0.0f); /* gone in 20 ms */
        else
            CHECK(!memcmp(full, cut, sizeof(float) * 8 * RATE));
        free(full);
        free(cut);
    }
}

/* A voice taken while sounding hands over without a jump. After the short fade the new note is
 * exactly the note on its own. */
static void test_takeover(void)
{
    for (uint8_t role = 0; role < SC_SEAT_DRUMS; ++role) {
        const uint8_t first = k_pitch[role], next = (uint8_t)(first + 7);
        sc_song s;
        role_song(&s, SC_ENGINE_QUAD, role);
        s.seats[0].voice_cap = 1;
        float *b[3];
        for (int k = 0; k < 3; ++k) { /* alone; after a note; after two notes */
            test_engine t = te_make(RATE, 512u);
            te_post_song(&t, &s);
            free(te_render(&t, 600, 300));
            if (k == 2) {
                te_post_note(&t, SC_CMD_NOTE_ON, 0, (uint8_t)(first - 5), VEL);
                free(te_render(&t, 1333, 500));
            }
            float last = 0.0f;
            if (k) {
                te_post_note(&t, SC_CMD_NOTE_ON, 0, first, VEL);
                float *a = te_render(&t, 3000, 500);
                last = a[2 * 2999];
                free(a);
            }
            te_post_note(&t, SC_CMD_NOTE_ON, 0, next, VEL);
            b[k] = te_render(&t, 16000, 512);
            sc_stats st;
            sc_engine_stats(t.e, &st);
            CHECK(st.voices_active == 1 && st.voices_stolen == k);
            CHECK_MSG(fabsf(b[k][0] - last) < 0.05f, "%s hand-over step %f", k_role[role],
                      (double)fabsf(b[k][0] - last));
            te_free(&t);
        }
        const size_t n = sizeof(float) * 2 * (16000 - 120);
        CHECK_MSG(!memcmp(b[1] + 240, b[2] + 240, n), "%s remembers too much", k_role[role]);
        CHECK_MSG(!memcmp(b[0] + 240, b[1] + 240, n), "%s is not the note alone", k_role[role]);
        for (int k = 0; k < 3; ++k)
            free(b[k]);
    }
}

/* A band that steals voices all the time (chords and section with two each, long repeats): pass 2
 * equals pass 3, a second engine at another block size agrees, nothing is dropped, and the mix
 * stays under the ceiling. test_bank plays every style. */
static void test_styles(void)
{
    float loudest = 0.0f;
    for (int style = 0; style < sc_style_count(); style += 8) {
        sc_song s;
        sc_song_demo(&s);
        sc_song_apply_style(&s, style, 0, 1, false);
        s.seats[SC_SEAT_ARP].enabled = 0;
        sc_song_set_engine(&s, SC_ENGINE_QUAD);
        for (int i = 0; i < SC_MAX_SEATS; ++i)
            if (s.seats[i].role == SC_SEAT_CHORDS || s.seats[i].role == SC_SEAT_SECTION) {
                s.seats[i].voice_cap = 2;
                s.seats[i].patch.macros[SC_MACRO_SPACE] = 1.0f;
            }
        const size_t L = (size_t)sc_song_loop_frames(&s, RATE);
        float *b[2];
        for (int k = 0; k < 2; ++k) {
            test_engine t = te_make(RATE, 512u);
            te_post_song(&t, &s);
            te_post(&t, SC_CMD_PLAY);
            b[k] = te_render(&t, 3 * L, k ? 333u : 512u);
            sc_stats st;
            sc_engine_stats(t.e, &st);
            CHECK(st.commands_dropped == 0 && st.voices_stolen > 0);
            te_free(&t);
        }
        CHECK_MSG(!memcmp(b[0], b[1], sizeof(float) * 6 * L), "%s: two engines differ",
                  sc_style_id(style));
        CHECK_MSG(!memcmp(b[0] + 2 * L, b[0] + 4 * L, sizeof(float) * 2 * L),
                  "%s: pass 2 and 3 differ", sc_style_id(style));
        const float p = buf_peak(b[0], 6 * L);
        CHECK_MSG(clean_numbers(b[0], 6 * L) && p > 0.05f && p <= 0.95f, "%s peak %f",
                  sc_style_id(style), (double)p);
        if (p > loudest) loudest = p;
        free(b[0]);
        free(b[1]);
    }
    printf("loudest style peak %.3f\n", (double)loudest);
}

/* RMS of one loop with only this role playing, 0 if the style leaves it out. */
static double role_rms(uint8_t engine, uint8_t role, int style)
{
    sc_song s;
    sc_song_demo(&s);
    if (style >= 0)
        sc_song_apply_style(&s, style, 0, 1, false);
    sc_song_set_engine(&s, engine);
    const int seat = sc_song_find_seat(&s, role);
    if (seat < 0)
        return 0.0;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s.seats[i].muted = i != seat;
    test_engine t = te_make(RATE, 512u);
    te_post_song(&t, &s);
    te_post(&t, SC_CMD_PLAY);
    const size_t L = (size_t)sc_song_loop_frames(&s, RATE);
    float *b = te_render(&t, 2 * L, 512);
    const double r = sqrt(energy(b, L, 2 * L) / (double)L);
    free(b);
    te_free(&t);
    return r;
}

/* Swapping engines must not jump in volume: one level table serves all of them. */
static void test_levels(void)
{
    for (uint8_t role = 0; role < SC_SEAT_ROLE_COUNT; ++role) {
        double sum = 0.0, worst = 0.0;
        int n = 0, where = -1;
        const bool notes = role == SC_SEAT_LEAD; /* no patterns: held notes, as in a melody */
        const int from = role == SC_SEAT_ARP ? -1 : 0;
        const int to = notes ? 5 : role == SC_SEAT_ARP ? 0 : sc_style_count();
        for (int k = from; k < to; k += notes ? 1 : role == SC_SEAT_SECTION ? 3 : 7) { /* a few styles will do */
            double a, b;
            if (notes) {
                sc_song s, f;
                role_song(&s, SC_ENGINE_QUAD, role);
                role_song(&f, SC_ENGINE_FM, role);
                float *x = note(&s, RATE, 512, (uint8_t)(60 + 6 * k), VEL, RATE / 2, RATE);
                float *y = note(&f, RATE, 512, (uint8_t)(60 + 6 * k), VEL, RATE / 2, RATE);
                a = sqrt(energy(x, 0, RATE));
                b = sqrt(energy(y, 0, RATE));
                free(x);
                free(y);
            } else {
                a = role_rms(SC_ENGINE_QUAD, role, k);
                b = role_rms(SC_ENGINE_FM, role, k);
            }
            if (a <= 0.0 || b <= 0.0)
                continue;
            const double db = 20.0 * log10(a / b);
            sum += db;
            if (fabs(db) > fabs(worst)) {
                worst = db;
                where = k;
            }
            ++n;
        }
        CHECK(n > 0);
        printf("%-7s %+.2f dB to FM on average, at most %+.2f (%s, %d cases)\n", k_role[role],
               sum / n, worst, notes ? "a note" : where < 0 ? "demo" : sc_style_id(where), n);
        CHECK_MSG(fabs(sum / n) < 1.0 && fabs(worst) < 3.0, "%s level", k_role[role]);
    }
}

/* The native character: silence in, silence out; a chord bends a little, a quiet note passes; no DC. */
static void test_character(void)
{
    const sc_character_api *c = sc_character_api_get(sc_quad_engine.native_character);
    static float x[RATE], one[RATE];
    double e[2] = { 0.0, 0.0 };
    for (int loud = 0; loud < 2; ++loud) {
        union { double align; uint8_t bytes[SC_CHAR_STATE_MAX]; } a, b;
        c->init(a.bytes, RATE);
        c->init(b.bytes, RATE);
        for (uint32_t i = 0; i < RATE; ++i)
            x[i] = one[i] = (loud ? 1.6f : 0.1f) *
                            (0.2f + (float)sin(6.283185307179586 * 220.0 * i / RATE));
        c->process(a.bytes, x, RATE);
        for (uint32_t i = 0; i < RATE; i += 77u)
            c->process(b.bytes, one + i, RATE - i < 77u ? RATE - i : 77u);
        CHECK(!memcmp(x, one, sizeof x));
        double dc = 0.0;
        for (uint32_t i = RATE - 2400u; i < RATE; ++i) { /* eleven cycles */
            dc += x[i] / 2400.0;
            e[loud] += (double)x[i] * x[i];
        }
        CHECK_MSG(fabs(dc) < (loud ? 0.01 : 0.001), "DC %f", dc);
    }
    const double grown = 10.0 * log10(e[1] / e[0]); /* 24.1 dB went in */
    printf("character: 24.1 dB more in, %.1f dB more out\n", grown);
    CHECK(grown > 17.0 && grown < 23.5);
    memset(x, 0, sizeof x);
    union { double align; uint8_t bytes[SC_CHAR_STATE_MAX]; } z;
    c->init(z.bytes, RATE);
    c->process(z.bytes, x, RATE);
    CHECK(buf_peak(x, RATE) == 0.0f);
}

/* What only this engine's instruments do: every one of them repeats exactly from a clean start,
 * whatever its voice played before, and does not depend on the block size. */
static void test_instruments(void)
{
    const float macros[SC_MACROS] = { 0.5f, 0.3f, 1.0f, 0.5f };
    enum { N = 24000, OFF = 12000 };
    static float a[N], b[N];
    int count = 0;
    for (int i = 0; i < SC_VOICE_BANK_COUNT; ++i) {
        const uint8_t id = (uint8_t)SC_VOICE_AT(i);
        if (!sc_voice_name(SC_ENGINE_QUAD, id))
            continue;
        union { double align; void *p; uint8_t bytes[SC_VOICE_STATE_MAX]; } v, w;
        memset(a, 0, sizeof a);
        memset(b, 0, sizeof b);
        sc_quad_engine.voice_init(v.bytes, RATE);
        sc_quad_engine.voice_init(w.bytes, RATE);
        /* w has played another sound to its end first */
        static float waste[3 * RATE];
        sc_quad_engine.note_on(w.bytes, SC_SEAT_LEAD, 40, VEL, macros);
        (void)sc_quad_engine.render(w.bytes, waste, 5000u);
        sc_quad_engine.note_off(w.bytes);
        CHECK(!sc_quad_engine.render(w.bytes, waste, 3u * RATE - 5000u));
        sc_quad_engine.note_on(v.bytes, id, 57, VEL, macros);
        sc_quad_engine.note_on(w.bytes, id, 57, VEL, macros);
        (void)sc_quad_engine.render(v.bytes, a, OFF);
        for (uint32_t at = 0; at < OFF; at += 7u)
            (void)sc_quad_engine.render(w.bytes, b + at, OFF - at < 7u ? OFF - at : 7u);
        sc_quad_engine.note_off(v.bytes);
        sc_quad_engine.note_off(w.bytes);
        (void)sc_quad_engine.render(v.bytes, a + OFF, N - OFF);
        (void)sc_quad_engine.render(w.bytes, b + OFF, N - OFF);
        CHECK_MSG(!memcmp(a, b, sizeof a), "%s depends on the past or the block",
                  sc_voice_name(SC_ENGINE_QUAD, id));
        CHECK_MSG(buf_peak(a, N) > 0.1f && buf_peak(a, N) < 1.9f, "%s peak %f",
                  sc_voice_name(SC_ENGINE_QUAD, id), (double)buf_peak(a, N));
        ++count;
    }
    printf("%d instruments\n", count);
    CHECK(count == 27);
}

/* ---- What the instruments from 124 on claim ---- */

/* One note straight from the plug interface: 0.3, 0.25, 0, 0 but for `tone`. Held throughout. */
static void own_note_at(uint32_t rate, float *x, uint32_t n, uint8_t id, uint8_t pitch, uint16_t vel, float tone)
{
    const float macros[SC_MACROS] = { tone, 0.25f, 0.0f, 0.0f };
    union { double align; void *p; uint8_t bytes[SC_VOICE_STATE_MAX]; } v;
    memset(x, 0, sizeof(float) * n);
    sc_quad_engine.voice_init(v.bytes, rate);
    sc_quad_engine.note_on(v.bytes, id, pitch, vel, macros);
    (void)sc_quad_engine.render(v.bytes, x, n);
}

static void own_note(float *x, uint32_t n, uint8_t id, uint8_t pitch, uint16_t vel, float tone)
{
    own_note_at(RATE, x, n, id, pitch, vel, tone);
}

/* As brightness(), of one channel. */
static double edge(const float *x, uint32_t n)
{
    double d = 0.0, e = 1e-30;
    for (uint32_t i = 1; i < n; ++i) {
        d += ((double)x[i] - x[i - 1]) * ((double)x[i] - x[i - 1]);
        e += (double)x[i] * x[i];
    }
    return d / e;
}

/* Levels a low note stands still on, two samples and more. */
static int levels_of(const float *x, uint32_t n)
{
    float level[64];
    int levels = 0;
    for (uint32_t i = 1; i < n; ++i) {
        int k = 0;
        while (k < levels && fabsf(level[k] - x[i]) > 1e-6f)
            ++k;
        if (x[i] == x[i - 1] && k == levels && levels < 64)
            level[levels++] = x[i];
    }
    return levels;
}

static void test_stair_bass(void)
{
    static float x[RATE], y[RATE];
    /* 32.7 Hz, 46 samples a step. Loud from 0.12 s to 0.17 s; then half, with a bit less. */
    own_note(x, RATE, SC_VOICE_STAIR_BASS, 24, 65535u, 0.3f);
    const int loud = levels_of(x + 5900, 2200), half = levels_of(x + 24000, 8800);
    uint32_t between = 0; /* an edge that is raw has nothing between two levels */
    for (uint32_t i = 24001; i < 32800; ++i)
        between += x[i] != x[i - 1] && x[i] != x[i + 1];
    printf("stair bass: %d levels at full, %d at half, %u samples between levels\n", loud, half, (unsigned)between);
    CHECK(loud >= 9 && loud <= 16 && half >= 4 && half <= 8 && between == 0);
    const float p = buf_peak(x + 5900, 2200), q = buf_peak(x + 24000, 8800);
    CHECK_MSG(q < 0.65f * p && q > 0.35f * p, "from %f to %f", (double)p, (double)q);
    /* It stays rough where the role's own bass has closed. */
    own_note(x, RATE, SC_VOICE_STAIR_BASS, 36, VEL, 0.3f);
    own_note(y, RATE, SC_SEAT_BASS, 36, VEL, 0.3f);
    const double rough = edge(x + 24000, 12000), closed = edge(y + 24000, 12000);
    printf("stair bass held: %.1f times the edges of the role's bass\n", rough / closed);
    CHECK(rough > 3.0 * closed);
    /* From key 60 on its edges are rounded: 4096 Hz of steps would sing beside the note. */
    own_note(x, RATE, SC_VOICE_STAIR_BASS, 60, VEL, 0.3f);
    between = 0;
    for (uint32_t i = 24001; i < 32800; ++i)
        between += x[i] != x[i - 1] && x[i] != x[i + 1];
    CHECK(between > 1000);
}

static void test_morph_lead(void)
{
    static float x[RATE];
    own_note(x, RATE, SC_VOICE_MORPH_LEAD, 69, VEL, 0.3f);
    /* 50 ms a wave; 20 ms of every one, away from the change. */
    double lo = 1e9, hi = 0.0, was = 0.0;
    int moves = 0;
    for (int k = 0; k < 19; ++k) {
        const double b = edge(x + k * 2400 + 1100, 960);
        moves += k && (b > 1.1 * was || b < was / 1.1);
        was = b;
        if (b < lo) lo = b;
        if (b > hi) hi = b;
    }
    printf("morph lead: %d changes of tone in a second, brightest %.1f times the dullest\n", moves, hi / lo);
    CHECK(moves >= 14 && hi > 2.5 * lo);
}

static void test_flip_pluck(void)
{
    static float x[RATE];
    own_note(x, RATE, SC_VOICE_FLIP_PLUCK, 60, 65535u, 0.3f);
    /* Time spent high: the duty, cycle by cycle (183.5 samples). Level: the swing of a cycle. */
    static const float swing[4] = { 2.6f, 2.2f, 2.0f, 2.2f }; /* a thin pulse is played up a little */
    int seen[4] = { 0 }, drops = 0, flips = 0, last = -1;
    float was = 0.0f, before = 0.0f;
    for (uint32_t c = 1; c < 60; ++c) {
        const float *y = x + (uint32_t)((double)c * RATE / 261.6256);
        float lo = 0.0f, hi = 0.0f;
        int up = 0;
        for (int i = 0; i < 183; ++i) {
            if (y[i] > hi) hi = y[i];
            if (y[i] < lo) lo = y[i];
            up += y[i] > 0.0f;
        }
        if (hi - lo < 0.02f)
            break;
        static const int share[4] = { 23, 46, 92, 138 };
        for (int d = 0; d < 4; ++d)
            if (up > share[d] - 3 && up < share[d] + 3) {
                seen[d]++;
                flips += last >= 0 && last != d;
                last = d;
                const float level = (hi - lo) / swing[d];
                if (fabsf(level - before) < 0.04f * level) { /* not the cycle it changes in */
                    drops += was > 0.0f && level < 0.9f * was;
                    was = level;
                }
                before = level;
            }
    }
    printf("flip pluck: duties seen %d %d %d %d cycles, %d flips, %d drops before the last\n", seen[0], seen[1],
           seen[2], seen[3], flips, drops);
    CHECK(seen[0] && seen[1] && seen[2] && seen[3] && flips >= 6 && drops == 4);
}

/* The loop is the register's own, once round; as a note it is in tune, and it is no hiss: every
 * cycle is the last one again. */
static void test_tuned_static(void)
{
    unsigned r = 0x7FFFu;
    for (int i = 0; i < 40; ++i)
        r = ((r >> 1) & ~0x40u) | (((r ^ (r >> 1)) & 1u) << 14) | (((r ^ (r >> 1)) & 1u) << 6);
    int fits = 0; /* somewhere on the way round the two agree for 127 clocks */
    uint8_t bit[254];
    for (int i = 0; i < 254; ++i) {
        const unsigned in = (r ^ (r >> 1)) & 1u;
        bit[i] = r & 1u;
        r = ((r >> 1) & ~0x40u) | (in << 14) | (in << 6);
    }
    for (int at = 0; at < 127; ++at)
        fits += !memcmp(bit + at, k_quad_round, 127);
    CHECK(fits == 1);

    static float x[RATE];
    own_note(x, RATE, SC_VOICE_TUNED_STATIC, 55, 65535u, 0.3f); /* 196 Hz: 244.9 samples */
    double same = 0.0, off = 0.0, e = 1e-30;
    const uint32_t from = 2400, n = 1200;
    for (uint32_t i = from; i < from + n; ++i) {
        const double back = (double)i - RATE / 195.997718;
        const uint32_t k = (uint32_t)back;
        const double f = back - k, y = x[k] * (1.0 - f) + x[k + 1] * f;
        same += y * x[i];
        off += (double)x[i - 160] * x[i];
        e += 0.5 * (y * y + (double)x[i] * x[i]);
    }
    printf("tuned static: like itself a cycle ago %.2f, at another distance %.2f\n", same / e, off / e);
    CHECK(same > 0.9 * e && fabs(off) < 0.3 * e);
    /* Tone dims it, and the level stays. */
    static float dull[RATE], shrill[RATE];
    own_note(dull, RATE, SC_VOICE_TUNED_STATIC, 72, VEL, 0.0f);
    own_note(shrill, RATE, SC_VOICE_TUNED_STATIC, 72, VEL, 1.0f);
    CHECK(edge(shrill, 9600) > 2.0 * edge(dull, 9600));
    /* Also high up, where the pitch alone rounds the edges more than Tone asks: 40 to 200 ms. */
    static const uint32_t rates[3] = { RATE, 44100u, 32000u };
    static const float tones[3] = { 0.3f, 0.0f, 1.0f };
    double most = 0.0;
    for (int k = 0; k < 3; ++k)
        for (int pitch = 60; pitch <= 95; ++pitch) {
            double level[3];
            for (int t = 0; t < 3; ++t) {
                own_note_at(rates[k], x, rates[k] / 5u, SC_VOICE_TUNED_STATIC, (uint8_t)pitch, 65535u, tones[t]);
                level[t] = 1e-30;
                for (uint32_t i = rates[k] / 25u; i < rates[k] / 5u; ++i)
                    level[t] += (double)x[i] * x[i];
            }
            for (int t = 1; t < 3; ++t) {
                const double db = 10.0 * log10(level[t] / level[0]);
                most = fabs(db) > most ? fabs(db) : most;
                CHECK_MSG(fabs(db) < 1.0, "tuned static, key %d at %u Hz: tone %.0f moves the level by %.1f dB", pitch,
                          (unsigned)rates[k], (double)tones[t], db);
            }
        }
    printf("tuned static: tone moves the level by %.2f dB at most\n", most);
}

int main(void)
{
    test_api();
    test_voice();
    test_roles();
    test_macros();
    test_steps();
    test_folding();
    test_register();
    test_drums();
    test_takeover();
    test_styles();
    test_levels();
    test_character();
    test_instruments();
    test_stair_bass();
    test_morph_lead();
    test_flip_pluck();
    test_tuned_static();
    return test_finish("test_quad");
}
