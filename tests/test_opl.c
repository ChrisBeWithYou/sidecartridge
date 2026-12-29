/* The two-operator engine: its waves are what they are called, it plays in tune, every sound starts clean,
 * stands upright and ends in time, and it is as loud as the other engines. */
#include "test_util.h"
#include "sc_internal.h"

/* The engine once more, for its insides. */
#define sc_opl_engine    own_engine
#define sc_opl_character own_character
#include "sc_opl.c"
#undef sc_opl_engine
#undef sc_opl_character

#define RATE 48000u

typedef union state { double d; void *p; uint8_t bytes[SC_VOICE_STATE_MAX]; } state;

static const char *const k_role[SC_SEAT_ROLE_COUNT] = { "chords", "bass", "arp", "lead", "section", "drums" };
static const float k_home[SC_MACROS] = { 0.3f, 0.25f, 0.0f, 0.0f };

/* Every id this engine names, role voices first. */
static int voice_ids(uint8_t *out)
{
    int n = 0;
    for (int i = 0; i < SC_SEAT_DRUMS + SC_VOICE_BANK_COUNT; ++i) {
        const uint8_t id = (uint8_t)(i < SC_SEAT_DRUMS ? i : SC_VOICE_AT(i - SC_SEAT_DRUMS));
        if (i < SC_SEAT_DRUMS || sc_voice_name(SC_ENGINE_OPL, id))
            out[n++] = id;
    }
    return n;
}

/* The generated tables against what they stand for. */
static void test_waves(void)
{
    for (int kind = 0; kind < 8; ++kind) {
        double sum = 0.0;
        for (uint32_t i = 0; i < 1024u; ++i) {
            const double x = 6.283185307179586 * (i + 0.5) / 1024.0, s = sin(x), t = i < 512u ? sin(2.0 * x) : 0.0;
            const double fall = pow(2.0, -(double)(i < 512u ? i : 1023u - i) / 32.0);
            const double want[8] = { s, i < 512u ? s : 0.0, fabs(s), (i & 256u) ? 0.0 : fabs(s), t, fabs(t),
                                     i < 512u ? 1.0 : -1.0, i < 512u ? fall : -fall };
            const double got = play(k_opl_wave[kind], i, 0) / 4084.0;
            CHECK_MSG(fabs(got - want[kind]) < 0.004, "wave %d at %u: %.4f for %.4f", kind, i, got, want[kind]);
            sum += got;
        }
        CHECK(fabs(sum / 1024.0 - (double)k_opl_lean[kind]) < 0.002);
        CHECK(play(k_opl_wave[kind], 100u, (int32_t)SHUT) == 0);
        for (int32_t level = 0; level < 2048; level += 64) /* 256 is half of it */
            CHECK(abs(2 * play(k_opl_wave[kind], 100u, level + 256) - play(k_opl_wave[kind], 100u, level)) <= 3);
    }
    for (float x = 1.0f; x > 0.0001f; x *= 0.93f)
        CHECK(fabs((double)below(x) + 256.0 * log2((double)x)) < 0.02);
    CHECK(below(0.0f) == SHUT && below(-1.0f) == SHUT && below(1.0f) == 0.0f);
}

/* A sine that nothing bends runs at the pitch asked for: counted in cycles over a second. */
static void test_tuning(void)
{
    static float x[RATE];
    for (int key = 36; key <= 96; key += 5) {
        state s;
        memset(x, 0, sizeof x);
        opl_voice_init(s.bytes, RATE);
        opl_note_on(s.bytes, SC_VOICE_SUB, (uint8_t)key, 50000u, k_home);
        (void)opl_render(s.bytes, x, RATE);
        double first = -1.0, last = 0.0;
        int n = -1;
        for (uint32_t i = RATE / 20u; i + 1u < RATE; ++i)
            if (x[i] < 0.0f && x[i + 1u] >= 0.0f) {
                last = i + (double)(-x[i] / (x[i + 1u] - x[i]));
                first = first < 0.0 ? last : first;
                ++n;
            }
        const double hz = n * (double)RATE / (last - first), cents = 1200.0 * log2(hz / (440.0 * pow(2.0, (key - 69) / 12.0)));
        CHECK_MSG(fabs(cents) < 1.0, "key %d is %.2f cents off", key, cents);
    }
    /* every patch stands on its note: what is heard is a whole number of times the note, or half of it */
    uint8_t ids[256];
    const int n = voice_ids(ids);
    for (int i = 0; i < n; ++i) {
        const opl_patch *p = patch_for(ids[i]);
        const uint8_t heard = carriers_of(p);
        CHECK(p->ref > 0 && heard);
        for (int k = 0; k < OPS; ++k) {
            const float twice = 2.0f * p->op[k].ratio;
            CHECK_MSG(!((heard >> k) & 1u) || (twice == floorf(twice) && fabsf(p->op[k].cents) <= 8.0f), "voice %d", ids[i]);
        }
    }
}

/* The same note after anything else, and in blocks of any size; nothing clips, nothing is silent and no
 * half wave leans to one side. */
