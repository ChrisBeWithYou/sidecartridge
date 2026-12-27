/* The instrument bank: every id is named, stands in where the engine lacks it, ends, repeats, hands
 * over without a jump and leaves the role voices alone. Every engine. */
#include "test_util.h"
#include "sc_internal.h"
#include "band_tables.h"

#define RATE 48000u

_Static_assert(SC_VOICE_TRAVEL_PAD == 112 && SC_VOICE_WIDE_STACK == 119, "ids are stored in songs");

static float *play(uint8_t engine, uint8_t code, const sc_seat *s, uint32_t block, size_t hold, size_t n, bool *ended)
{
    const sc_engine_api *api = sc_engine_api_get(engine);
    union { double d; void *p; uint8_t b[SC_VOICE_STATE_MAX]; } v;
    memset(&v, 0, sizeof v);
    float *x = calloc(n, sizeof(float));
    if (!x) exit(2);
    api->voice_init(v.b, RATE);
    api->note_on(v.b, code, 60, 50000, s->patch.macros);
    bool live = true;
    for (size_t at = 0; at < n;) {
        if (at == hold) api->note_off(v.b);
        size_t k = (at < hold ? hold : n) - at;
        if (k > block) k = block;
        live = api->render(v.b, x + at, (uint32_t)k);
        at += k;
    }
    *ended = !live;
    return x;
}

static void test_ids(void)
{
    for (uint8_t e = 0; e < SC_ENGINE_COUNT; ++e) {
        int own = 0;
        for (int id = 0; id < 256; ++id) {
            const char *name = sc_voice_name(e, (uint8_t)id);
            for (int k = 0; name && k < id; ++k) {
                const char *other = sc_voice_name(e, (uint8_t)k);
                CHECK_MSG(!other || strcmp(name, other), "%s twice on engine %u", name, e);
            }
            CHECK(!name || (strlen(name) > 0 && strlen(name) <= SC_VOICE_LABEL_LEN));
            sc_seat s;
            sc_seat_default(&s, SC_SEAT_CHORDS);
            s.patch.engine = e;
            const bool bank = SC_VOICE_IS_INSTRUMENT(id);
            const bool role = id <= SC_SEAT_DRUMS; /* 0 = its own, 1 + r; 1 + drums is refused */
            CHECK_MSG(sc_seat_set_voice(&s, (uint8_t)id) == (bank || role), "voice %d", id);
            CHECK(sc_seat_voice_role(&s) < SC_SEAT_DRUMS);
            const uint8_t code = sc_seat_voice(&s);
            CHECK(sc_voice_name(e, code) != NULL); /* what plays always exists */
            CHECK(!bank || !name || code == id);
            CHECK(!bank || sc_voice_family_of((uint8_t)id) >= 0);
            CHECK(!bank || (SC_VOICE_INDEX(id) < SC_VOICE_BANK_COUNT && SC_VOICE_AT(SC_VOICE_INDEX(id)) == id));
            own += bank && name;
        }
        CHECK(own >= 20);
        for (int id = SC_VOICE_TRAVEL_PAD; id <= SC_VOICE_WIDE_STACK; ++id) /* the long wave tables */
            CHECK(e == SC_ENGINE_DISC || /* names those it has two recordings for */
                  (sc_voice_name(e, (uint8_t)id) != NULL) ==
                  (e == SC_ENGINE_WAVE || (e == SC_ENGINE_SAMPLER && id == SC_VOICE_TOWER_BELL))); /* a recorded one */
    }
    sc_seat d;
    sc_seat_default(&d, SC_SEAT_DRUMS);
    CHECK(!sc_seat_set_voice(&d, SC_VOICE_PIANO) && !sc_seat_set_voice(&d, SC_VOICE_KIT + SC_KIT_COUNT));
    CHECK(sc_seat_set_voice(&d, SC_VOICE_KIT) && sc_seat_voice(&d) == SC_VOICE_KIT);
    CHECK(sc_seat_voice_role(&d) == SC_SEAT_DRUMS && sc_seat_set_voice(&d, 0) && sc_seat_voice(&d) == SC_SEAT_DRUMS);
}

static void test_each(void)
{
    const size_t n = 4u * RATE, hold = RATE / 3u;
    for (uint8_t e = 0; e < SC_ENGINE_COUNT; ++e)
        for (int k = 0; k < SC_VOICE_BANK_COUNT; ++k) {
            const uint8_t id = (uint8_t)SC_VOICE_AT(k);
            if (!sc_voice_name(e, id))
                continue;
            sc_seat s;
            sc_seat_default(&s, SC_SEAT_LEAD);
            s.patch.engine = e;
            CHECK(sc_seat_set_voice(&s, id));
            bool done[2];
            float *a = play(e, id, &s, 512, hold, n, &done[0]), *b = play(e, id, &s, 77, hold, n, &done[1]);
            float peak = 0.0f, last = 0.0f;
            for (size_t i = 0; i < n; ++i) {
                CHECK(isfinite(a[i]) && (a[i] == 0.0f || fabsf(a[i]) >= 1.1754944e-38f));
                if (fabsf(a[i]) > peak) peak = fabsf(a[i]);
                if (i > 3u * RATE && fabsf(a[i]) > last) last = fabsf(a[i]);
            }
            CHECK_MSG(done[0] && done[1] && last == 0.0f, "%s does not end", sc_voice_name(e, id));
            CHECK_MSG(peak > 0.1f && peak < 1.3f, "%s peak %f", sc_voice_name(e, id), (double)peak);
            CHECK_MSG(!memcmp(a, b, n * sizeof(float)), "%s: block size", sc_voice_name(e, id));
            free(a);
            free(b);
        }
}

