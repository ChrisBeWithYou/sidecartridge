/* The 16-bit sampler: it unpacks and interpolates to the bit as the format says, every sound starts
 * clean, ends in time and stays in tune, and it is as loud as the other engines. */
#include "test_util.h"
#include "sc_internal.h"

/* The engine once more, for its insides. */
#define sc_sampler_engine    own_engine
#define sc_sampler_character own_character
#define sc__sampler_touch    own_touch
#include "sc_sampler.c"
#undef sc_sampler_engine
#undef sc_sampler_character
#undef sc__sampler_touch
#include "samples/sc_smp_check.h"

#define RATE 48000u
#define VEL  50000u

static const char *const k_role[SC_SEAT_ROLE_COUNT] = { "chords", "bass", "arp", "lead", "section", "drums" };
static const float k_home[SC_MACROS] = { 0.3f, 0.25f, 0.0f, 0.0f };

static uint64_t fnv(uint64_t h, int32_t s)
{
    h = (h ^ ((uint32_t)s & 255u)) * 0x100000001B3ull;
    return (h ^ (((uint32_t)s >> 8) & 255u)) * 0x100000001B3ull;
}

/* Every zone against the hashes the generator wrote. */
static void test_decoder(void)
{
    static float x[SC_SMP_CHECK_FRAMES];
    int bad = 0;
    for (int i = 0; i < SC_SMP_ZONE_COUNT; ++i) {
        const sc_smp_zone *z = &sc_smp_zones[i];
        smp_voice v;
        uint64_t whole = 0xCBF29CE484222325ull, played = whole;
        smp_voice_init(&v, RATE);
        v.r.z = z;
        for (uint32_t b = 0; b < z->blocks; ++b) {
            smp_unpack(&v.r);
            for (int k = 0; k < SC_SMP_BLOCK_SAMPLES; ++k)
                whole = fnv(whole, v.r.out[k]);
        }
        CHECK(z->loop_block == SC_SMP_NO_LOOP ? v.r.block == z->blocks : v.r.block == z->loop_block);
        smp_voice_init(&v, RATE);
        smp_open(&v.r, z);
        v.inc = SC_SMP_CHECK_STEP_Q16;
        v.amp = v.shelf = 1.0f;
        memset(x, 0, sizeof x);
        for (uint32_t at = 0; at < SC_SMP_CHECK_FRAMES; at += 61u)
            smp_run(&v, x + at, SC_SMP_CHECK_FRAMES - at < 61u ? SC_SMP_CHECK_FRAMES - at : 61u);
        for (int k = 0; k < SC_SMP_CHECK_FRAMES; ++k)
            played = fnv(played, (int32_t)(x[k] * 32768.0f));
        bad += whole != sc_smp_check_decoded[i] || played != sc_smp_check_render[i];
    }
    CHECK_MSG(bad == 0, "%d zones", bad);
    printf("%d zones, to the bit\n", SC_SMP_ZONE_COUNT);
}

/* A loop is the same on every pass. */
static void test_loops(void)
{
    int loops = 0;
    for (int i = 0; i < SC_SMP_ZONE_COUNT; ++i) {
        const sc_smp_zone *z = &sc_smp_zones[i];
        if (z->loop_block == SC_SMP_NO_LOOP)
            continue;
        smp_voice v;
        uint64_t h[3];
        smp_voice_init(&v, RATE);
        v.r.z = z;
        while (v.r.block < z->loop_block)
            smp_unpack(&v.r);
        for (int pass = 0; pass < 3; ++pass) {
            h[pass] = 0xCBF29CE484222325ull;
            for (uint32_t b = z->loop_block; b < z->blocks; ++b) {
                smp_unpack(&v.r);
                for (int k = 0; k < SC_SMP_BLOCK_SAMPLES; ++k)
                    h[pass] = fnv(h[pass], v.r.out[k]);
            }
        }
        CHECK_MSG(h[0] == h[1] && h[1] == h[2], "zone %d", i);
        ++loops;
    }
    CHECK(loops > 200);
}

typedef union { double align; void *p; uint8_t bytes[SC_VOICE_STATE_MAX]; } state;

/* Every sound: a clean start whatever the voice played before, any block size, and an end. */
static void check_sound(uint8_t id, uint8_t pitch, const float *macros, const char *name)
{
    enum { N = 4 * RATE, OFF = 12000 };
    static float a[N], b[N], waste[4096];
    state v, w;
    memset(a, 0, sizeof a);
    memset(b, 0, sizeof b);
    smp_voice_init(v.bytes, RATE);
    smp_voice_init(w.bytes, RATE);
    smp_note_on(w.bytes, SC_SEAT_LEAD, 40, VEL, macros);
    (void)smp_render(w.bytes, waste, 4096);
    smp_note_off(w.bytes);
    bool on = true;
    for (int i = 0; on && i < 200; ++i)
        on = smp_render(w.bytes, waste, 4096);
    CHECK(!on);
    smp_note_on(v.bytes, id, pitch, VEL, macros);
    smp_note_on(w.bytes, id, pitch, VEL, macros);
    (void)smp_render(v.bytes, a, OFF);
    for (uint32_t at = 0; at < OFF; at += 7u)
        (void)smp_render(w.bytes, b + at, OFF - at < 7u ? OFF - at : 7u);
    smp_note_off(v.bytes);
    smp_note_off(w.bytes);
    const bool more = smp_render(v.bytes, a + OFF, N - OFF);
    (void)smp_render(w.bytes, b + OFF, N - OFF);
    CHECK_MSG(!memcmp(a, b, sizeof a), "%s depends on the past or the block", name);
    CHECK_MSG(!more, "%s rings on", name);
    const float peak = buf_peak(a, N);
    CHECK_MSG(peak > 0.05f && peak < 1.9f, "%s peaks at %.3f", name, (double)peak);
}

