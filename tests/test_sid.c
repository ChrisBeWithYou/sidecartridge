/* Three-oscillator engine: every role sounds, ends in exact silence and repeats bit for bit; macros,
 * glide, drum kit, folded partials, and the loudness of each role against the FM engine. */
#include "test_util.h"
#include "sc_internal.h"
#include "band_tables.h"
#include "sc_sid.h"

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
    const sc_engine_api *api = sc_engine_api_get(SC_ENGINE_SID);
    CHECK(api == &sc_sid_engine);
    CHECK(api->voice_state_size <= SC_VOICE_STATE_MAX);
    CHECK(api->native_character != SC_CHAR_CLEAN);
    const sc_character_api *own = sc_character_api_get(api->native_character);
    CHECK(own && own->state_size <= SC_CHAR_STATE_MAX);
    CHECK(api->voice_cost > sc_engine_api_get(SC_ENGINE_FM)->voice_cost);
    CHECK(!strcmp(sc_engine_label(SC_ENGINE_SID), "6581 SYNTH"));
    CHECK(!strcmp(sc_voice_label(SC_ENGINE_SID, SC_SEAT_CHORDS), "PULSE KEYS"));
    printf("voice state %u of %u bytes\n", (unsigned)api->voice_state_size,
           (unsigned)SC_VOICE_STATE_MAX);

    /* The engine without a note is silent, and so is one whose note has ended. */
    sc_song s;
    role_song(&s, SC_ENGINE_SID, SC_SEAT_CHORDS);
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
        sc_sid_engine.voice_init(vs.bytes, RATE);
        CHECK(!sc_sid_engine.render(vs.bytes, buf, 256u) && buf[0] == 0.0f && buf[255] == 0.0f);
        sc_sid_engine.note_on(vs.bytes, role, k_pitch[role], VEL, macros);
        for (int k = 0; k < 40; ++k)
            CHECK(sc_sid_engine.render(vs.bytes, buf, 256u));
        sc_sid_engine.note_off(vs.bytes);
        int blocks = 1;
        while (blocks < 1000 && sc_sid_engine.render(vs.bytes, buf, 256u))
            ++blocks;
        CHECK_MSG(blocks * 256 < (int)RATE, "%s: %d blocks after note off", k_role[role], blocks);
        memset(buf, 0, sizeof buf);
        CHECK(!sc_sid_engine.render(vs.bytes, buf, 256u));
        CHECK(buf[0] == 0.0f && buf[255] == 0.0f);
    }
}

