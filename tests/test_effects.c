/* Effect sounds: every engine has its eight, each a one-shot that ends by itself, starts from the same
 * state and does not depend on the block size; the timed ones last exactly as long as they are told; and the
 * prints of them. */
#include "test_util.h"
#include "sc_internal.h"
#include "sc_fx.h"

#define CAP (4u * 48000u + 4800u)
static float g_a[CAP], g_b[CAP];
static const float k_neutral[SC_MACROS] = { 0.3f, 0.25f, 0.0f, 0.0f };

typedef union state { double d; void *p; uint8_t b[SC_VOICE_STATE_MAX]; } state;

/* One note. span 0: none told. Over another sound if `taken`. Returns frames until the voice said it was over. */
static size_t note(uint8_t engine, uint8_t id, uint8_t pitch, uint32_t rate, uint32_t span, bool taken, bool let_go,
                   uint32_t block, float *out, size_t n)
{
    const sc_engine_api *api = sc_engine_api_get(engine);
    state z;
    size_t over = 0;
    memset(&z, 0, sizeof z);
    memset(out, 0, n * sizeof *out);
    api->voice_init(z.b, rate);
    if (taken) {
        api->note_on(z.b, SC_SEAT_LEAD, 50, 60000, k_neutral);
        api->render(z.b, g_b, 3001);
    }
    api->note_on(z.b, id, pitch, 52000, k_neutral);
    if (span)
        api->set_span(z.b, span);
    for (size_t at = 0; at < n;) {
        const uint32_t k = n - at < block ? (uint32_t)(n - at) : block;
        if (let_go && at > rate / 50u)
            api->note_off(z.b);
        const bool on = api->render(z.b, out + at, k);
        at += k;
        if (on)
            over = at;
    }
    return over;
}

_Static_assert(SC_VOICE_FX == 128 && SC_FX_FALL == 133 && SC_FX_DROP == 143 && SC_FX_RUMBLE == 145 && SC_FX_BOOM == 147 && SC_FX_GROWL == 149 && SC_FX_THUD == 151 && SC_VOICE_FX_END == 152, "never renumbered");

static void check_table(void)
{
    static const char *const own[SC_ENGINE_COUNT] = { [SC_ENGINE_CHIP] = "SPARKLE RATTLE", [SC_ENGINE_FM] = "CLANG DIVE",
        [SC_ENGINE_SID] = "TEAR RING", [SC_ENGINE_QUAD] = "STUTTER CRUNCH", [SC_ENGINE_WAVE] = "WHOOSH DROP",
        [SC_ENGINE_SAMPLER] = "BRAKE RUMBLE", [SC_ENGINE_DISC] = "SHATTER BOOM",
        [SC_ENGINE_OPL] = "LASER GROWL", [SC_ENGINE_CART] = "WARP THUD" };
    for (uint8_t e = 0; e < SC_ENGINE_COUNT; ++e) {
        char all[120] = "", want[120];
        int n = 0;
        for (int id = 0; id < 256; ++id) {
            const char *name = sc_fx_name(e, (uint8_t)id);
            if (!name)
                continue;
            CHECK(SC_VOICE_IS_FX(id) && sc__fx_of(e, n) == id);
            snprintf(all + strlen(all), sizeof all - strlen(all), "%s%s", n++ ? " " : "", name);
        }
        snprintf(want, sizeof want, "ZAP CHIRP TICK BURST RISER FALL %s", own[e]);
        CHECK_MSG(n == SC_FX_PER_ENGINE && !strcmp(all, want), "engine %u has %s", e, all);
        CHECK(sc__fx_of(e, SC_FX_PER_ENGINE) == 0);
        /* No seat gets one: they have no name and no family there, and a song that has the number all the
         * same plays the role's own voice. */
        for (int id = SC_VOICE_FX; id < SC_VOICE_FX + 32; ++id)
            for (uint8_t role = 0; role < SC_SEAT_ROLE_COUNT; ++role) {
                sc_seat s;
                sc_seat_default(&s, role);
                s.patch.engine = e;
                CHECK(!sc_seat_set_voice(&s, (uint8_t)id) && s.patch.voice == 0);
                s.patch.voice = (uint8_t)id;
                CHECK(sc_seat_voice(&s) == role);
                CHECK(sc_voice_name(e, (uint8_t)id) == NULL && sc_voice_family_of((uint8_t)id) == -1);
            }
    }
    CHECK(sc_fx_name(SC_ENGINE_COUNT, SC_FX_ZAP) == NULL);
    for (uint8_t key = 0; key < 12; ++key) { /* the root of the key, from the lowest note of each up */
        CHECK(sc__fx_pitch(SC_FX_ZAP, key) == 60 + key && sc__fx_pitch(SC_FX_CHIRP, key) == 72 + key);
        CHECK(sc__fx_pitch(SC_FX_RISER, key) == 48 + key && sc__fx_pitch(SC_FX_DROP, key) % 12 == key);
        CHECK(sc__fx_pitch(SC_FX_DROP, key) >= 28 && sc__fx_pitch(SC_FX_DIVE, key) < 40);
        CHECK(sc__fx_pitch(SC_FX_TICK, key) == 60 && sc__fx_pitch(SC_FX_BURST, key) == 33 && sc__fx_pitch(SC_FX_RATTLE, key) == 72);
    }
}

