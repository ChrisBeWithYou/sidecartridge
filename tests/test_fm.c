/* FM engine: every role sounds, ends in exact silence and repeats bit for bit; macros,
 * drum kit, takeover, character, and the loudness of each role against the chip engine. */
#include "pedal_rule.h"
#include "test_util.h"
#include "sc_internal.h"
#include "band_tables.h"
#include "sc_fm.h"

#define RATE 48000u
#define VEL  50000u

static const char *const k_role[SC_SEAT_ROLE_COUNT] = {
    "chords", "bass", "arp", "lead", "section", "drums"
};
static const uint8_t k_pitch[SC_SEAT_ROLE_COUNT] = { 60, 36, 72, 76, 64, 0 };

/* Seat 0 plays `role` alone at level 1, stopped, for live notes. */
static void role_song(sc_song *s, uint8_t engine, uint8_t role, uint8_t character)
{
    sc_song_demo(s);
    sc_seat_default(&s->seats[0], role);
    s->seats[0].level = 1.0f / SC_OUTPUT_GAIN; /* the sound itself, not the limiter */
    s->seats[0].patch.character = character;
    sc_song_set_engine(s, engine);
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
    if (total - hold >= 2u * rate)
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
        double x = (double)b[2 * i] - b[2 * (i - 1)];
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
    const sc_engine_api *api = sc_engine_api_get(SC_ENGINE_FM);
    CHECK(api == &sc_fm_engine);
    CHECK(api->voice_state_size <= SC_VOICE_STATE_MAX);
    CHECK(sc_fm_character.state_size <= SC_CHAR_STATE_MAX);
    CHECK(sc_character_api_get(api->native_character) == &sc_fm_character);
    CHECK(api->voice_cost > sc_engine_api_get(SC_ENGINE_CHIP)->voice_cost);
    printf("voice state %u of %u bytes, character %u bytes\n", (unsigned)api->voice_state_size,
           (unsigned)SC_VOICE_STATE_MAX, (unsigned)sc_fm_character.state_size);

    CHECK(!strcmp(sc_engine_label(SC_ENGINE_CHIP), "8-BIT"));
    CHECK(!strcmp(sc_engine_label(SC_ENGINE_FM), "16-BIT FM"));
    CHECK(sc_engine_label(SC_ENGINE_COUNT) == NULL && sc_engine_label(255) == NULL);

    sc_song a, b;
    sc_song_demo(&a);
    b = a;
    sc_song_set_engine(&b, SC_ENGINE_COUNT); /* unknown: untouched */
    CHECK(!memcmp(&a, &b, sizeof a));
    sc_song_set_engine(&b, SC_ENGINE_FM);
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        CHECK(b.seats[i].patch.engine == SC_ENGINE_FM);
        CHECK(b.seats[i].patch.character == SC_CHAR_NATIVE);
    }
    sc_song_set_engine(&b, SC_ENGINE_CHIP);
    CHECK(!memcmp(&a, &b, sizeof a));
}

/* The plug interface itself: a voice sounds until note off, then reports silence and adds
 * nothing more. Its levels stay out of the denormal range by construction, so this also
 * holds without flush-to-zero. */
static void test_voice(void)
{
    const float macros[SC_MACROS] = { 0.3f, 0.0f, 0.3f, 0.0f };
    for (uint8_t role = 0; role < SC_SEAT_DRUMS; ++role) {
        union { double align; void *p; uint8_t bytes[SC_VOICE_STATE_MAX]; } vs;
        float buf[256];
        sc_fm_engine.voice_init(vs.bytes, RATE);
        sc_fm_engine.note_on(vs.bytes, role, k_pitch[role], VEL, macros);
        for (int k = 0; k < 40; ++k) {
            memset(buf, 0, sizeof buf);
            CHECK(sc_fm_engine.render(vs.bytes, buf, 256u));
        }
        sc_fm_engine.note_off(vs.bytes);
        int blocks = 0;
        while (blocks < 1000) {
            memset(buf, 0, sizeof buf);
            ++blocks;
            if (!sc_fm_engine.render(vs.bytes, buf, 256u))
                break;
            for (int i = 0; i < 256; ++i)
                CHECK(isfinite(buf[i]));
        }
        CHECK_MSG(blocks * 256 < (int)RATE, "%s: %d blocks after note off", k_role[role], blocks);
        memset(buf, 0, sizeof buf);
        CHECK(!sc_fm_engine.render(vs.bytes, buf, 256u));
        CHECK(buf[0] == 0.0f && buf[255] == 0.0f);
    }
}

