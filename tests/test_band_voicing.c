/* Band random generator, chord tone classification and voicings against reference
 * outputs, plus bounds over every root. */
#include "test_util.h"

#include "band_rng.h"
#include "band_tables.h"
#include "band_theory.h"
#include "band_voicing.h"

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

typedef struct vec_iv { uint8_t n; uint8_t iv[SC_MAX_CHORD_NOTES]; } vec_iv;
typedef struct vec_rng { uint32_t seed; uint32_t out[16]; } vec_rng;
typedef struct vec_chord {
    const char *label; uint8_t root; vec_iv c; sc_band_template t; sc_band_voicing out;
} vec_chord;
typedef struct vec_backing {
    const char *label; uint8_t root; vec_iv c; uint8_t tid; sc_band_voicing out;
} vec_backing;
typedef struct vec_tone { uint8_t iv, kind, rank; } vec_tone;
typedef struct vec_classify {
    const char *label; vec_iv c; uint8_t n; vec_tone tone[SC_MAX_CHORD_NOTES];
} vec_classify;
typedef struct vec_lead {
    const char *label; uint8_t chain, step, root; vec_iv c; uint8_t tid; sc_band_voicing out;
} vec_lead;
typedef struct vec_keys {
    const char *label; uint8_t root; vec_iv c; uint8_t bar; sc_band_voicing out;
} vec_keys;
typedef struct vec_pad {
    const char *label; uint8_t root; vec_iv c; sc_band_voicing comp, out;
} vec_pad;
typedef struct vec_target {
    const char *label; uint8_t target; sc_band_voicing comp; uint8_t root; vec_iv c;
    uint8_t lift; sc_band_voicing out;
} vec_target;

#include "vectors/voicing_vectors.inc"

static void check_voicing(const char *what, int row, const char *label,
                          const sc_band_voicing *got, const sc_band_voicing *want)
{
    bool same = got->count == want->count;
    for (int i = 0; same && i < want->count; ++i) same = got->midi[i] == want->midi[i];
    CHECK_MSG(same, "%s row %d (%s): got %d [%d %d %d %d %d %d]", what, row, label,
              got->count, got->midi[0], got->midi[1], got->midi[2], got->midi[3],
              got->midi[4], got->midi[5]);
}

static void test_rng(void)
{
    for (int i = 0; i < COUNT(k_vec_rng); ++i) {
        sc_band_rng r;
        sc_band_rng_seed(&r, k_vec_rng[i].seed);
        for (int k = 0; k < 16; ++k) CHECK(sc_band_rng_next(&r) == k_vec_rng[i].out[k]);
    }
}

static void test_classify(void)
{
    static const char *const names[SC_BAND_VOICE_ORDER_COUNT] = {
        "9", "11", "13", "3rd", "b5", "5th", "#5", "7th", "dim7", "b9", "#9", "#11", "b13",
    };
    _Static_assert((int)SC_BAND_TONE_ROOT == SC_BAND_VOICE_ORDER_COUNT, "tone kinds");
    for (int i = 0; i < SC_BAND_VOICE_ORDER_COUNT; ++i)
        CHECK(strcmp(sc_band_voice_order[i].tone, names[i]) == 0);

    for (int i = 0; i < COUNT(k_vec_classify); ++i) {
        const vec_classify *v = &k_vec_classify[i];
        for (int root = 0; root < 12; ++root) { /* the role never depends on the root */
            sc_band_tone t[SC_BAND_MAX_TONES];
            const int n = sc_band_classify_tones(root, v->c.iv, v->c.n, t);
            CHECK_MSG(n == v->n, "classify row %d (%s)", i, v->label);
            for (int k = 0; k < n && k < v->n; ++k)
                CHECK_MSG(t[k].iv == v->tone[k].iv && t[k].kind == v->tone[k].kind &&
                              t[k].rank == v->tone[k].rank && t[k].pc == (root + t[k].iv) % 12,
                          "classify row %d (%s) tone %d", i, v->label, k);
        }
    }
}