static void check_voice(uint8_t e, uint8_t id, uint32_t rate)
{
    const char *name = sc_fx_name(e, id);
    const bool timed = SC_FX_TIMED(id);
    const uint32_t span = timed ? rate * 4u / 3u + 17u : 0u; /* no whole number of ticks */
    const size_t n = 2u * rate;
    static const uint32_t blocks[] = { 1, 64, 333 };
    for (uint8_t key = 0; key < 12; key = (uint8_t)(key + 11)) {
        const uint8_t pitch = sc__fx_pitch(id, key);
        note(e, id, pitch, rate, span, false, false, 512, g_a, n);
        CHECK(buf_finite(g_a, n));
        const float peak = buf_peak(g_a, n);
        CHECK_MSG(peak > 0.1f && peak < 1.3f, "%s on %u peaks at %f", name, e, (double)peak);
        size_t last = n;
        while (last > 0 && g_a[last - 1] == 0.0f)
            --last;
        CHECK_MSG(last < (timed ? span : rate * 9u / 5u), "%s on %u goes on to %zu", name, e, last);
        for (size_t b = 0; b < sizeof blocks / sizeof *blocks; ++b) {
            note(e, id, pitch, rate, span, false, false, blocks[b], g_b, n);
            CHECK_MSG(!memcmp(g_a, g_b, n * sizeof *g_a), "%s on %u in blocks of %u", name, e, blocks[b]);
        }
        const size_t over = note(e, id, pitch, rate, span, false, true, 64, g_b, n);
        CHECK_MSG(!memcmp(g_a, g_b, n * sizeof *g_a), "%s on %u answers to note off", name, e);
        CHECK_MSG(over < n && over + 64u >= last, "%s on %u: over at %zu, silent at %zu", name, e, over, last);
        static float taken[CAP]; /* the old sound fades for 2 ms, and nothing else is left of it */
        note(e, id, pitch, rate, span, true, false, 64, taken, n);
        const size_t fade = rate / 400u;
        CHECK_MSG(!memcmp(g_a + fade, taken + fade, (n - fade) * sizeof *g_a), "%s on %u on a taken voice", name, e);
    }
}

static double power(const float *x, size_t n)
{
    double p = 0.0;
    for (size_t i = 0; i < n; ++i)
        p += (double)x[i] * x[i];
    return p / (double)n;
}