static void test_roles(void)
{
    static const uint32_t rates[3] = { 48000u, 44100u, 32000u };
    for (uint8_t role = 0; role < SC_SEAT_DRUMS; ++role) {
        for (int r = 0; r < 3; ++r)
            for (int character = 0; character < SC_CHAR_COUNT; ++character) {
                sc_song s;
                role_song(&s, SC_ENGINE_FM, role, (uint8_t)character);
                const size_t hold = rates[r] / 2u, n = 4u * rates[r];
                float *a = note(&s, rates[r], 512, k_pitch[role], VEL, hold, n);
                float *b = note(&s, rates[r], 77, k_pitch[role], VEL, hold, n);
                float p = buf_peak(a, 2 * n);
                CHECK_MSG(p > 0.1f && p < 0.9f, "%s peak %f", k_role[role], (double)p);
                CHECK_MSG(clean_numbers(a, 2 * n), "%s: NaN or denormal", k_role[role]);
                CHECK_MSG(!memcmp(a, b, sizeof(float) * 2 * n), "%s differs by block size",
                          k_role[role]);
                CHECK_MSG(fabsf(a[0]) < 0.02f, "%s starts with a step", k_role[role]);
                if (character == SC_CHAR_CLEAN) /* no filter state: exact zeros */
                    CHECK_MSG(length_of(a, n) < hold + rates[r], "%s rings on", k_role[role]);
                free(a);
                free(b);
            }
        /* Harder notes are louder, and brighter where velocity opens the modulators. */
        sc_song s;
        role_song(&s, SC_ENGINE_FM, role, SC_CHAR_CLEAN);
        float *soft = note(&s, RATE, 512, k_pitch[role], 16000, RATE / 4, RATE);
        float *hard = note(&s, RATE, 512, k_pitch[role], 65535, RATE / 4, RATE);
        CHECK(energy(hard, 0, RATE) > 8.0 * energy(soft, 0, RATE));
        CHECK_MSG(brightness(hard, 0, RATE / 8) > 1.03 * brightness(soft, 0, RATE / 8),
                  "%s: velocity does not brighten", k_role[role]);
        free(soft);
        free(hard);
    }
}

/* Rising zero crossings: shortest and longest interval. */
static int wobble(const float *b, size_t from, size_t to)
{
    long last = -1;
    int mn = 1 << 30, mx = 0;
    for (size_t i = from + 1; i < to; ++i)
        if (b[2 * (i - 1)] <= 0.0f && b[2 * i] > 0.0f) {
            if (last >= 0) {
                int d = (int)((long)i - last);
                if (d < mn) mn = d;
                if (d > mx) mx = d;
            }
            last = (long)i;
        }
    return mx - mn;
}

static float *macro_note(uint8_t role, int macro, float value, size_t hold, size_t total)
{
    sc_song s;
    role_song(&s, SC_ENGINE_FM, role, SC_CHAR_CLEAN);
    if (macro >= 0)
        s.seats[0].patch.macros[macro] = value;
    return note(&s, RATE, 512, k_pitch[role], VEL, hold, total);
}

