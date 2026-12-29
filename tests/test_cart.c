/* The 64-bit cart era engine: short, dull recordings. Every sound starts clean, ends in time and stays in tune, the
 * voices really are made at half the rate, and it is as loud as the other engines. */
#include "test_util.h"
#include "sc_internal.h"

/* The engine once more, for its insides. */
#define sc_cart_engine    own_engine
#define sc_cart_character own_character
#include "sc_cart.c"
#undef sc_cart_engine
#undef sc_cart_character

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
        if (i < SC_SEAT_DRUMS || sc_voice_name(SC_ENGINE_CART, id))
            out[n++] = id;
    }
    return n;
}

/* Both layers sit on the note they are asked for, give or take what the patch says. */
static void test_tuning(void)
{
    uint8_t ids[256];
    const int n = voice_ids(ids);
    for (int i = 0; i < n; ++i) {
        const layers_patch *p = patch_for(ids[i]);
        CHECK(p->a.ins && p->gain > 0.0f && fabsf(p->a.cents) <= 10.0f && fabsf(p->b.cents) <= 10.0f);
        for (int key = 24; key < 108; ++key) {
            state s;
            layers_voice *v = (layers_voice *)(void *)s.bytes;
            layers_voice_init(v, RATE);
            layers_note_on(v, ids[i], (uint8_t)key, 50000u, k_home);
            for (int k = 0; k < LAYERS; ++k) {
                const layers_one *y = k ? &p->b : &p->a;
                CHECK((v->r[k].z != NULL) == (y->ins != 0));
                if (!y->ins)
                    continue;
                const double hz = v->base[k] * RATE * 65536.0 / v->r[k].z->rate_q16;
                const double cents = 1200.0 * log2(hz) - 100.0 * (key + y->semis - v->r[k].z->root_key);
                CHECK_MSG(fabs(cents - (double)y->cents) < 0.2, /* sc__fx_exp2 is this good */
                           "voice %d layer %d key %d: %.2f", ids[i], k, key, cents);
            }
        }
    }
}

/* The same note after anything else, and in blocks of any size; nothing clips and nothing is silent. */
static void test_starts(void)
{
    static const float moved[SC_MACROS] = { 0.7f, 0.1f, 0.8f, 0.5f };
    static float a[RATE], b[RATE];
    uint8_t ids[256];
    int n = voice_ids(ids);
    for (int kit = 0; kit < SC_KIT_COUNT; ++kit)
        ids[n++] = (uint8_t)(SC_VOICE_KIT + kit);
    for (int i = 0; i < n; ++i) {
        const bool drum = SC_VOICE_IS_KIT(ids[i]);
        const uint8_t key = drum ? SC_BAND_DV_SNARE : 57;
        for (int m = 0; m < 2; ++m) {
            state v, w;
            memset(a, 0, sizeof a);
            memset(b, 0, sizeof b);
            layers_voice_init(v.bytes, RATE);
            layers_note_on(v.bytes, ids[i], key, 65535, m ? moved : k_home);
            (void)layers_render(v.bytes, a, RATE);
            layers_voice_init(w.bytes, RATE);
            layers_note_on(w.bytes, SC_SEAT_SECTION, 71, 65535, moved);
            (void)layers_render(w.bytes, b, 3001);
            layers_note_off(w.bytes);
            (void)layers_render(w.bytes, b, RATE); /* its release is over within this */
            memset(b, 0, sizeof b);
            ((layers_voice *)(void *)w.bytes)->last_out = 0.0f;
            layers_note_on(w.bytes, ids[i], key, 65535, m ? moved : k_home);
            for (uint32_t at = 0, len = 1; at < RATE; at += len, len = 1 + (len * 7u + 3u) % 500u)
                (void)layers_render(w.bytes, b + at, len < RATE - at ? len : RATE - at);
            CHECK_MSG(!memcmp(a, b, sizeof a), "voice %d does not start clean", ids[i]);
            float peak = 0.0f;
            for (uint32_t f = 0; f < RATE; ++f)
                peak = fmaxf(peak, fabsf(a[f]));
            /* 4 dB over the stroke the bank is trimmed at, and at the corners the way out rounds it off */
            CHECK_MSG(peak > 0.02f && peak < (m ? 3.0f : 2.4f), "voice %d peaks at %.3f", ids[i], (double)peak);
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
        if (!sc_voice_name(SC_ENGINE_CART, id))
            continue;
        state v;
        layers_voice_init(v.bytes, RATE);
        layers_note_on(v.bytes, id, 60, 65535, longest);
        (void)layers_render(v.bytes, x, RATE / 4);
        layers_note_off(v.bytes);
        CHECK_MSG(!layers_render(v.bytes, x, RATE), "%s", sc_voice_name(SC_ENGINE_CART, id));
    }
}

/* Every frame between two that were worked out lies halfway between them, wherever a block ends. */
static void test_half_rate(void)
{
    static float x[8192];
    state v;
    memset(x, 0, sizeof x);
    layers_voice_init(v.bytes, RATE);
    layers_note_on(v.bytes, SC_SEAT_CHORDS, 72, 60000u, k_home);
    for (uint32_t at = 0, len = 1; at < 8192; at += len, len = 1 + (len * 5u + 2u) % 90u)
        (void)layers_render(v.bytes, x + at, len < 8192 - at ? len : 8192 - at);
    int moves = 0;
    for (int i = 1; i + 2 < 8192; i += 2) {
        CHECK(fabsf(x[i + 1] - 0.5f * (x[i] + x[i + 2])) < 1e-6f);
        CHECK(fabsf(x[i] * 2048.0f - roundf(x[i] * 2048.0f)) < 1e-3f); /* twelve bits */
        moves += x[i] != x[i + 2];
    }
    CHECK(moves > 2000);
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
            const double a = role_rms(SC_ENGINE_CART, role, k), b = role_rms(SC_ENGINE_FM, role, k);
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
    CHECK(!strcmp(sc_engine_label(SC_ENGINE_CART), "64-BIT CART") && !sc_engine_has_hardware(SC_ENGINE_CART));
    test_tuning();
    test_starts();
    test_release();
    test_half_rate();
    test_levels();
    return test_finish("test_cart");
}