/* Exactly a bar: silence from its end on, and a riser is as loud as it gets when it gets there. */
static void check_span(uint8_t e, double bpm, uint32_t rate)
{
    const uint32_t bar = (uint32_t)(240.0 * rate / bpm + 0.5), w = rate / 20u;
    const uint8_t pitch = sc__fx_pitch(SC_FX_RISER, 2);
    for (uint8_t id = SC_FX_RISER; id <= SC_FX_FALL; ++id) {
        const size_t n = bar + 4000u;
        note(e, id, pitch, rate, bar, false, false, 256, g_a, n);
        size_t last = n;
        while (last > 0 && g_a[last - 1] == 0.0f)
            --last;
        CHECK_MSG(last <= bar && last + rate / 250u > bar, "%s on %u at %.0f: %zu of %u", sc_fx_name(e, id), e, bpm, last, bar);
        CHECK(fabsf(g_a[last - 1]) < 0.01f);
        double most = 0.0;
        for (size_t at = 0; at + w <= bar; at += w / 8u)
            most = fmax(most, power(g_a + at, w));
        const double begin = 10.0 * log10(power(g_a, w) / most), end = 10.0 * log10(power(g_a + bar - w - rate / 200u, w) / most);
        const double middle = 10.0 * log10(power(g_a + bar / 2u, w) / most);
        if (id == SC_FX_RISER)
            CHECK_MSG(end > -4.0 && middle < -8.0 && begin < -10.0, "riser on %u at %.0f: %.1f %.1f %.1f dB", e, bpm, begin, middle, end);
        else
            CHECK_MSG(begin > -6.0 && end < -8.0, "fall on %u at %.0f: %.1f %.1f %.1f dB", e, bpm, begin, middle, end);
    }
    /* not told how long: two seconds */
    note(e, SC_FX_RISER, pitch, rate, 0, false, false, 256, g_a, 3u * rate);
    note(e, SC_FX_RISER, pitch, rate, 2u * rate, false, false, 256, g_b, 3u * rate);
    CHECK(!memcmp(g_a, g_b, 3u * rate * sizeof *g_a));
}

static double tone_power(const float *x, size_t n, double hz, double rate)
{
    double re = 0.0, im = 0.0;
    for (size_t i = 0; i < n; ++i) {
        const double w = 0.5 - 0.5 * cos(6.283185307179586 * (double)i / (double)n), a = 6.283185307179586 * hz * (double)i / rate;
        re += w * x[i] * cos(a);
        im += w * x[i] * sin(a);
    }
    return re * re + im * im;
}

static double midi_hz(double m) { return 440.0 * pow(2.0, (m - 69.0) / 12.0); }

/* Where the glide is over the note is the root of the key. */
static void check_tuning(uint8_t e, uint8_t id, double from_s, double to_s)
{
    for (uint8_t key = 1; key < 12; key = (uint8_t)(key + 6)) {
        const uint8_t pitch = sc__fx_pitch(id, key);
        const size_t from = (size_t)(from_s * 48000.0), n = (size_t)((to_s - from_s) * 48000.0);
        note(e, id, pitch, 48000u, 0, false, false, 512, g_a, 96000u);
        const double heard = power(g_a + from, n);
        CHECK_MSG(heard > 1e-6 && heard < 1e6, "%s on %u in key %u: nothing to tune in the window", sc_fx_name(e, id), e, key);
        double best = 0.0, at = -1000.0;
        for (int c = -150; c <= 150; c += 2) {
            const double p = tone_power(g_a + from, n, midi_hz(pitch + c * 0.01), 48000.0);
            if (p > best) {
                best = p;
                at = c;
            }
        }
        CHECK_MSG(at >= -10.0 && at <= 10.0, "%s on %u in key %u is off by %.0f cents", sc_fx_name(e, id), e, key, at);
    }
}

/* ---- Prints */

typedef struct sheet { float *x; size_t n, cap; } sheet;
static bool take_in(void *user, const float *x, uint32_t n)
{
    sheet *s = user;
    CHECK(s->n + n <= s->cap);
    if (s->n + n > s->cap)
        return false;
    memcpy(s->x + 2 * s->n, x, 2u * n * sizeof *x);
    s->n += n;
    return true;
}

static sheet print_of(const sc_song *song, uint8_t kind, uint32_t rate, sc_shots_plan *q)
{
    sheet s = { NULL, 0, 0 };
    CHECK(sc_shots_plan_make(song, kind, rate, q));
    s.cap = (size_t)q->frames;
    s.x = malloc((s.cap + 1u) * 2u * sizeof(float));
    test_engine t = te_make(rate, 512);
    CHECK(sc_shots_render(t.e, song, kind, take_in, &s) == q->frames && s.n == q->frames);
    te_free(&t);
    return s;
}

static void plain_song(sc_song *s, uint8_t engine)
{
    sc_song_demo(s);
    sc_song_set_engine(s, engine);
    s->width = s->tape = s->vinyl = 0;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        s->seats[i].echo = s->seats[i].room = s->seats[i].tone = 0;
        s->seats[i].patch.ensemble = 0;
    }
    sc_song_compile(s);
}