static void test_block(void)
{
    sc_band_voicing got;
    for (int i = 0; i < COUNT(k_vec_chord); ++i) {
        const vec_chord *v = &k_vec_chord[i];
        sc_band_voice_chord(v->root, v->c.iv, v->c.n, &v->t, &got);
        check_voicing("chord", i, v->label, &got, &v->out);
    }
    for (int i = 0; i < COUNT(k_vec_backing); ++i) {
        const vec_backing *v = &k_vec_backing[i];
        sc_band_voice_chord(v->root, v->c.iv, v->c.n, &sc_band_templates[v->tid], &got);
        check_voicing("backing", i, v->label, &got, &v->out);
    }
}

static void test_lead(void)
{
    sc_band_voicing cur = { 0, { 0 } };
    for (int i = 0; i < COUNT(k_vec_lead); ++i) {
        const vec_lead *v = &k_vec_lead[i];
        /* Chained, and in place: the output replaces the previous voicing. */
        sc_band_voice_lead(v->root, v->c.iv, v->c.n, (sc_band_template_id)v->tid,
                           v->step ? &cur : NULL, &cur);
        check_voicing("lead", i, v->label, &cur, &v->out);
        cur = v->out;
    }
}

static void test_keys(void)
{
    /* Hand-written: the reference returns nothing for chords without both a 3rd and a
     * minor or major 7th, which would silence the keys. These get the lifted spread
     * voicing instead, the same on even and odd bars. */
    static const struct { uint8_t root; vec_iv c; sc_band_voicing out; } fixed[] = {
        { 9, { 4, { 0, 3, 6, 9 } }, { 4, { 57, 63, 66, 72 } } },
        { 0, { 3, { 0, 5, 7 } },    { 3, { 48, 65, 67 } } },
        { 4, { 2, { 0, 7 } },       { 2, { 52, 71 } } },
        { 6, { 3, { 0, 4, 7 } },    { 3, { 54, 70, 73 } } },
        { 1, { 3, { 0, 3, 7 } },    { 3, { 49, 64, 68 } } },
    };
    int replaced = 0;
    for (int i = 0; i < COUNT(k_vec_keys); ++i) {
        const vec_keys *v = &k_vec_keys[i];
        const sc_band_voicing *want = &v->out;
        for (int k = 0; want->count == 0 && k < COUNT(fixed); ++k)
            if (fixed[k].root == v->root && fixed[k].c.n == v->c.n &&
                memcmp(fixed[k].c.iv, v->c.iv, v->c.n) == 0) {
                want = &fixed[k].out;
                ++replaced;
            }
        CHECK_MSG(want->count > 0, "keys row %d (%s) has no expectation", i, v->label);
        sc_band_voicing got;
        sc_band_voice_keys(v->root, v->c.iv, v->c.n, v->bar, &got);
        check_voicing("keys", i, v->label, &got, want);
    }
    CHECK(replaced == 2 * COUNT(fixed));
}

static void test_pad_and_targets(void)
{
    sc_band_voicing got;
    for (int i = 0; i < COUNT(k_vec_pad); ++i) {
        const vec_pad *v = &k_vec_pad[i];
        sc_band_voice_pad(v->root, v->c.iv, v->c.n, &v->comp, &got);
        check_voicing("pad", i, v->label, &got, &v->out);
        if (v->comp.count == 0) {
            sc_band_voice_pad(v->root, v->c.iv, v->c.n, NULL, &got);
            check_voicing("pad without comp", i, v->label, &got, &v->out);
        }
    }
    for (int i = 0; i < COUNT(k_vec_target); ++i) {
        const vec_target *v = &k_vec_target[i];
        sc_band_comp_target(v->target, &v->comp, v->root, v->c.iv, v->c.n, v->lift != 0, &got);
        check_voicing("target", i, v->label, &got, &v->out);
    }
    /* Targets the port drops, and a rest, give no notes. */
    const vec_target *v = &k_vec_target[0];
    static const uint8_t none[] = { SC_BAND_T_REST, SC_BAND_T_DRONE };
    for (int i = 0; i < COUNT(none); ++i) {
        sc_band_comp_target(none[i], &v->comp, v->root, v->c.iv, v->c.n, false, &got);
        CHECK(got.count == 0);
    }
    /* Picking takes one note of the voicing, the degree asked for where the voicing has it. */
    static const struct { uint8_t target; int lo, hi; } pick[] = {
        { SC_BAND_T_DEG_ROOT, 0, 0 }, { SC_BAND_T_DEG_THIRD, 3, 4 }, { SC_BAND_T_DEG_FIFTH, 6, 8 } };
    for (int i = 0; i < COUNT(k_vec_target); ++i)
        for (int k = 0; k < COUNT(pick); ++k) {
            v = &k_vec_target[i];
            sc_band_comp_target(pick[k].target, &v->comp, v->root, v->c.iv, v->c.n, false, &got);
            CHECK(got.count == (v->comp.count ? 1 : 0));
            bool in = false, has = false;
            for (int j = 0; j < v->comp.count; ++j) {
                const int iv = (v->comp.midi[j] - v->root + 120) % 12;
                in = in || v->comp.midi[j] == got.midi[0];
                has = has || (iv >= pick[k].lo && iv <= pick[k].hi);
            }
            const int iv = (got.midi[0] - v->root + 120) % 12;
            CHECK(!v->comp.count || (in && (!has || (iv >= pick[k].lo && iv <= pick[k].hi))));
        }
}

