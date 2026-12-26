/* Chords that move in parallel: one shape on every root, true to the chord's quality unless the pattern
 * says otherwise, inside the keyboard, with richness, takes, a pinned top and a chord held on the keys. */
#include "test_util.h"
#include "open_tables.h"

#include "band_tables.h"
#include "sc_internal.h"

#define RATE 48000u
#define PATTERN SC_BAND_COMP_charleston

static sc_band_plan g_plan;

static void set_chord(sc_song *s, int i, int degree, int seventh)
{
    sc_slot f;
    memset(&f, 0, sizeof f);
    f.degree = (uint8_t)degree;
    f.seventh_auto = (uint8_t)seventh;
    memset(&s->chords[i], 0, sizeof s->chords[i]);
    sc_slot_pack(s->chords[i].h, &f);
    s->chords[i].top_tone = -1;
    s->chords[i].top_octave = 4;
    s->chords[i].length_16ths = 16;
}

/* The seven chords of the key, one a bar, and the first once more. */
static int song_of(sc_song *s, int key, int mode, int seventh, int richness)
{
    sc_song_demo(s);
    s->key_root = (uint8_t)key;
    s->key_mode = (uint8_t)mode;
    s->tempo_bpm = 160.0f;
    s->chord_count = 8;
    for (int i = 0; i < 8; ++i)
        set_chord(s, i, i % 7, seventh);
    const int seat = sc_song_find_seat(s, SC_SEAT_CHORDS);
    s->seats[seat].feel.pattern = PATTERN + 1;
    s->seats[seat].feel.voicing = 0;
    s->seats[seat].richness = (uint8_t)richness;
    s->seats[seat].feel.busy = 50;
    sc_song_compile(s);
    return seat;
}

/* The shape above the root's own note, which is the lowest of a block. */
static bool same_shape(const sc_band_voicing *a, const sc_band_voicing *b)
{
    bool same = a->count == b->count;
    for (int i = 0; same && i < a->count; ++i)
        same = a->midi[i] - a->midi[0] == b->midi[i] - b->midi[0];
    return same;
}

static void test_shapes(void)
{
    static sc_song s;
    open_tables_reset();
    open_comp_flags(PATTERN, SC_BAND_PAT_PARALLEL);
    int alike = 0, moved = 0;
    for (int key = 0; key < 12; ++key)
        for (int mode = 0; mode < 2; ++mode)
            for (int rich = 0; rich <= 4; ++rich) {
                const int seat = song_of(&s, key, mode, rich & 1, rich);
                sc_band_plan_build(&g_plan, &s);
                const sc_band_voicing *v = g_plan.seat[seat].voicing;
                CHECK(!memcmp(&v[0], &v[7], sizeof v[0])); /* the same chord is the same notes, wherever it comes */
                for (int i = 0; i < 7; ++i) {
                    const sc_harmony_frame *f = &s.frames[i];
                    unsigned said = 0;
                    CHECK(v[i].count >= 3 && v[i].midi[0] % 12 == f->root_pc);
                    CHECK(v[i].midi[0] >= 35 && v[i].midi[v[i].count - 1] <= 84);
                    for (int k = 0; k < v[i].count; ++k)
                        said |= 1u << (v[i].midi[k] + 12 - f->root_pc) % 12;
                    CHECK((said & ~(unsigned)(f->stated_mask | f->add_mask[rich] | 1u)) == 0);
                    for (int k = 0; k < f->tone_count; ++k) /* the third and the fifth as they are in this chord */
                        CHECK(f->tone_role[k] != SC_ROLE_THIRD || (said >> f->tone_iv[k] & 1u));
                    for (int j = 0; j < i; ++j)
                        if (f->tone_count == s.frames[j].tone_count && f->add_mask[rich] == s.frames[j].add_mask[rich] &&
                            !memcmp(f->tone_iv, s.frames[j].tone_iv, f->tone_count)) {
                            ++alike;
                            moved += v[i].midi[0] != v[j].midi[0];
                            CHECK_MSG(same_shape(&v[i], &v[j]), "key %d mode %d richness %d: chords %d and %d", key, mode, rich, i, j);
                        }
                }
                /* no wider than the octave round the tonic: two neighbours move by their roots */
                CHECK(rich > 0 || abs(v[1].midi[0] - v[0].midi[0]) <= 6);
            }
    CHECK(alike > 300 && moved == alike);

    /* None of the other voicings is that. Most fold at fixed notes, so they are parallel in some keys only. The
     * two strummed ones (3 and 4) are in all, but only within a quality: a minor chord is spread, a major one close. */
    open_tables_reset();
    for (int choice = 0; choice <= 6; ++choice) {
        int parallel = 0;
        for (int key = 0; key < 12; ++key) {
            const int seat = song_of(&s, key, SC_MODE_MAJOR, 0, 0);
            s.seats[seat].feel.voicing = (uint8_t)choice;
            sc_band_plan_build(&g_plan, &s);
            const sc_band_voicing *v = g_plan.seat[seat].voicing;
            parallel += same_shape(&v[0], &v[3]) && same_shape(&v[0], &v[4]) && same_shape(&v[1], &v[2]) &&
                        same_shape(&v[1], &v[5]) && v[0].count == v[1].count &&
                        v[0].midi[1] - v[0].midi[0] == v[1].midi[1] - v[1].midi[0] + 1;
        }
        printf("voicing %d: triads parallel, minor like major, in %d keys of 12\n", choice, parallel);
        CHECK_MSG(parallel < 12, "voicing %d moves in parallel already", choice);
    }
}

