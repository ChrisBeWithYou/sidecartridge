/* Voice choice per seat (sc_patch.voice): 0 is the seat's own voice sample for sample, another
 * value changes that seat and no other, and drums stay drums. Every engine. */
#include "test_util.h"
#include "sc_internal.h"

#define FRAMES 96000u /* two seconds: chords, bass and arp all play in it */
#define RATE   48000u

typedef struct tape { float *x; uint64_t n; } tape;

static bool record(void *user, const float *stereo, uint32_t frames)
{
    tape *t = user;
    if (t->n + frames > FRAMES)
        frames = (uint32_t)(FRAMES - t->n);
    memcpy(t->x + 2u * t->n, stereo, sizeof(float) * 2u * frames);
    t->n += frames;
    return t->n < FRAMES;
}

/* The mix (stem 0) or some seats alone. */
static float *render(test_engine *e, const sc_song *s, uint8_t stem)
{
    tape t = { calloc(2u * FRAMES, sizeof(float)), 0 };
    sc_print p;
    if (!t.x)
        exit(2);
    sc_print_default(&p);
    p.stem = stem;
    p.start = SC_PRINT_START_CLEAN;
    sc_print_render(e->e, s, &p, record, &t);
    CHECK(t.n == FRAMES);
    return t.x;
}

static bool same(const float *a, const float *b)
{
    return memcmp(a, b, sizeof(float) * 2u * FRAMES) == 0;
}

static void test_own_voice(uint8_t engine)
{
    test_engine e = te_make(RATE, 512);
    sc_song s;
    sc_song_demo(&s);
    sc_song_set_engine(&s, engine);
    float *own = render(&e, &s, 0);
    CHECK(buf_peak(own, 2u * FRAMES) > 0.05f);

    /* its own role spelled out, the kit asked for by somebody else, and nonsense */
    static const uint8_t none[3] = { 0, 1 + SC_SEAT_DRUMS, 200 };
    for (int k = 0; k < 4; ++k) {
        for (int i = 0; i < SC_MAX_SEATS; ++i)
            s.seats[i].patch.voice = k < 3 ? none[k] : (uint8_t)(1 + s.seats[i].role);
        float *b = render(&e, &s, 0);
        CHECK(same(own, b));
        free(b);
    }
    free(own);
    te_free(&e);
}

static void test_one_seat(uint8_t engine)
{
    test_engine e = te_make(RATE, 512);
    sc_song s, t;
    sc_song_demo(&s);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s.seats[i].level /= SC_OUTPUT_GAIN; /* clear of the limiter, which goes by the whole mix */
    sc_song_set_engine(&s, engine);
    static const uint8_t playing[3] = { SC_SEAT_CHORDS, SC_SEAT_BASS, SC_SEAT_ARP };
    for (int k = 0; k < 3; ++k)
        for (uint8_t v = 0; v < SC_SEAT_DRUMS; ++v) {
            if (v == s.seats[playing[k]].role)
                continue;
            t = s;
            CHECK(sc_seat_set_voice(&t.seats[playing[k]], (uint8_t)(1 + v)));
            CHECK(sc_seat_voice_role(&t.seats[playing[k]]) == v);
            for (int j = 0; j < 3; ++j) {
                float *a = render(&e, &s, (uint8_t)(1u << playing[j]));
                float *b = render(&e, &t, (uint8_t)(1u << playing[j]));
                CHECK_MSG(same(a, b) == (j != k), "engine %u seat %d voice %u, heard on seat %d",
                          engine, playing[k], v, playing[j]);
                free(a);
                free(b);
            }
        }
    te_free(&e);
}

/* A note played on the lead seat follows the choice too, and back again. */
static void test_live(uint8_t engine)
{
    float *take[3];
    for (int k = 0; k < 3; ++k) {
        test_engine e = te_make(RATE, 512);
        sc_song s;
        sc_song_demo(&s);
        sc_song_set_engine(&s, engine);
        for (int i = 0; i < SC_MAX_SEATS; ++i)
            s.seats[i].enabled = i == SC_SEAT_LEAD;
        sc_seat *lead = &s.seats[SC_SEAT_LEAD];
        lead->muted = 0;
        lead->level = 0.3f;
        CHECK(sc_seat_set_voice(lead, 0));
        if (k == 1)
            CHECK(sc_seat_set_voice(lead, 1 + SC_SEAT_ARP));
        if (k == 2) {
            CHECK(sc_seat_set_voice(lead, 1 + SC_SEAT_ARP));
            CHECK(sc_seat_set_voice(lead, 0));
        }
        te_post_song(&e, &s);
        te_post_note(&e, SC_CMD_NOTE_ON, SC_SEAT_LEAD, 76, 52000);
        take[k] = te_render(&e, FRAMES, 256);
        CHECK(buf_peak(take[k], 2u * FRAMES) > 0.02f && buf_finite(take[k], 2u * FRAMES));
        te_free(&e);
    }
    CHECK(!same(take[0], take[1]) && same(take[0], take[2]));
    for (int k = 0; k < 3; ++k)
        free(take[k]);
}

static void test_refusals_and_names(void)
{
    sc_seat s;
    sc_seat_default(&s, SC_SEAT_DRUMS);
    s.patch.voice = 1 + SC_SEAT_BASS; /* even written by hand */
    CHECK(sc_seat_voice_role(&s) == SC_SEAT_DRUMS);
    sc_seat was = s;
    CHECK(!sc_seat_set_voice(&s, 1 + SC_SEAT_LEAD) && !memcmp(&s, &was, sizeof s));
    sc_seat_default(&s, SC_SEAT_LEAD);
    CHECK(s.patch.voice == 0 && sc_seat_voice_role(&s) == SC_SEAT_LEAD);
    CHECK(!sc_seat_set_voice(&s, 1 + SC_SEAT_DRUMS) && !sc_seat_set_voice(&s, 77));
    CHECK(!sc_seat_set_voice(NULL, 1));

    for (uint8_t e = 0; e < SC_ENGINE_COUNT; ++e)
        for (uint8_t r = 0; r < SC_SEAT_ROLE_COUNT; ++r) {
            const char *n = sc_voice_label(e, r);
            CHECK(n && *n && strlen(n) <= SC_VOICE_LABEL_LEN);
            for (uint8_t q = 0; n && q < r; ++q)
                CHECK(strcmp(n, sc_voice_label(e, q)) != 0);
        }
    CHECK(!sc_voice_label(SC_ENGINE_COUNT, 0) && !sc_voice_label(0, SC_SEAT_ROLE_COUNT));
}

int main(void)
{
    for (uint8_t e = 0; e < SC_ENGINE_COUNT; ++e) {
        test_own_voice(e);
        test_one_seat(e);
        test_live(e);
    }
    test_refusals_and_names();
    return test_finish("test_voice");
}