static void test_pc_at_or_above(void)
{
    for (int pc = 0; pc < 24; ++pc)
        for (int floor = 0; floor < 100; ++floor) {
            const int m = sc_band_pc_at_or_above(pc, floor);
            CHECK(m >= floor && m < floor + 12 && m % 12 == pc % 12);
        }
}

/* Ascending without repeats, playable, and only chord tones (or an added 9th). */
static void check_shape(const sc_band_voicing *v, int root, const vec_iv *c, bool ninth)
{
    unsigned allowed = ninth ? (1u << 2) | (1u << 7) : 0;
    for (int i = 0; i < c->n; ++i) allowed |= 1u << (c->iv[i] % 12);
    bool ok = v->count <= SC_MAX_CHORD_NOTES;
    for (int i = 0; ok && i < v->count; ++i) {
        ok = v->midi[i] >= 23 && v->midi[i] <= 100 &&
             (allowed >> ((v->midi[i] + 12 - root) % 12) & 1u) != 0;
        if (i > 0 && v->midi[i] <= v->midi[i - 1]) ok = false;
    }
    CHECK_MSG(ok, "root %d, %d intervals", root, c->n);
}

/* Every chord of the vector set on every root, each led from every other one. */
static void test_sweep(void)
{
    for (int tid = 0; tid < SC_BAND_VT_COUNT; ++tid)
        for (int a = 0; a < COUNT(k_vec_chord); ++a)
            for (int ra = 0; ra < 12; ++ra) {
                const vec_iv *ca = &k_vec_chord[a].c;
                sc_band_voicing from, out;
                sc_band_voice_chord(ra, ca->iv, ca->n, &sc_band_templates[tid], &from);
                CHECK(from.count >= 2);
                check_shape(&from, ra, ca, false);
                for (int bar = 0; bar < 2; ++bar) {
                    sc_band_voice_keys(ra, ca->iv, ca->n, bar, &out);
                    CHECK(out.count >= 2);
                    check_shape(&out, ra, ca, true);
                }
                sc_band_voice_pad(ra, ca->iv, ca->n, &from, &out);
                check_shape(&out, ra, ca, false);
                for (int b = 0; b < COUNT(k_vec_chord); ++b)
                    for (int rb = 0; rb < 12; ++rb) {
                        const vec_iv *cb = &k_vec_chord[b].c;
                        sc_band_voice_lead(rb, cb->iv, cb->n, (sc_band_template_id)tid,
                                           &from, &out);
                        CHECK(out.count >= 2);
                        check_shape(&out, rb, cb, false);
                    }
            }
}

int main(void)
{
    test_rng();
    test_classify();
    test_block();
    test_lead();
    test_keys();
    test_pad_and_targets();
    test_pc_at_or_above();
    test_sweep();
    printf("cases: rng %d, chord %d, template %d, classify %d, lead steps %d, keys %d, "
           "pad %d, target %d\n",
           COUNT(k_vec_rng), COUNT(k_vec_chord), COUNT(k_vec_backing), COUNT(k_vec_classify),
           COUNT(k_vec_lead), COUNT(k_vec_keys), COUNT(k_vec_pad), COUNT(k_vec_target));
    return test_finish("test_band_voicing");
}