/* Any sound taken over by any other on the same voice: no jump, and after the short fade the new
 * note is the note alone (or glides, which only reads the pitch before). */
static void test_takeover(void)
{
    for (uint8_t e = 0; e < SC_ENGINE_COUNT; ++e) {
        const sc_engine_api *api = sc_engine_api_get(e);
        uint8_t codes[SC_SEAT_ROLE_COUNT + SC_VOICE_BANK_COUNT + SC_KIT_COUNT];
        int count = 0;
        for (int id = 0; id < 256; ++id)
            if (sc_voice_name(e, (uint8_t)id) && (e != SC_ENGINE_CHIP || id >= SC_SEAT_DRUMS))
                codes[count++] = (uint8_t)id; /* chip role voices keep their phase on purpose */
        for (int i = 0; i < count; ++i)
            for (int j = 0; j < count; ++j) {
                const float m[SC_MACROS] = { 0.3f, 0.25f, 0.0f, 0.0f };
                float x[2][1500];
                float before = 0.0f;
                for (int k = 0; k < 2; ++k) {
                    union { double d; void *p; uint8_t b[SC_VOICE_STATE_MAX]; } v;
                    memset(&v, 0, sizeof v);
                    memset(x[k], 0, sizeof x[k]);
                    api->voice_init(v.b, RATE);
                    if (k) {
                        float old[701] = { 0 };
                        api->note_on(v.b, codes[i], codes[i] == SC_SEAT_DRUMS || SC_VOICE_IS_KIT(codes[i]) ? SC_BAND_DV_KICK : 57, 50000, m);
                        api->render(v.b, old, 701);
                        before = old[700];
                        api->note_off(v.b); /* released: no glide */
                    }
                    api->note_on(v.b, codes[j], codes[j] == SC_SEAT_DRUMS || SC_VOICE_IS_KIT(codes[j]) ? SC_BAND_DV_SNARE : 64, 50000, m);
                    api->render(v.b, x[k], 1500);
                }
                CHECK_MSG(fabsf(x[1][0] - x[0][0] - before) < 0.03f, "engine %u: %u to %u jumps", e, codes[i], codes[j]);
                CHECK_MSG(!memcmp(x[0] + 120, x[1] + 120, sizeof(float) * 1380), "engine %u: %u to %u remembers", e, codes[i], codes[j]);
            }
    }
}

static void test_styles(void)
{
    for (uint8_t e = 0; e < SC_ENGINE_COUNT; ++e)
        FOR_PLAYED_STYLES(st, e) {
            sc_song s, was;
            sc_song_demo(&s);
            sc_song_apply_style(&s, st, 0, 1, false);
            sc_song_set_engine(&s, e);
            was = s;
            CHECK(sc_song_apply_style_sounds(&s, st));
            for (int i = 0; i < SC_MAX_SEATS; ++i) /* sounds only */
                CHECK(s.seats[i].level == was.seats[i].level && s.seats[i].role == was.seats[i].role &&
                      !memcmp(&s.seats[i].feel, &was.seats[i].feel, sizeof s.seats[i].feel));
            s.seats[SC_SEAT_ARP].enabled = 0;
            for (int i = 0; i < SC_MAX_SEATS; ++i)
                s.seats[i].level /= SC_OUTPUT_GAIN; /* the peak is asked for ahead of the gain and the limiter */
            const size_t L = (size_t)sc_song_loop_frames(&s, RATE);
            test_engine t = te_make(RATE, 512u);
            te_post_song(&t, &s);
            te_post(&t, SC_CMD_PLAY);
            float *b = te_render(&t, 3 * L, 512);
            CHECK_MSG(!memcmp(b + 2 * L, b + 4 * L, sizeof(float) * 2 * L), "%s does not repeat", sc_style_id(st));
            /* -2.8 dBFS: an accent may come 0.7 dB over the written one (band/band_dynamics.h) */
            CHECK_MSG(buf_peak(b, 6 * L) < 0.7244f, "%s peaks at %f", sc_style_id(st), (double)buf_peak(b, 6 * L));
            free(b);
            te_free(&t);
        }
}

int main(void)
{
    test_ids();
    test_each();
    test_takeover();
    test_styles();
    return test_finish("test_bank");
}