static void test_constant(void)
{
    static sc_song s;
    for (int rich = 0; rich <= 4; ++rich) {
        open_tables_reset();
        open_comp_flags(PATTERN, SC_BAND_PAT_PARALLEL | SC_BAND_PAT_CONSTANT);
        const int seat = song_of(&s, 9, SC_MODE_MINOR, 1, rich);
        sc_band_plan_build(&g_plan, &s);
        const sc_band_voicing *v = g_plan.seat[seat].voicing;
        for (int i = 1; i < 7; ++i)
            CHECK(same_shape(&v[0], &v[i]) && v[i].midi[0] % 12 == s.frames[i].root_pc);
    }
}

/* What is above the shape: the user's own voicing, his pinned top; and what is not: another take. */
static void test_order(void)
{
    static sc_song s;
    static sc_band_plan other;
    const int seat = song_of(&s, 0, SC_MODE_MAJOR, 1, 1);
    open_tables_reset();
    s.seats[seat].feel.voicing = 3;
    sc_band_plan_build(&other, &s);
    open_comp_flags(PATTERN, SC_BAND_PAT_PARALLEL);
    sc_band_plan_build(&g_plan, &s);
    CHECK(!memcmp(g_plan.seat[seat].voicing, other.seat[seat].voicing, sizeof other.seat[seat].voicing));
    s.seats[seat].feel.voicing = 0;
    sc_band_plan_build(&g_plan, &s);
    for (uint32_t take = 1; take < 9; ++take) {
        s.seats[seat].take_seed = 0x9E3779B9u * take;
        sc_band_plan_build(&other, &s);
        CHECK(!memcmp(g_plan.seat[seat].voicing, other.seat[seat].voicing, sizeof other.seat[seat].voicing));
    }
    s.chords[3].top_tone = 1;
    s.chords[3].top_octave = 5;
    sc_song_compile(&s);
    sc_band_plan_build(&g_plan, &s);
    const sc_band_voicing *v = &g_plan.seat[seat].voicing[3];
    CHECK(v->midi[v->count - 1] % 12 == (s.frames[3].root_pc + s.frames[3].tone_iv[1]) % 12 && v->midi[v->count - 1] >= 72);
}