static void test_sounds(void)
{
    static const float moved[SC_MACROS] = { 0.7f, 0.1f, 1.0f, 1.0f };
    int count = 0;
    for (uint8_t role = 0; role < SC_SEAT_DRUMS; ++role) {
        check_sound(role, 57, k_home, k_role[role]);
        check_sound(role, 57, moved, k_role[role]);
    }
    for (int i = 0; i < SC_VOICE_BANK_COUNT; ++i) {
        const uint8_t id = (uint8_t)SC_VOICE_AT(i);
        const char *name = sc_voice_name(SC_ENGINE_SAMPLER, id);
        CHECK((name != NULL) == (k_bank[i].ins != 0));
        if (!name)
            continue;
        check_sound(id, 57, k_home, name);
        check_sound(id, 57, moved, name);
        ++count;
    }
    CHECK(count == 49);
    static const uint8_t kits[] = { SC_SEAT_DRUMS, SC_VOICE_KIT + SC_KIT_TIGHT, SC_VOICE_KIT + SC_KIT_MACHINE,
                                    SC_VOICE_KIT + SC_KIT_BRUSH, SC_VOICE_KIT + SC_KIT_HAND, SC_VOICE_KIT + SC_KIT_REAL };
    for (size_t k = 0; k < sizeof kits; ++k)
        for (uint8_t d = 0; d < SC_BAND_DV_ALL; ++d) {
            char name[24];
            snprintf(name, sizeof name, "kit %u drum %u", kits[k], d);
            check_sound(kits[k], d, k_home, name);
            if (d < SC_BAND_DV_COUNT)
                CHECK_MSG(k_kit[kit_row(kits[k])][d].level > 0.0f, "%s is missing", name);
        }
    printf("%d instruments besides the roles', %d kits\n", count, (int)sizeof kits);
}

/* Every key of every instrument lands on a zone that is meant for it, at the pitch asked for. */
static void test_tuning(void)
{
    for (int i = 0; i < SC_SEAT_DRUMS + SC_VOICE_BANK_COUNT; ++i) {
        const uint8_t id = (uint8_t)(i < SC_SEAT_DRUMS ? i : SC_VOICE_AT(i - SC_SEAT_DRUMS));
        const smp_patch *p = patch_for(id);
        if (i >= SC_SEAT_DRUMS && !sc_voice_name(SC_ENGINE_SAMPLER, id))
            continue;
        for (int key = 0; key < 128; ++key) {
            const sc_smp_zone *z = zone_for(p, key);
            state s;
            smp_voice *v = (smp_voice *)(void *)s.bytes;
            smp_voice_init(v, RATE);
            smp_note_on(v, id, (uint8_t)key, VEL, k_home);
            const double hz = v->base * RATE * 65536.0 / z->rate_q16, want = pow(2.0, (key + p->semis - z->root_key) / 12.0);
            CHECK(v->r.z == zone_for(p, key + p->semis));
            CHECK_MSG(fabs(1200.0 * log2(hz / want)) < 0.01, "voice %d key %d", id, key);
        }
    }
}

/* Nothing outlasts the shortest loop, or the loop would not repeat. */
static void test_release(void)
{
    static const float longest[SC_MACROS] = { 0.3f, 0.0f, 0.0f, 1.0f };
    static float x[4 * RATE];
    for (int i = 0; i < SC_SEAT_DRUMS + SC_VOICE_BANK_COUNT; ++i) {
        const uint8_t id = (uint8_t)(i < SC_SEAT_DRUMS ? i : SC_VOICE_AT(i - SC_SEAT_DRUMS));
        if (!sc_voice_name(SC_ENGINE_SAMPLER, id))
            continue;
        state v;
        smp_voice_init(v.bytes, RATE);
        smp_note_on(v.bytes, id, 60, 65535, longest);
        (void)smp_render(v.bytes, x, RATE / 4);
        smp_note_off(v.bytes);
        CHECK_MSG(!smp_render(v.bytes, x, RATE), "%s", sc_voice_name(SC_ENGINE_SAMPLER, id));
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
            const double a = role_rms(SC_ENGINE_SAMPLER, role, k), b = role_rms(SC_ENGINE_FM, role, k);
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
    CHECK(!strcmp(sc_engine_label(SC_ENGINE_SAMPLER), "16-BIT SAMPLER") && !sc_engine_has_hardware(SC_ENGINE_SAMPLER));
    test_decoder();
    test_loops();
    test_sounds();
    test_tuning();
    test_release();
    test_levels();
    own_touch();
    return test_finish("test_sampler");
}