static void test_macros(void)
{
    for (uint8_t role = 0; role < SC_SEAT_DRUMS; ++role) {
        const size_t hold = RATE, n = 4u * RATE;
        float *lo = macro_note(role, SC_MACRO_TONE, 0.0f, hold, n);
        float *hi = macro_note(role, SC_MACRO_TONE, 1.0f, hold, n);
        CHECK_MSG(brightness(hi, 0, hold) > 1.4 * brightness(lo, 0, hold),
                  "%s: Tone", k_role[role]);
        double tone_db = 10.0 * log10(energy(hi, 0, hold) / energy(lo, 0, hold));
        CHECK_MSG(fabs(tone_db) < 2.0, "%s: Tone moves the level %.1f dB", k_role[role], tone_db);
        free(lo);
        free(hi);

        lo = macro_note(role, SC_MACRO_SHAPE, 0.0f, hold, n);
        hi = macro_note(role, SC_MACRO_SHAPE, 1.0f, hold, n);
        CHECK_MSG(energy(hi, hold / 2, hold) < 0.1 * energy(lo, hold / 2, hold), "%s: Shape",
                  k_role[role]);
        free(lo);
        free(hi);

        lo = macro_note(role, SC_MACRO_SPACE, 0.0f, hold, n);
        hi = macro_note(role, SC_MACRO_SPACE, 1.0f, hold, n);
        CHECK_MSG(length_of(hi, n) - hold > 2 * (length_of(lo, n) - hold), "%s: Space release",
                  k_role[role]);
        CHECK_MSG(memcmp(lo, hi, sizeof(float) * hold) != 0, "%s: Space drift", k_role[role]);
        CHECK(length_of(hi, n) < 3u * RATE);
        free(lo);
        free(hi);
    }

    /* Motion: vibrato on the lead, already present at 0, deeper at 1, and none at the start;
     * tremolo on the chords. */
    float *still = macro_note(SC_SEAT_LEAD, SC_MACRO_MOTION, 0.0f, RATE, 2 * RATE);
    float *deep = macro_note(SC_SEAT_LEAD, SC_MACRO_MOTION, 1.0f, RATE, 2 * RATE);
    CHECK(!memcmp(still, deep, sizeof(float) * 2 * (RATE / 5)));
    int w0 = wobble(still, RATE / 20, RATE / 5), w1 = wobble(still, RATE * 6 / 10, RATE),
        w2 = wobble(deep, RATE * 6 / 10, RATE);
    CHECK_MSG(w1 > w0 && w2 > 2 * w1, "vibrato %d, %d, %d", w0, w1, w2);
    free(still);
    free(deep);
    double dip[2];
    for (int m = 0; m < 2; ++m) {
        float *b = macro_note(SC_SEAT_CHORDS, SC_MACRO_MOTION, (float)m, 2 * RATE, 3 * RATE);
        double lo = 1e30, hi = 0.0;
        for (size_t w = RATE; w < RATE + RATE / 5; w += 960) { /* 20 ms windows, one LFO turn */
            double e = energy(b, w, w + 960);
            if (e < lo) lo = e;
            if (e > hi) hi = e;
        }
        dip[m] = hi / lo;
        free(b);
    }
    CHECK_MSG(dip[1] > 1.5 * dip[0], "tremolo %f, %f", dip[0], dip[1]);

    /* Values outside 0..1 and NaN are safe at the plug interface. */
    const float bad[3] = { -5.0f, 1.0e9f, NAN };
    for (uint8_t role = 0; role < SC_SEAT_ROLE_COUNT; ++role)
        for (int k = 0; k < 3; ++k) {
            sc_song s;
            role_song(&s, SC_ENGINE_FM, role, SC_CHAR_NATIVE);
            for (int m = 0; m < SC_MACROS; ++m)
                s.seats[0].patch.macros[m] = bad[k];
            float *b = note(&s, RATE, 512, k_pitch[role], 65535, 4800, 4 * RATE);
            CHECK(clean_numbers(b, 8 * RATE) && buf_peak(b, 8 * RATE) > 0.05f);
            free(b);
        }

    /* The whole keyboard with everything open: finite and bounded. */
    for (uint8_t role = 0; role < SC_SEAT_DRUMS; ++role)
        for (int pitch = 0; pitch < 128; pitch += 9) {
            sc_song s;
            role_song(&s, SC_ENGINE_FM, role, SC_CHAR_CLEAN);
            for (int m = 0; m < SC_MACROS; ++m)
                s.seats[0].patch.macros[m] = 1.0f;
            float *b = note(&s, 32000u, 512, (uint8_t)pitch, 65535, 3200, 6400);
            CHECK(clean_numbers(b, 12800) && buf_peak(b, 12800) < 0.95f);
            free(b);
        }
}