static void test_roles(void)
{
    static const uint32_t rates[3] = { 48000u, 44100u, 32000u };
    for (uint8_t role = 0; role < SC_SEAT_DRUMS; ++role) {
        sc_song s;
        role_song(&s, SC_ENGINE_SID, role);
        for (int r = 0; r < 3; ++r) {
            const size_t hold = rates[r] / 2u, n = 4u * rates[r];
            float *a = note(&s, rates[r], 512, k_pitch[role], VEL, hold, n);
            float *b = note(&s, rates[r], 77, k_pitch[role], VEL, hold, n);
            const float p = buf_peak(a, 2 * n);
            if (r == 0)
                printf("%-7s peak %.3f  brightness %.4f  %4.0f ms after note off\n", k_role[role],
                       (double)p, brightness(a, 0, hold),
                       1000.0 * (double)(length_of(a, n) - hold) / rates[r]);
            CHECK_MSG(p > 0.1f && p < 0.9f, "%s peak %f", k_role[role], (double)p);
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
        CHECK_MSG(brightness(hard, 0, RATE / 8) > 1.03 * brightness(soft, 0, RATE / 8),
                  "%s: velocity does not brighten", k_role[role]);
        free(soft);
        free(hard);
    }
}

static float *macro_note(uint8_t role, int macro, float value, size_t hold, size_t total)
{
    sc_song s;
    role_song(&s, SC_ENGINE_SID, role);
    s.seats[0].patch.macros[macro] = value;
    return note(&s, RATE, 512, k_pitch[role], VEL, hold, total);
}

static void test_macros(void)
{
    for (uint8_t role = 0; role < SC_SEAT_DRUMS; ++role) {
        const size_t hold = RATE, n = 5u * RATE;
        double db[2];
        float *lo = macro_note(role, SC_MACRO_TONE, 0.0f, hold, n);
        float *hi = macro_note(role, SC_MACRO_TONE, 1.0f, hold, n);
        CHECK_MSG(brightness(hi, 0, hold) > 2.0 * brightness(lo, 0, hold), "%s: Tone",
                  k_role[role]);
        db[0] = 10.0 * log10(energy(hi, 0, hold) / energy(lo, 0, hold));
        free(lo);
        free(hi);
        lo = macro_note(role, SC_MACRO_SHAPE, 0.0f, hold, n);
        hi = macro_note(role, SC_MACRO_SHAPE, 1.0f, hold, n);
        /* shorter: less of the note is left once it has been struck */
        CHECK_MSG(energy(hi, hold / 8, hold) / energy(hi, 0, hold / 32) <
                      0.8 * energy(lo, hold / 8, hold) / energy(lo, 0, hold / 32),
                  "%s: Shape", k_role[role]);
        db[1] = 10.0 * log10(energy(hi, 0, hold) / energy(lo, 0, hold));
        printf("%-7s Tone 0 to 1 %+.1f dB, Shape 0 to 1 %+.1f dB\n", k_role[role], db[0], db[1]);
        CHECK_MSG(db[0] > -1.0 && db[0] < 6.0 && fabs(db[1]) < (role == SC_SEAT_ARP ? 7.0 : 4.5), "%s: level moves %.1f %.1f dB",
                  k_role[role], db[0], db[1]);
        free(lo);
        free(hi);

        lo = macro_note(role, SC_MACRO_MOTION, 0.0f, hold, n);
        hi = macro_note(role, SC_MACRO_MOTION, 1.0f, hold, n);
        CHECK_MSG(memcmp(lo, hi, sizeof(float) * 2 * hold) != 0, "%s: Motion", k_role[role]);
        free(lo);
        free(hi);

        lo = macro_note(role, SC_MACRO_SPACE, 0.0f, hold, n);
        hi = macro_note(role, SC_MACRO_SPACE, 1.0f, hold, n);
        CHECK_MSG(!memcmp(lo, hi, sizeof(float) * 2 * hold), "%s: Space before note off",
                  k_role[role]);
        CHECK_MSG(length_of(hi, n) - hold > 2 * (length_of(lo, n) - hold), "%s: Space release",
                  k_role[role]);
        CHECK_MSG(brightness(hi, hold + 960, hold + 2400) >
                      1.1 * brightness(lo, hold + 960, hold + 2400),
                  "%s: Space tail %f to %f", k_role[role], brightness(lo, hold + 960, hold + 2400),
                  brightness(hi, hold + 960, hold + 2400));
        CHECK(length_of(hi, n) < 4u * RATE);
        free(lo);
        free(hi);
    }

    /* Values outside 0..1 and NaN are safe at the plug interface. */
    const float bad[3] = { -5.0f, 1.0e9f, NAN };
    for (uint8_t role = 0; role < SC_SEAT_ROLE_COUNT; ++role)
        for (int k = 0; k < 3; ++k) {
            sc_song s;
            role_song(&s, SC_ENGINE_SID, role);
            for (int m = 0; m < SC_MACROS; ++m)
                s.seats[0].patch.macros[m] = bad[k];
            float *b = note(&s, RATE, 512, k_pitch[role], 65535, 4800, 4 * RATE);
            CHECK_MSG(clean_numbers(b, 8 * RATE) && buf_peak(b, 8 * RATE) > 0.05f, "%s peak %f",
                      k_role[role], (double)buf_peak(b, 8 * RATE));
            free(b);
        }

    /* Every key with the macros at every corner: finite, bounded, never silent. Straight at
     * the plug interface, so nothing can hide behind the limiter. */
    static float buf[8192];
    float loudest = 0.0f;
    for (uint8_t role = 0; role < SC_SEAT_ROLE_COUNT; ++role)
        for (int pitch = 0; pitch < 128; ++pitch)
            for (int corner = 0; corner < 16; ++corner) {
                union { double align; void *p; uint8_t bytes[SC_VOICE_STATE_MAX]; } vs;
                float macros[SC_MACROS];
                for (int m = 0; m < SC_MACROS; ++m)
                    macros[m] = (corner >> m) & 1 ? 1.0f : 0.0f;
                memset(buf, 0, sizeof buf);
                sc_sid_engine.voice_init(vs.bytes, corner & 1 ? 32000u : RATE);
                sc_sid_engine.note_on(vs.bytes, role, (uint8_t)pitch, 65535u, macros);
                (void)sc_sid_engine.render(vs.bytes, buf, 6000u);
                sc_sid_engine.note_off(vs.bytes);
                (void)sc_sid_engine.render(vs.bytes, buf + 6000, 2192u);
                const float p = buf_peak(buf, 8192);
                CHECK_MSG(buf_finite(buf, 8192) && p > 0.005f && p < 2.0f,
                          "%s pitch %d corner %d peak %f", k_role[role], pitch, corner, (double)p);
                if (p > loudest) loudest = p;
            }
    printf("loudest single voice at any key and corner: %.2f\n", (double)loudest);
}

/* Posting the same sound again must not disturb a held note; a new one must be heard. */
static void test_macro_update(void)
{
    sc_song s, brighter;
    role_song(&s, SC_ENGINE_SID, SC_SEAT_SECTION);
    brighter = s;
    brighter.seats[0].patch.macros[SC_MACRO_TONE] = 1.0f;
    float *part[3];
    for (int k = 0; k < 3; ++k) {
        test_engine t = te_make(RATE, 512u);
        te_post_song(&t, &s);
        te_post_note(&t, SC_CMD_NOTE_ON, 0, 60, VEL);
        free(te_render(&t, RATE / 2, 480));
        if (k)
            te_post_song(&t, k == 1 ? &s : &brighter);
        part[k] = te_render(&t, RATE / 2, 480);
        te_free(&t);
    }
    CHECK(!memcmp(part[0], part[1], sizeof(float) * RATE));
    CHECK(brightness(part[2], 0, RATE / 2) > 1.3 * brightness(part[0], 0, RATE / 2));
    for (int k = 0; k < 3; ++k)
        free(part[k]);
}

/* A high note, wide open: what does not lie on a harmonic has folded back from above. Hann
 * window, one DFT bin at a time from 40 Hz to 15 kHz: below that lies the slow wander that a moving
 * pulse width leaves behind the soft clip, which the character's DC blocker takes away. */
static void test_folding(void)
{
    enum { N = 4096 };
    static const uint8_t pitch[3] = { 88, 97, 103 };
    static const uint32_t rates[2] = { 48000u, 44100u };
    static double cosine[N];
    for (int i = 0; i < N; ++i)
        cosine[i] = cos(6.283185307179586 * i / N);
    for (uint8_t role = 0; role < SC_SEAT_DRUMS; ++role) {
        static const double bound[3] = { -50.0, -43.0, -36.0 };
        double worst[3] = { -200.0, -200.0, -200.0 }, low_worst[3] = { -200.0, -200.0, -200.0 };
        for (int r = 0; r < 2; ++r)
            for (int k = 0; k < 3; ++k)
                for (int shape = 0; shape < 3; ++shape) {
                    sc_song s;
                    role_song(&s, SC_ENGINE_SID, role);
                    s.seats[0].patch.macros[SC_MACRO_TONE] = 1.0f;
                    s.seats[0].patch.macros[SC_MACRO_SHAPE] = 0.5f * (float)shape;
                    s.seats[0].patch.macros[SC_MACRO_MOTION] = 0.0f;
                    float *b = note(&s, rates[r], 512, pitch[k], VEL, rates[r], rates[r] + 8);
                    const double f0 = 440.0 * pow(2.0, (pitch[k] - 69) / 12.0) *
                                      (role == SC_SEAT_LEAD ? 0.5 : 1.0);
                    const double bin_hz = (double)rates[r] / N;
                    double on = 0.0, off = 0.0, below = 0.0;
                    for (int q = (int)(40.0 / bin_hz) + 2; q * bin_hz < 15000.0; ++q) {
                        double re = 0.0, im = 0.0;
                        for (int i = 0; i < N; ++i) {
                            const double x = (double)b[2 * (rates[r] / 4 + (uint32_t)i)] *
                                             (0.5 - 0.5 * cosine[i]);
                            re += x * cosine[(q * i) % N];
                            im += x * cosine[(q * i + N / 4) % N];
                        }
                        const double hz = q * bin_hz, e = re * re + im * im;
                        const double h = floor(hz / f0 + 0.5);
                        if (h >= 1.0 && fabs(hz - h * f0) < 60.0 + 0.02 * hz)
                            on += e;
                        else
                            off += e;
                        if (hz < 0.9 * f0 - 60.0)
                            below += e;
                    }
                    const double db = 10.0 * log10(off / on + 1e-20);
                    const double low = 10.0 * log10(below / on + 1e-20);
                    if (db > worst[k]) worst[k] = db;
                    if (low > low_worst[k]) low_worst[k] = low;
                    free(b);
                }
        printf("%-7s", k_role[role]);
        for (int k = 0; k < 3; ++k)
            printf("  key %d: %.0f dB off the harmonics, %.0f dB below", pitch[k], worst[k],
                   low_worst[k]);
        printf("\n");
        /* what sings a wrong pitch lies below the note; above it the rest is masked */
        for (int k = 0; k < 3; ++k)
            CHECK_MSG(worst[k] < -32.0 && low_worst[k] < bound[k], "%s key %d folds back",
                      k_role[role], pitch[k]);
    }
}

static void test_drums(void)
{
    double bright[SC_BAND_DV_COUNT];
    float closed_peak = 0.0f;
    sc_song s, fm;
    role_song(&s, SC_ENGINE_SID, SC_SEAT_DRUMS);
    role_song(&fm, SC_ENGINE_FM, SC_SEAT_DRUMS);
    const uint16_t vel = (uint16_t)(65535u * 78u / 100u), ghost = (uint16_t)(65535u * 32u / 100u);
    for (uint8_t id = 0; id < SC_BAND_DV_COUNT; ++id) {
        const size_t n = 6u * RATE;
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

/* A voice taken while sounding hands over without a jump. After the short fade the new note
 * is exactly the note on its own, except on bass and lead, which glide there: those depend on
 * the pitch before and on nothing earlier. */
static void test_takeover(void)
{
    for (uint8_t role = 0; role < SC_SEAT_DRUMS; ++role) {
        const bool glides = role == SC_SEAT_BASS || role == SC_SEAT_LEAD;
        const uint8_t first = k_pitch[role], next = (uint8_t)(first + 7);
        sc_song s;
        role_song(&s, SC_ENGINE_SID, role);
        s.seats[0].voice_cap = 1;
        float *b[3];
        for (int k = 0; k < 3; ++k) { /* alone; after a note; after two notes */
            test_engine t = te_make(RATE, 512u);
            te_post_song(&t, &s);
            free(te_render(&t, 600, 300));
            if (k == 2) {
                te_post_note(&t, SC_CMD_NOTE_ON, 0, (uint8_t)(first - 5), VEL);
                free(te_render(&t, 3333, 500));
            }
            float last = 0.0f;
            if (k) {
                te_post_note(&t, SC_CMD_NOTE_ON, 0, first, VEL);
                float *a = te_render(&t, 9000, 500);
                last = a[2 * 8999];
                free(a);
            }
            te_post_note(&t, SC_CMD_NOTE_ON, 0, next, VEL);
            b[k] = te_render(&t, 24000, 512);
            sc_stats st;
            sc_engine_stats(t.e, &st);
            CHECK(st.voices_active == 1 && st.voices_stolen == k);
            CHECK_MSG(fabsf(b[k][0] - last) < 0.05f, "%s hand-over step %f", k_role[role],
                      (double)fabsf(b[k][0] - last));
            te_free(&t);
        }
        const size_t n = sizeof(float) * 2 * (24000 - 120);
        CHECK_MSG(!memcmp(b[1] + 240, b[2] + 240, n), "%s remembers too much", k_role[role]);
        CHECK_MSG((memcmp(b[0] + 240, b[1] + 240, n) != 0) == glides, "%s glide", k_role[role]);
        for (int k = 0; k < 3; ++k)
            free(b[k]);
    }
}

/* Every style: pass 2 equals pass 3, a second engine at another block size agrees, nothing is
 * dropped, and the mix stays under the ceiling. */
static void test_styles(void)
{
    float loudest = 0.0f;
    FOR_PLAYED_STYLES(style, 2) {
        sc_song s;
        sc_song_demo(&s);
        sc_song_apply_style(&s, style, 0, 1, false);
        s.seats[SC_SEAT_ARP].enabled = 0;
        sc_song_set_engine(&s, SC_ENGINE_SID);
        const size_t L = (size_t)sc_song_loop_frames(&s, RATE);
        float *b[2];
        for (int k = 0; k < 2; ++k) {
            test_engine t = te_make(RATE, 512u);
            te_post_song(&t, &s);
            te_post(&t, SC_CMD_PLAY);
            b[k] = te_render(&t, 3 * L, k ? 333u : 512u);
            sc_stats st;
            sc_engine_stats(t.e, &st);
            CHECK(st.commands_dropped == 0);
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
        for (int k = from; k < to; k += notes ? 1 : 2) { /* every other style will do */
            double a, b;
            if (notes) {
                sc_song s, f;
                role_song(&s, SC_ENGINE_SID, role);
                role_song(&f, SC_ENGINE_FM, role);
                float *x = note(&s, RATE, 512, (uint8_t)(60 + 6 * k), VEL, RATE / 2, RATE);
                float *y = note(&f, RATE, 512, (uint8_t)(60 + 6 * k), VEL, RATE / 2, RATE);
                a = sqrt(energy(x, 0, RATE));
                b = sqrt(energy(y, 0, RATE));
                free(x);
                free(y);
            } else {
                a = role_rms(SC_ENGINE_SID, role, k);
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

/* The native character: silence in, silence out; a chord bends, a quiet note passes; no DC. */
static void test_character(void)
{
    const sc_character_api *c = sc_character_api_get(sc_sid_engine.native_character);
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
    CHECK(grown > 15.0 && grown < 23.0);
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
        if (!sc_voice_name(SC_ENGINE_SID, id))
            continue;
        union { double align; void *p; uint8_t bytes[SC_VOICE_STATE_MAX]; } v, w;
        memset(a, 0, sizeof a);
        memset(b, 0, sizeof b);
        sc_sid_engine.voice_init(v.bytes, RATE);
        sc_sid_engine.voice_init(w.bytes, RATE);
        /* w has played another sound to its end first */
        static float waste[8 * RATE];
        sc_sid_engine.note_on(w.bytes, SC_SEAT_LEAD, 40, VEL, macros);
        (void)sc_sid_engine.render(w.bytes, waste, 5000u);
        sc_sid_engine.note_off(w.bytes);
        CHECK(!sc_sid_engine.render(w.bytes, waste, 8u * RATE - 5000u));
        sc_sid_engine.note_on(v.bytes, id, 57, VEL, macros);
        sc_sid_engine.note_on(w.bytes, id, 57, VEL, macros);
        (void)sc_sid_engine.render(v.bytes, a, OFF);
        for (uint32_t at = 0; at < OFF; at += 7u)
            (void)sc_sid_engine.render(w.bytes, b + at, OFF - at < 7u ? OFF - at : 7u);
        sc_sid_engine.note_off(v.bytes);
        sc_sid_engine.note_off(w.bytes);
        (void)sc_sid_engine.render(v.bytes, a + OFF, N - OFF);
        (void)sc_sid_engine.render(w.bytes, b + OFF, N - OFF);
        CHECK_MSG(!memcmp(a, b, sizeof a), "%s depends on the past or the block",
                  sc_voice_name(SC_ENGINE_SID, id));
        CHECK_MSG(buf_peak(a, N) > 0.1f && buf_peak(a, N) < 1.9f, "%s peak %f",
                  sc_voice_name(SC_ENGINE_SID, id), (double)buf_peak(a, N));
        ++count;
    }
    printf("%d instruments\n", count);
    CHECK(count >= 30);
}

/* One voice of an instrument straight at the plug interface, held. */
static void hold_note(float *x, size_t n, uint8_t id, uint8_t pitch)
{
    const float macros[SC_MACROS] = { 0.3f, 0.25f, 0.0f, 0.0f };
    union { double align; void *p; uint8_t bytes[SC_VOICE_STATE_MAX]; } v;
    memset(x, 0, n * sizeof *x);
    sc_sid_engine.voice_init(v.bytes, RATE);
    sc_sid_engine.note_on(v.bytes, id, pitch, VEL, macros);
    (void)sc_sid_engine.render(v.bytes, x, (uint32_t)n);
}

/* Power of a sine of this frequency in a Hann window, against 1 for a full-scale one. */
static double tone_at(const float *x, int n, double hz)
{
    double re = 0.0, im = 0.0;
    for (int i = 0; i < n; ++i) {
        const double w = 0.5 - 0.5 * cos(6.283185307179586 * i / n), a = 6.283185307179586 * hz * i / RATE;
        re += (double)x[i] * w * cos(a);
        im += (double)x[i] * w * sin(a);
    }
    return (re * re + im * im) * 16.0 / ((double)n * n);
}

static double power(const float *x, int n) /* windowed the same way */
{
    double e = 0.0;
    for (int i = 0; i < n; ++i) {
        const double w = 0.5 - 0.5 * cos(6.283185307179586 * i / n);
        e += (double)x[i] * x[i] * w * w;
    }
    return e * 16.0 / (3.0 * n);
}

static double edge(const float *x, int n) /* brightness() of a mono buffer */
{
    double d = 0.0, e = 1e-30;
    for (int i = 1; i < n; ++i) {
        d += ((double)x[i] - x[i - 1]) * ((double)x[i] - x[i - 1]);
        e += (double)x[i] * x[i];
    }
    return d / e;
}

/* The signature sounds are what they say they are. */
static void test_signatures(void)
{
    enum { FRAME = RATE / 50, LONG = 2 * RATE };
    static float x[LONG];
    static const uint8_t id[4] = { SC_VOICE_HIT_BASS, SC_VOICE_FIFTH_ARP, SC_VOICE_SWEEP_LEAD, SC_VOICE_RING_LEAD };
    for (int i = 0; i < 4; ++i)
        CHECK(id[i] == 120 + i && sc_voice_name(SC_ENGINE_SID, id[i]) != NULL);

    /* A snare and a bass in one voice: noise, pulse, noise, then a bass that is as loud on every key
     * and brighter than the older one-voice bass and drum. */
    double low = 1e9, high = 0.0;
    for (uint8_t pitch = 28; pitch <= 48; pitch = (uint8_t)(pitch + 5)) {
        hold_note(x, LONG, id[0], pitch);
        const double hit[4] = { edge(x, FRAME), edge(x + FRAME, FRAME), edge(x + 2 * FRAME, FRAME), edge(x + 5 * FRAME, FRAME) };
        CHECK_MSG(hit[0] > 10.0 * hit[1] && hit[2] > 10.0 * hit[1] && hit[2] > 10.0 * hit[3],
                  "hit bass key %d: frames %f %f %f, note %f", pitch, hit[0], hit[1], hit[2], hit[3]);
        const double e = power(x + 5 * FRAME, 5 * FRAME);
        if (e < low) low = e;
        if (e > high) high = e;
    }
    CHECK_MSG(high < 1.4 * low, "hit bass: %.1f dB between keys", 10.0 * log10(high / low));
    hold_note(x, LONG, id[0], 36);
    const double open = edge(x + 7 * FRAME, 8 * FRAME);
    hold_note(x, LONG, SC_VOICE_THUMP_BASS, 36);
    const double shut = edge(x + 7 * FRAME, 8 * FRAME);
    CHECK_MSG(open > 3.0 * shut, "hit bass: %f against %f", open, shut);

    /* Root, fifth, octave: one a frame, round and round. */
    hold_note(x, LONG, id[1], 72);
    for (int k = 0; k < 12; ++k) {
        static const double ratio[3] = { 1.0, 1.4983070768766815, 2.0 };
        const double f0 = 523.2511306, own = tone_at(x + k * FRAME, FRAME, f0 * ratio[k % 3]);
        for (int o = 0; o < k % 3; ++o) /* the ones below it are not there; above it are its partials */
            CHECK_MSG(own > 10.0 * tone_at(x + k * FRAME, FRAME, f0 * ratio[o]), "fifth arp frame %d", k);
        CHECK_MSG(own > 0.05 * power(x + k * FRAME, FRAME), "fifth arp frame %d: %f", k, own / power(x + k * FRAME, FRAME));
    }

    /* The filter opens over the note, and the second partial comes and goes with the pulse width. */
    hold_note(x, LONG, id[2], 72);
    const double early = edge(x, 2 * FRAME), late = edge(x + 20 * FRAME, 5 * FRAME);
    double least = 1e9, most = 0.0;
    for (int k = 20; k < 95; k += 5) {
        const double r = tone_at(x + k * FRAME, 5 * FRAME, 1046.5022612) / power(x + k * FRAME, 5 * FRAME);
        if (r < least) least = r;
        if (r > most) most = r;
    }
    printf("sweep lead: brightness %.3f to %.3f, second partial moves %.0f dB\n", early, late, 10.0 * log10(most / least));
    CHECK(late > 4.0 * early && most > 10.0 * least);

    /* Struck metal first, in tune later. */
    double share[2] = { 0.0, 0.0 };
    hold_note(x, LONG, id[3], 60);
    for (int w = 0; w < 2; ++w) {
        const float *p = x + (w ? 80 * FRAME : FRAME / 2);
        for (int h = 1; h * 261.6255653 < 20000.0; ++h)
            share[w] += tone_at(p, 7 * FRAME, h * 261.6255653) / power(p, 7 * FRAME);
    }
    printf("ring lead: %.0f %% on the harmonics at first, %.0f %% in the end\n", 100.0 * share[0], 100.0 * share[1]);
    CHECK(share[0] < 0.35 && share[1] > 0.6);

    for (int i = 0; i < 4; ++i) {
        /* every key and corner: finite, bounded, never silent */
        const uint8_t home = i == 0 ? SC_SEAT_BASS : i == 1 ? SC_SEAT_ARP : SC_SEAT_LEAD;
        for (int pitch = 0; pitch < 128; ++pitch)
            for (int corner = 0; corner < 16; ++corner) {
                union { double align; void *p; uint8_t bytes[SC_VOICE_STATE_MAX]; } v;
                float macros[SC_MACROS];
                for (int m = 0; m < SC_MACROS; ++m)
                    macros[m] = (corner >> m) & 1 ? 1.0f : 0.0f;
                memset(x, 0, 8192 * sizeof *x);
                sc_sid_engine.voice_init(v.bytes, corner & 1 ? 32000u : RATE);
                sc_sid_engine.note_on(v.bytes, id[i], (uint8_t)pitch, 65535u, macros);
                (void)sc_sid_engine.render(v.bytes, x, 6000u);
                sc_sid_engine.note_off(v.bytes);
                (void)sc_sid_engine.render(v.bytes, x + 6000, 2192u);
                const float p = buf_peak(x, 8192);
                CHECK_MSG(buf_finite(x, 8192) && p > 0.005f && p < 2.0f, "%u key %d corner %d peak %f",
                          id[i], pitch, corner, (double)p);
            }

        /* in a band: the third pass is the second, whatever the block, stolen voices or not */
        sc_song s;
        sc_song_demo(&s);
        sc_song_apply_style(&s, 0, 0, 1, false);
        sc_song_set_engine(&s, SC_ENGINE_SID);
        const int seat = i == 0 ? SC_SEAT_BASS : SC_SEAT_CHORDS;
        CHECK(sc_seat_set_voice(&s.seats[seat], id[i]) && sc_seat_voice_role(&s.seats[seat]) == home);
        s.seats[seat].voice_cap = 2;
        const size_t L = (size_t)sc_song_loop_frames(&s, RATE);
        float *b[2];
        for (int k = 0; k < 2; ++k) {
            test_engine t = te_make(RATE, 512u);
            te_post_song(&t, &s);
            te_post(&t, SC_CMD_PLAY);
            b[k] = te_render(&t, 3 * L, k ? 333u : 512u);
            te_free(&t);
        }
        CHECK_MSG(!memcmp(b[0], b[1], sizeof(float) * 6 * L), "%u differs by block", id[i]);
        CHECK_MSG(!memcmp(b[0] + 2 * L, b[0] + 4 * L, sizeof(float) * 2 * L), "%u does not repeat", id[i]);
        free(b[0]);
        free(b[1]);
    }
}

int main(void)
{
    test_api();
    test_voice();
    test_roles();
    test_macros();
    test_macro_update();
    test_folding();
    test_drums();
    test_takeover();
    test_styles();
    test_levels();
    test_character();
    test_instruments();
    test_signatures();
    return test_finish("test_sid");
}