static void test_starts(void)
{
    static const float moved[SC_MACROS] = { 0.7f, 0.1f, 0.8f, 0.5f };
    static float a[RATE], b[RATE];
    uint8_t ids[256];
    int n = voice_ids(ids);
    const int kits = n;
    for (int kit = 0; kit < SC_KIT_COUNT; ++kit)
        ids[n++] = (uint8_t)(SC_VOICE_KIT + kit);
    for (int i = 0; i < n; ++i) {
        const uint8_t key = i >= kits ? SC_BAND_DV_SNARE : 57;
        for (int m = 0; m < 2; ++m) {
            state v, w;
            memset(a, 0, sizeof a);
            memset(b, 0, sizeof b);
            opl_voice_init(v.bytes, RATE);
            opl_note_on(v.bytes, ids[i], key, 65535, m ? moved : k_home);
            (void)opl_render(v.bytes, a, RATE);
            opl_voice_init(w.bytes, RATE);
            opl_note_on(w.bytes, SC_SEAT_SECTION, 71, 65535, moved);
            (void)opl_render(w.bytes, b, 3001);
            memset(b, 0, sizeof b);
            ((opl_voice *)(void *)w.bytes)->last_out = 0.0f;
            opl_note_on(w.bytes, ids[i], key, 65535, m ? moved : k_home);
            for (uint32_t at = 0, len = 1; at < RATE; at += len, len = 1 + (len * 7u + 3u) % 500u)
                (void)opl_render(w.bytes, b + at, len < RATE - at ? len : RATE - at);
            CHECK_MSG(!memcmp(a, b, sizeof a), "voice %d does not start clean", ids[i]);
            float peak = 0.0f;
            double lean = 0.0, size = 0.0;
            for (uint32_t f = 0; f < RATE; ++f) {
                peak = fmaxf(peak, fabsf(a[f]));
                lean += (double)a[f];
                size += fabs((double)a[f]);
            }
            CHECK_MSG(peak > 0.02f && peak < 2.0f, "voice %d peaks at %.3f", ids[i], (double)peak);
            /* a wave bent at its own pitch leans whatever it is; one that is left alone must not */
            const opl_patch *p = ((opl_voice *)(void *)v.bytes)->p;
            const bool plain = i < kits && p->way[0] == PAIR_ADD && p->way[1] == PAIR_ADD;
            CHECK_MSG(!plain || fabs(lean) < 0.1 * size, "voice %d leans by %.2f", ids[i], lean / size);
        }
    }
}

/* Nothing outlasts the shortest loop, or the loop would not repeat. */
static void test_release(void)
{
    static const float longest[SC_MACROS] = { 0.3f, 0.0f, 0.0f, 1.0f };
    static float x[4 * RATE];
    uint8_t ids[256];
    const int n = voice_ids(ids);
    for (int i = 0; i < n; ++i) {
        state v;
        opl_voice_init(v.bytes, RATE);
        opl_note_on(v.bytes, ids[i], 60, 65535, longest);
        (void)opl_render(v.bytes, x, RATE / 4);
        opl_note_off(v.bytes);
        CHECK_MSG(!opl_render(v.bytes, x, 2 * RATE), "%s", sc_voice_name(SC_ENGINE_OPL, ids[i]));
    }
}

/* Hats and snares go through the chip's noise, and it is the same noise every time. */
static void test_rhythm(void)
{
    static float x[RATE / 4];
    for (uint8_t d = 0; d < SC_BAND_DV_COUNT; ++d) {
        state v;
        memset(x, 0, sizeof x);
        opl_voice_init(v.bytes, RATE);
        opl_note_on(v.bytes, SC_SEAT_DRUMS, d, 60000, k_home);
        (void)opl_render(v.bytes, x, RATE / 4);
        const opl_voice *o = (const opl_voice *)(const void *)v.bytes;
        const bool want = d == SC_BAND_DV_SNARE || d == SC_BAND_DV_HH_CLOSED || d == SC_BAND_DV_HH_OPEN ||
                          d == SC_BAND_DV_HH_PEDAL || d == SC_BAND_DV_RIDE || d == SC_BAND_DV_CRASH;
        CHECK_MSG((o->noise != 1u) == want, "drum %u", d);
    }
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
    double sum = 0.0;
    for (size_t i = 2 * L; i < 4 * L; ++i)
        sum += (double)b[i] * b[i];
    free(b);
    te_free(&t);
    return sqrt(sum / (double)L);
}

/* Swapping engines must not jump in volume: one level table serves all of them. */
static void test_levels(void)
{
    for (uint8_t role = 0; role < SC_SEAT_ROLE_COUNT; ++role) {
        double sum = 0.0, worst = 0.0;
        int n = 0;
        if (role == SC_SEAT_LEAD) /* no patterns */
            continue;
        const int from = role == SC_SEAT_ARP ? -1 : 0, to = role == SC_SEAT_ARP ? 0 : sc_style_count();
        for (int k = from; k < to; k += role == SC_SEAT_SECTION ? 3 : 7) {
            const double a = role_rms(SC_ENGINE_OPL, role, k), b = role_rms(SC_ENGINE_FM, role, k);
            if (a <= 0.0 || b <= 0.0)
                continue;
            const double db = 20.0 * log10(a / b);
            sum += db;
            if (fabs(db) > fabs(worst))
                worst = db;
            ++n;
        }
        CHECK(n > 0);
        printf("%-7s %+.2f dB to FM on average, at most %+.2f (%d cases)\n", k_role[role], sum / n, worst, n);
        CHECK_MSG(fabs(sum / n) < 1.0 && fabs(worst) < 3.0, "%s level", k_role[role]);
    }
}

int main(void)
{
    CHECK(!strcmp(sc_engine_label(SC_ENGINE_OPL), "2-OP FM") && sc_engine_has_hardware(SC_ENGINE_OPL));
    test_waves();
    test_tuning();
    test_starts();
    test_release();
    test_rhythm();
    test_levels();
    return test_finish("test_opl");
}