static void check_prints(uint8_t e)
{
    static sc_song s;
    sc_shots_plan q, p;
    plain_song(&s, e);
    s.tempo_bpm = 174.0f;
    sheet a = print_of(&s, SC_SHOTS_EFFECTS, 44100u, &q), again = print_of(&s, SC_SHOTS_EFFECTS, 44100u, &q);
    CHECK(q.slices == 8 && q.hits == 6 && q.hit_frames == 88200 && q.slice_frames == 88200 && q.files == 1);
    CHECK(!memcmp(a.x, again.x, 2u * a.n * sizeof(float)));
    float loud = 0.0f;
    for (uint32_t k = 0; k < 8; ++k) {
        const float *x = a.x + 2u * k * q.slice_frames;
        const float m = buf_peak(x, 2u * (size_t)q.slice_frames);
        loud = fmaxf(loud, m);
        CHECK_MSG(k < 6 ? m > 0.29f : m == 0.0f, "slice %u on %u peaks at %.3f", k, e, (double)m); /* within 6 dB */
        CHECK(buf_peak(x + 2u * 80000u, 2u * 8200u) < 0.0002f);
        double sum = 0.0;
        for (size_t i = 0; i < q.slice_frames; ++i)
            sum += x[2 * i];
        CHECK_MSG(fabs(sum / (double)q.slice_frames) < 0.001, "slice %u on %u: offset %g", k, e, sum / (double)q.slice_frames);
    }
    CHECK(fabsf(loud - 0.6f) < 0.002f);
    /* the lead's own sound, macros and voice limit have no say */
    static sc_song other;
    other = s;
    const int lead = sc_song_find_seat(&other, SC_SEAT_LEAD);
    (void)sc_seat_set_voice(&other.seats[lead], SC_VOICE_SQUARE);
    other.seats[lead].voice_cap = 1;
    other.seats[lead].muted = 1;
    for (int m = 0; m < SC_MACROS; ++m)
        other.seats[lead].patch.macros[m] = 0.9f;
    free(again.x);
    again = print_of(&other, SC_SHOTS_EFFECTS, 44100u, &q);
    CHECK(!memcmp(a.x, again.x, 2u * a.n * sizeof(float)));
    free(again.x);

    sheet b = print_of(&s, SC_SHOTS_TIMED, 44100u, &q);
    CHECK(q.slices == 4 && q.hits == 2 && q.hit_frames == q.slice_frames && q.hit_frames == (uint64_t)sc__tick_frames(&s, 44100u, SC_TICKS_PER_BAR));
    for (uint32_t k = 0; k < 4; ++k)
        CHECK((buf_peak(b.x + 2u * k * q.slice_frames, 2u * (size_t)q.slice_frames) > 0.29f) == (k < 2));

    /* one by itself: its slice of the set, but for the gain, which is its own */
    int slices = 0;
    for (int id = SC_VOICE_FX; id < SC_VOICE_FX + 32; ++id) {
        const bool given = SC_VOICE_IS_FX(id), has = given && sc_fx_name(e, (uint8_t)id);
        CHECK(sc_shots_plan_make(&s, (uint8_t)id, 44100u, &p) == given);
        if (!has) {
            CHECK(!given || (p.slices == 0 && p.frames == 0));
            continue;
        }
        sheet one = print_of(&s, (uint8_t)id, 44100u, &p);
        const bool timed = SC_FX_TIMED(id);
        const int k = timed ? id - SC_FX_RISER : slices++;
        const float *x = (timed ? b.x : a.x) + 2u * (size_t)k * p.slice_frames;
        CHECK(p.slices == 1 && p.hits == 1 && one.n == p.slice_frames);
        const float peak = buf_peak(one.x, 2u * one.n); /* a riser may peak in the last 10 ms, which fade */
        CHECK_MSG(peak < 0.602f && peak > (id == SC_FX_RISER ? 0.54f : 0.598f), "%s on %u peaks at %.3f", sc_fx_name(e, (uint8_t)id), e, (double)peak);
        double both = 0.0, own = 0.0;
        for (size_t i = 0; i < 2u * one.n; ++i) {
            both += (double)one.x[i] * x[i];
            own += (double)x[i] * x[i];
        }
        const float by = (float)(both / own);
        float worst = 0.0f;
        for (size_t i = 0; i < 2u * one.n; ++i)
            worst = fmaxf(worst, fabsf(one.x[i] - by * x[i]));
        CHECK_MSG(worst < 0.004f, "%s on %u alone is not the one of the set: %f", sc_fx_name(e, (uint8_t)id), e, (double)worst);
        free(one.x);
    }
    CHECK(slices == 6);

    /* what is on is printed, and there is room for its tail */
    static sc_song wet;
    wet = s;
    wet.seats[lead].echo = 60;
    sheet c = print_of(&wet, SC_FX_ZAP, 44100u, &p);
    CHECK(p.hit_frames == 88200 && p.slice_frames > p.hit_frames);
    CHECK(buf_peak(c.x + 2u * 30000u, 2u * (c.n - 30000u)) > 0.01f); /* the zap itself is long over */
    free(c.x);
    free(a.x);
    free(b.x);
}