static float *play(const sc_song *s, uint32_t block, size_t frames)
{
    test_engine t = te_make(RATE, 1024);
    te_post_song(&t, s);
    te_post(&t, SC_CMD_PLAY);
    float *b = te_render(&t, frames, block);
    te_free(&t);
    return b;
}

static void test_sound(void)
{
    static sc_song s;
    for (int eng = 0; eng < SC_ENGINE_COUNT; ++eng) {
        open_tables_reset();
        song_of(&s, 2, SC_MODE_MINOR, 1, 2);
        sc_song_set_engine(&s, (uint8_t)eng);
        const size_t loop = (size_t)sc_song_loop_frames(&s, RATE);
        float *led = play(&s, 256, loop);
        open_comp_flags(PATTERN, SC_BAND_PAT_PARALLEL);
        float *a = play(&s, 256, 3 * loop), *b = play(&s, 61, 3 * loop);
        CHECK(memcmp(led, a, loop * 8) != 0);
        CHECK_MSG(!memcmp(a, b, 3 * loop * 8), "engine %d: block size", eng);
        CHECK_MSG(!memcmp(a + 2 * loop, a + 4 * loop, 2 * loop * sizeof *a), "engine %d: loop 2 and 3", eng);
        free(led);
        free(a);
        free(b);
    }
}

/* A chord held on the keys has the shape it would have in the loop. */
static void test_held(int constant)
{
    static sc_song s;
    open_tables_reset();
    open_comp_flags(PATTERN, (unsigned char)(SC_BAND_PAT_PARALLEL | (constant ? SC_BAND_PAT_CONSTANT : 0)));
    const int seat = song_of(&s, 0, SC_MODE_MAJOR, 0, 0);
    sc_band_plan_build(&g_plan, &s);
    const sc_band_voicing want = g_plan.seat[seat].voicing[0], minor = g_plan.seat[seat].voicing[1];
    for (int degree = 0; degree < 7; ++degree) {
        sc_chord held = s.chords[degree];
        test_engine t = te_make(RATE, 256);
        te_post_song(&t, &s);
        te_post(&t, SC_CMD_PLAY);
        float *x = te_render(&t, 1000, 100);
        free(x);
        sc_cmd c;
        memset(&c, 0, sizeof c);
        c.type = SC_CMD_HOLD_CHORD;
        memcpy(c.u.hold.h, held.h, 4);
        c.u.hold.key_root = s.key_root;
        c.u.hold.key_mode = s.key_mode;
        c.u.hold.late_ms = SC_LATE_MS;
        CHECK(sc_engine_post(t.e, &c));
        bool found = false;
        for (int step = 0; step < 400 && !found; ++step) {
            x = te_render(&t, 240, 240);
            free(x);
            sc_band_voicing v = { 0, { 0 } };
            for (int n = 0; n < 128; ++n)
                for (int i = 0; i < SC_MAX_VOICES; ++i) {
                    const sc_voice *k = &t.e->pool.voices[i];
                    if (k->active && !k->released && k->seat == seat && k->pitch == n && v.count < SC_MAX_CHORD_NOTES &&
                        (v.count == 0 || v.midi[v.count - 1] != n))
                        v.midi[v.count++] = (uint8_t)n;
                }
            const sc_band_voicing *shape = degree == 0 || degree == 3 || degree == 4 ? &want : degree == 6 ? NULL : constant ? NULL : &minor;
            found = t.e->hold.now.id && v.count == 3 && v.midi[0] % 12 == s.frames[degree].root_pc &&
                    (shape ? same_shape(&v, shape) : v.midi[1] - v.midi[0] == 3);
        }
        CHECK_MSG(found, "held degree %d, constant %d", degree, constant);
        te_free(&t);
    }
}

int main(void)
{
    test_shapes();
    test_constant();
    test_order();
    test_held(0);
    test_held(1);
    test_sound();
    return test_finish("test_band_blocks");
}