/* Posting the same sound again must not disturb a held note; a new one must be heard. */
static void test_macro_update(void)
{
    sc_song s, brighter;
    role_song(&s, SC_ENGINE_FM, SC_SEAT_SECTION, SC_CHAR_NATIVE);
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

static void test_drums(void)
{
    double bright[SC_BAND_DV_COUNT];
    float closed_peak = 0.0f;
    sc_song s, chip;
    role_song(&s, SC_ENGINE_FM, SC_SEAT_DRUMS, SC_CHAR_CLEAN);
    role_song(&chip, SC_ENGINE_CHIP, SC_SEAT_DRUMS, SC_CHAR_CLEAN);
    const uint16_t vel = (uint16_t)(65535u * 78u / 100u), ghost = (uint16_t)(65535u * 32u / 100u);
    for (uint8_t id = 0; id < SC_BAND_DV_COUNT; ++id) {
        const size_t n = 4u * RATE;
        float *b = note(&s, RATE, 512, id, vel, 2 * RATE, n);
        float *again = note(&s, RATE, 77, id, vel, 2 * RATE, n);
        float *soft = note(&s, RATE, 512, id, ghost, 2 * RATE, n);
        float *ref = note(&chip, RATE, 512, id, vel, 2 * RATE, n);
        const size_t len = length_of(b, n);
        const float p = buf_peak(b, 2 * n);
        const double db = 10.0 * log10(energy(b, 0, n) / energy(ref, 0, n));
        bright[id] = brightness(b, 0, len);
        printf("drum %2d: peak %.3f  %4.0f ms  brightness %.3f  %+.1f dB to chip\n", id, (double)p,
               1000.0 * (double)len / RATE, bright[id], db);
        CHECK(clean_numbers(b, 2 * n) && !memcmp(b, again, sizeof(float) * 2 * n));
        CHECK_MSG(p > 0.05f && p < 0.7f, "drum %d peak %f", id, (double)p);
        CHECK_MSG(len > RATE / 50 && len < 3u * RATE / 2u, "drum %d length %zu", id, len);
        CHECK_MSG(energy(b, 0, n) > 6.3 * energy(soft, 0, n) && buf_peak(soft, 2 * n) > 0.01f,
                  "drum %d ghost", id);
        CHECK_MSG(fabs(db) < 1.5, "drum %d is %.1f dB from the chip kit", id, db);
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
    CHECK(bright[SC_BAND_DV_HH_CLOSED] > 1.5 && bright[SC_BAND_DV_HH_OPEN] > 1.5);
    CHECK(bright[SC_BAND_DV_HH_CLOSED] > 1.5 * bright[SC_BAND_DV_SNARE]);
    CHECK(bright[SC_BAND_DV_RIDE] > 1.3 && bright[SC_BAND_DV_CRASH] > 1.3);

    /* Unknown ids share one quiet hat. */
    float *u = note(&s, RATE, 512, SC_BAND_DV_ALL, vel, RATE, 3 * RATE);
    float *v = note(&s, RATE, 512, 127, vel, RATE, 3 * RATE);
    CHECK(!memcmp(u, v, sizeof(float) * 6 * RATE));
    CHECK(buf_peak(u, 6 * RATE) > 0.02f && buf_peak(u, 6 * RATE) < 0.75f * closed_peak);
    free(u);
    free(v);

    /* Note off closes the open hat and nothing else. */
    for (int k = 0; k < 2; ++k) {
        const uint8_t id = k ? SC_BAND_DV_HH_OPEN : SC_BAND_DV_SNARE;
        float *full = note(&s, RATE, 480, id, vel, RATE, 3 * RATE);
        float *cut = note(&s, RATE, 480, id, vel, 2400, 3 * RATE);
        CHECK(!memcmp(full, cut, sizeof(float) * 2 * 2400));
        if (k)
            CHECK(buf_peak(cut + 2 * (2400 + 960), 2 * RATE) == 0.0f); /* gone in 20 ms */
        else
            CHECK(!memcmp(full, cut, sizeof(float) * 6 * RATE));
        free(full);
        free(cut);
    }

    /* Macro corners at every rate. */
    static const uint32_t rates[3] = { 48000u, 44100u, 32000u };
    for (int r = 0; r < 3; ++r)
        for (int m = 0; m < (r == 0 ? 16 : 8); ++m) /* Space only at the first rate */
            for (uint8_t id = 0; id < SC_BAND_DV_COUNT; ++id) {
                sc_song c = s;
                for (int k = 0; k < SC_MACROS; ++k)
                    c.seats[0].patch.macros[k] = (m >> k) & 1 ? 1.0f : 0.0f;
                const size_t n = 4u * rates[r];
                float *b = note(&c, rates[r], 512, id, 65535, 480, n);
                float p = buf_peak(b, 2 * n);
                CHECK_MSG(clean_numbers(b, 2 * n) && p > 0.05f && p < 0.94f,
                          "drum %d corner %d rate %u peak %f", id, m, rates[r], (double)p);
                CHECK(length_of(b, n) < n);
                free(b);
            }
}

/* A voice taken while sounding hands over without a jump, and after the short fade the new
 * note is exactly the note on its own: what loops rely on. */
static void test_takeover(void)
{
    for (uint8_t role = 0; role < SC_SEAT_DRUMS; ++role) {
        sc_song s;
        role_song(&s, SC_ENGINE_FM, role, SC_CHAR_CLEAN);
        s.seats[0].voice_cap = 1;
        const uint8_t first = k_pitch[role], next = (uint8_t)(first + 7);
        test_engine t = te_make(RATE, 512u);
        te_post_song(&t, &s);
        free(te_render(&t, 600, 300));
        te_post_note(&t, SC_CMD_NOTE_ON, 0, next, VEL);
        float *alone = te_render(&t, 4800, 512);
        te_free(&t);
        t = te_make(RATE, 512u);
        te_post_song(&t, &s);
        te_post_note(&t, SC_CMD_NOTE_ON, 0, first, VEL);
        float *a = te_render(&t, 9000, 500);
        te_post_note(&t, SC_CMD_NOTE_ON, 0, next, VEL);
        float *b = te_render(&t, 4800, 512);
        sc_stats st;
        sc_engine_stats(t.e, &st);
        CHECK(st.voices_active == 1 && st.voices_stolen == 1);
        CHECK_MSG(fabsf(b[0] - a[2 * 8999]) < 0.05f, "%s hand-over step %f", k_role[role],
                  (double)fabsf(b[0] - a[2 * 8999]));
        CHECK(!memcmp(b + 2 * 120, alone + 2 * 120, sizeof(float) * 2 * (4800 - 120)));
        te_free(&t);
        free(alone);
        free(a);
        free(b);
    }
}

/* Every style with the FM band: pass 2 equals pass 3, a second engine at another block size
 * agrees, nothing is dropped, and the mix stays under the ceiling. */
static void test_styles(void)
{
    float loudest = 0.0f;
    FOR_PLAYED_STYLES(style, 0) {
        sc_song s;
        sc_song_demo(&s);
        sc_song_apply_style(&s, style, 0, 1, false);
        s.seats[SC_SEAT_ARP].enabled = 0;
        sc_song_set_engine(&s, SC_ENGINE_FM);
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

/* Swapping engines while playing: taken at a bar line, voices of both sound side by side,
 * and the level does not jump. */
static void test_swap_playing(void)
{
    sc_song chip, fm;
    sc_song_demo(&chip);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        chip.seats[i].level /= SC_OUTPUT_GAIN; /* clear of the limiter: levels are compared */
    fm = chip;
    sc_song_set_engine(&fm, SC_ENGINE_FM);
    const size_t L = (size_t)sc_song_loop_frames(&chip, RATE);
    test_engine t = te_make(RATE, 512u);
    te_post_song(&t, &chip);
    te_post(&t, SC_CMD_PLAY);
    float *before = te_render(&t, L + L / 8, 512);
    te_post_song(&t, &fm);
    float *after = te_render(&t, 2 * L, 512);
    sc_stats st;
    sc_engine_stats(t.e, &st);
    CHECK(st.song_serial == 2);
    CHECK(clean_numbers(after, 4 * L) && buf_peak(after, 4 * L) < 0.95f);
    double db = 10.0 * log10(energy(after, L, 2 * L) / energy(before, 0, L));
    printf("demo, chip to FM while playing: %+.2f dB\n", db);
    CHECK(fabs(db) < 1.0);
    free(before);
    free(after);
    te_free(&t);
}

/* RMS of one loop with only this role playing, 0 if the style leaves it out. `held`: its part is a drone
 * or a bass of tied notes, one stroke for bars on end. */
static double role_rms(uint8_t engine, uint8_t role, int style, bool *held)
{
    sc_song s;
    sc_song_demo(&s);
    if (style >= 0)
        sc_song_apply_style(&s, style, 0, 1, false);
    sc_song_set_engine(&s, engine);
    const int seat = sc_song_find_seat(&s, role);
    if (seat < 0)
        return 0.0;
    const int part = s.seats[seat].feel.pattern - 1;
    *held = part >= 0 && ((role == SC_SEAT_SECTION && part > 0) || (role == SC_SEAT_BASS && only_tied(part)));
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s.seats[i].muted = i != seat;
    test_engine t = te_make(RATE, 512u);
    te_post_song(&t, &s);
    te_post(&t, SC_CMD_PLAY);
    const size_t L = (size_t)sc_song_loop_frames(&s, RATE);
    float *b = te_render(&t, 2 * L, 512);
    double r = sqrt(energy(b, L, 2 * L) / (double)L);
    free(b);
    te_free(&t);
    return r;
}

/* Swapping engines must not jump in volume: each role averages within 1 dB of the chip
 * engine over all styles, so the band's level table serves both. The plain FM voices die away and the
 * chip's do not, so a part held for bars on end is further off and is judged by itself. */
static void test_levels(void)
{
    for (uint8_t role = 0; role < SC_SEAT_ROLE_COUNT; ++role) {
        double sum = 0.0, worst = 0.0, worst_held = 0.0;
        int n = 0;
        if (role == SC_SEAT_LEAD) { /* no patterns: held notes, as in a played melody */
            for (uint8_t pitch = 60; pitch <= 84; pitch += 6, ++n) {
                sc_song s, c;
                role_song(&s, SC_ENGINE_FM, role, SC_CHAR_NATIVE);
                role_song(&c, SC_ENGINE_CHIP, role, SC_CHAR_NATIVE);
                float *a = note(&s, RATE, 512, pitch, VEL, RATE / 2, RATE);
                float *b = note(&c, RATE, 512, pitch, VEL, RATE / 2, RATE);
                double db = 10.0 * log10(energy(a, 0, RATE) / energy(b, 0, RATE));
                sum += db;
                if (fabs(db) > fabs(worst)) worst = db;
                free(a);
                free(b);
            }
        } else {
            for (int style = role == SC_SEAT_ARP ? -1 : 0;
                 style < (role == SC_SEAT_ARP ? 0 : sc_style_count()); ++style) {
                bool held = false;
                double a = role_rms(SC_ENGINE_FM, role, style, &held);
                double b = role_rms(SC_ENGINE_CHIP, role, style, &held);
                if (a <= 0.0 || b <= 0.0)
                    continue;
                double db = 20.0 * log10(a / b);
                if (held) {
                    if (fabs(db) > fabs(worst_held)) worst_held = db;
                    continue;
                }
                sum += db;
                if (fabs(db) > fabs(worst)) worst = db;
                ++n;
            }
        }
        CHECK(n > 0);
        printf("%-7s %+.2f dB to chip on average, at most %+.2f (%d cases)\n", k_role[role],
               sum / n, worst, n);
        if (worst_held != 0.0)
            printf("        held for bars: at most %+.2f\n", worst_held);
        CHECK_MSG(fabs(sum / n) < 1.0 && fabs(worst) < 3.0 && fabs(worst_held) < 7.0, "%s level", k_role[role]);
    }
}

/* Native character: takes out DC, dulls the top a little, and falls silent. */
static void test_character(void)
{
    union { double align; uint8_t bytes[SC_CHAR_STATE_MAX]; } cs;
    static float b[2][RATE];
    for (int k = 0; k < 2; ++k) {
        const double hz = k ? 15000.0 : 500.0;
        sc_fm_character.init(cs.bytes, RATE);
        for (size_t i = 0; i < RATE; ++i)
            b[k][i] = i < RATE / 2 ? (float)(0.3 * sin(6.283185307179586 * hz * (double)i / RATE)) +
                                     0.2f : 0.0f;
        sc_fm_character.process(cs.bytes, b[k], RATE);
    }
    double e[2] = { 0.0, 0.0 }, mean = 0.0;
    for (size_t i = RATE / 4; i < RATE / 2; ++i) {
        mean += b[0][i];
        e[0] += (double)b[0][i] * b[0][i];
        e[1] += (double)b[1][i] * b[1][i];
    }
    CHECK(fabs(mean / (RATE / 4)) < 1e-3);
    double low = 10.0 * log10(e[0] / (RATE / 4) / 0.045), high = 10.0 * log10(e[1] / e[0]);
    printf("character: %.2f dB at 500 Hz, %.2f dB more at 15 kHz\n", low, high);
    CHECK(fabs(low) < 0.2 && high < -1.0 && high > -8.0);
    CHECK(fabsf(b[0][RATE - 1]) < 1e-6f);
}

int main(void)
{
    test_api();
    test_voice();
    test_roles();
    test_macros();
    test_macro_update();
    test_drums();
    test_takeover();
    test_styles();
    test_swap_playing();
    test_levels();
    test_character();
    return test_finish("test_fm");
}