/* The sparkle has the notes of the first chord and no others. */
static void check_sparkle(void)
{
    static const uint8_t triad[2][4] = { { 0, 4, 7, 12 }, { 0, 3, 7, 12 } };
    static sc_song s;
    sc_shots_plan q;
    for (int minor = 0; minor < 3; ++minor) { /* the last round: no chords, the tonic of the key */
        plain_song(&s, SC_ENGINE_CHIP);
        s.key_root = 3;
        s.key_mode = minor ? SC_MODE_MINOR : SC_MODE_MAJOR;
        sc_slot slot;
        memset(&slot, 0, sizeof slot);
        slot.triad_explicit = 1;
        slot.triad = minor ? SC_TRIAD_MIN : SC_TRIAD_MAJ;
        sc_slot_pack(s.chords[0].h, &slot);
        if (minor == 2)
            s.chord_count = 0;
        sc_song_compile(&s);
        sheet a = print_of(&s, SC_FX_SPARKLE, 48000u, &q);
        static float mono[2400];
        for (int k = 0; k < 12; ++k) {
            const float *x = a.x + 2u * (size_t)(k * 1600);
            for (int i = 0; i < 1600; ++i)
                mono[i] = x[2 * i];
            const int want = 75 + triad[minor > 0][k % 4];
            double best = 0.0;
            int at = 0;
            for (int m = 70; m <= 92; ++m) {
                const double p = tone_power(mono, 1600, midi_hz(m), 48000.0);
                if (p > best) {
                    best = p;
                    at = m;
                }
            }
            CHECK_MSG(at == want, "blip %d is %d, not %d", k, at, want);
        }
        if (minor < 2) { /* another second chord changes nothing */
            s.chord_count = 2;
            s.chords[1] = s.chords[0];
            s.chords[1].length_16ths = 16;
            slot.degree = 4;
            sc_slot_pack(s.chords[1].h, &slot);
            sc_song_compile(&s);
            sheet b = print_of(&s, SC_FX_SPARKLE, 48000u, &q);
            CHECK(a.n == b.n && !memcmp(a.x, b.x, 2u * a.n * sizeof(float)));
            free(b.x);
        }
        free(a.x);
    }
}

int main(void)
{
    static const uint32_t rate[3] = { 48000u, 44100u, 32000u };
    check_table();
    for (uint8_t e = 0; e < SC_ENGINE_COUNT; ++e) {
        for (int k = 0; k < SC_FX_PER_ENGINE; ++k)
            for (int r = 0; r < 3; ++r)
                check_voice(e, sc__fx_of(e, k), rate[r]);
        check_span(e, 60.0, 44100u);
        check_span(e, 90.0, 48000u);
        check_span(e, 174.0, 32000u);
        check_tuning(e, SC_FX_ZAP, 0.14, 0.20);
        check_tuning(e, SC_FX_CHIRP, 0.11, 0.16);
        check_prints(e);
    }
    check_tuning(SC_ENGINE_FM, SC_FX_DIVE, 0.72, 0.88);
    check_tuning(SC_ENGINE_WAVE, SC_FX_DROP, 0.9, 1.3);
    check_tuning(SC_ENGINE_QUAD, SC_FX_CRUNCH, 0.0, 0.1);
    check_tuning(SC_ENGINE_SID, SC_FX_TEAR, 0.3, 0.48);
    check_sparkle();
    return test_finish("test_effects");
}
