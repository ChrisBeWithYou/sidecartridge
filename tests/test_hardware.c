/* Hardware mode (sc_hardware.c): off and on the wavetable engine it changes nothing; on, a seat is at one
 * side or in the centre and the mono sum is as it was, the echo is one bright repeat from the other side,
 * loops and prints are exact, stems add up, and voices and characters are told in time.
 *
 *   test_hardware [all]   every style on every engine; without it (under an emulator) two styles, loops
 *                         of two bars, and every rule at least once */
#include "test_util.h"
#include "sc_internal.h"
#include "sc_fx.h"

#define RATE 32000u
#define OLD_CHIPS 5
static const uint8_t k_old[OLD_CHIPS] = { SC_ENGINE_CHIP, SC_ENGINE_FM, SC_ENGINE_SID, SC_ENGINE_QUAD, SC_ENGINE_OPL };

static bool g_all; /* the whole sweep; otherwise fewer bands, of two bars each */

typedef struct take_buf { float *x; size_t n, cap; } take_buf; /* frames */

static bool collect(void *user, const float *s, uint32_t n)
{
    take_buf *b = user;
    if (b->n + n > b->cap) {
        b->cap = (b->n + n) * 2;
        b->x = realloc(b->x, b->cap * 2 * sizeof(float));
        if (!b->x) exit(2);
    }
    if (n) /* one-shots first call without frames, when there is no buffer yet */
        memcpy(b->x + 2 * b->n, s, (size_t)n * 2 * sizeof(float));
    b->n += n;
    return true;
}

static size_t first_diff(const float *a, const float *b, size_t frames)
{
    for (size_t i = 0; i < 2 * frames; ++i)
        if (a[i] != b[i]) return i / 2;
    return (size_t)-1;
}
#define SAME(a, b, n) (first_diff((a), (b), (n)) == (size_t)-1)

static float *play(const sc_song *s, size_t frames, uint32_t block)
{
    test_engine t = te_make(RATE, 1024u);
    te_post_song(&t, s);
    te_post(&t, SC_CMD_PLAY);
    float *b = te_render(&t, frames, block);
    te_free(&t);
    return b;
}

static take_buf file_print(const sc_song *s, const sc_print *p)
{
    test_engine t = te_make(RATE, 256u);
    take_buf b = { NULL, 0, 0 };
    const uint64_t n = sc_print_render(t.e, s, p, collect, &b);
    CHECK(n == b.n && n > 0);
    te_free(&t);
    return b;
}

static take_buf shots(const sc_song *s, uint8_t kind)
{
    test_engine t = te_make(RATE, 256u);
    take_buf b = { NULL, 0, 0 };
    const uint64_t n = sc_shots_render(t.e, s, kind, collect, &b);
    CHECK(n == b.n && n > 0);
    te_free(&t);
    return b;
}

/* A full band with everything on: section, second keys, lead, drums, and all effects well up. */
static void band(sc_song *s, int style, uint8_t engine)
{
    sc_song_demo(s);
    CHECK(sc_song_apply_style(s, style, 0, SC_TIER_FULL, false));
    sc_song_set_engine(s, engine);
    CHECK(sc_song_apply_style_sounds(s, style));
    CHECK(sc_song_seat_player(s, 4, SC_SEAT_SECTION, style, SC_TIER_FULL) &&
          sc_song_seat_player(s, 5, SC_SEAT_CHORDS, style, SC_TIER_FULL));
    s->seats[SC_SEAT_LEAD].enabled = 1;
    s->seats[SC_SEAT_LEAD].muted = 0;
    s->seats[SC_SEAT_LEAD].level = 0.15f;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        s->seats[i].print = 1;
        if (s->seats[i].role != SC_SEAT_BASS && s->seats[i].role != SC_SEAT_DRUMS)
            s->seats[i].patch.ensemble = 60;
    }
    s->width = 70;
    sc_song_set_space(s, 90);
    sc_song_set_tone(s, 60);
    s->tempo_bpm = 127.3f;
    if (!g_all)
        s->chord_count = 2;
    sc_song_compile(s);
}

static double worst_mono(const float *a, const float *b, size_t frames)
{
    double worst = 0.0;
    for (size_t i = 0; i < frames; ++i) {
        const double x = 0.5 * ((double)a[2 * i] + (double)a[2 * i + 1]);
        const double y = 0.5 * ((double)b[2 * i] + (double)b[2 * i + 1]);
        worst = fmax(worst, fabs(x - y));
    }
    return worst;
}

/* ---- Where it does nothing --------------------------------------------------------------- */

static void check_modern(int step)
{
    sc_song s, on;
    int bands = 0;
    sc_song_demo(&s);
    CHECK(s.hardware == 0);
    for (int k = 0; k < sc_style_count(); k += step, ++bands) {
        s.hardware = 1;
        CHECK(sc_song_apply_style(&s, k, 0, 1, false) && s.hardware == 1); /* no style takes it away */
        band(&s, k, SC_ENGINE_WAVE);
        on = s;
        on.hardware = 1;
        const size_t n = RATE * (g_all ? 4 : 2);
        float *a = play(&s, n, 256), *b = play(&on, n, 256);
        CHECK_MSG(SAME(a, b, n), "%s on wave differs at %zu", sc_style_id(k), first_diff(a, b, n));
        free(a);
        free(b);
        CHECK(sc_song_space_home(&s) == sc_song_space_home(&on) && sc_song_tone_home(&s) == sc_song_tone_home(&on));
    }
    for (uint8_t kind = 0; kind < SC_SHOTS_COUNT; ++kind) {
        band(&s, 0, SC_ENGINE_WAVE);
        on = s;
        on.hardware = 1;
        take_buf a = shots(&s, kind), b = shots(&on, kind);
        CHECK(a.n == b.n && SAME(a.x, b.x, a.n));
        free(a.x);
        free(b.x);
    }
    printf("nothing changes: %d styles on the wavetable engine, and its one-shots\n", bands);
}

/* ---- The chips' own output ------------------------------------------------------------------- */

#define NOTE (RATE * 3u / 4u)

/* One voice by itself: struck, let go half way. `told`: -1 = never told anything, else on or off. After
 * `before` frames of another note on the same voice, unless that is 0. False if it never ends. */
static bool voice_alone(const sc_engine_api *api, uint8_t id, uint8_t pitch, uint16_t velocity, int told,
                        uint32_t block, uint32_t before, float *out)
{
    union { double d; void *p; int64_t n; uint8_t bytes[SC_VOICE_STATE_MAX]; } v;
    static const float macros[SC_MACROS] = { 0.3f, 0.25f, 0.3f, 0.2f };
    float x[1024];
    memset(&v, 0, sizeof v);
    api->voice_init(v.bytes, RATE);
    if (before) {
        api->note_on(v.bytes, id, (uint8_t)(pitch > 12 ? pitch - 5 : pitch), 60000, macros);
        if (told >= 0 && api->set_hardware)
            api->set_hardware(v.bytes, told != 0);
        for (uint32_t i = 0; i < before; i += 100) {
            memset(x, 0, sizeof x);
            (void)api->render(v.bytes, x, 100);
        }
    }
    api->note_on(v.bytes, id, pitch, velocity, macros);
    if (told >= 0 && api->set_hardware)
        api->set_hardware(v.bytes, told != 0);
    memset(out, 0, NOTE * sizeof *out);
    bool more = true;
    for (uint32_t i = 0; i < NOTE;) {
        const uint32_t end = i < NOTE / 2 ? NOTE / 2 : NOTE, n = end - i < block ? end - i : block;
        if (i == NOTE / 2)
            api->note_off(v.bytes);
        if (more)
            more = api->render(v.bytes, out + i, n);
        i += n;
    }
    for (uint32_t i = 0; more && i < RATE * 30u; i += 1000) {
        memset(x, 0, sizeof x);
        more = api->render(v.bytes, x, 1000);
        CHECK(buf_finite(x, 1000));
    }
    memset(x, 0, sizeof x);
    CHECK(more || (!api->render(v.bytes, x, 1000) && buf_peak(x, 1000) == 0.0f)); /* over is silent */
    return !more;
}

/* Every sound of a chip as one voice: off is the engine that was never told, on is something else where
 * the voice has a say, no block size matters, and every note ends in silence. */
static void check_voices(void)
{
    static float plain[NOTE], off[NOTE], on[NOTE], cut[NOTE];
    int sounds = 0, changed = 0;
    for (int c = 0; c < OLD_CHIPS; ++c) {
        const sc_engine_api *api = sc_engine_api_get(k_old[c]);
        for (int id = 0; id < 256; ++id) {
            const bool kit = id == SC_SEAT_DRUMS || SC_VOICE_IS_KIT(id);
            if (id >= SC_SEAT_ROLE_COUNT && !sc_voice_name(k_old[c], (uint8_t)id))
                continue;
            if (!g_all && !SC_VOICE_IS_KIT(id) && id >= SC_SEAT_ROLE_COUNT && id % 8 != c)
                continue;
            for (int k = 0; k < (kit ? 12 : 1); k += g_all ? 1 : 5) {
                const uint8_t pitch = (uint8_t)(kit ? k : 40 + id % 30);
                const uint16_t vel = (uint16_t)(kit && (k & 1) ? 20000 : 50000);
                CHECK_MSG(voice_alone(api, (uint8_t)id, pitch, vel, -1, 256, 0, plain) &&
                              voice_alone(api, (uint8_t)id, pitch, vel, 0, 256, 0, off) &&
                              voice_alone(api, (uint8_t)id, pitch, vel, 1, 256, 0, on) &&
                              voice_alone(api, (uint8_t)id, pitch, vel, 1, k & 1 ? 37 : 700, 0, cut),
                          "engine %u, sound %d: a note goes on for ever", k_old[c], id);
                CHECK_MSG(!memcmp(plain, off, sizeof off), "engine %u, sound %d: off is not off", k_old[c], id);
                CHECK_MSG(!memcmp(on, cut, sizeof on), "engine %u, sound %d: block size", k_old[c], id);
                CHECK(buf_finite(on, NOTE) && buf_peak(on, NOTE) < 2.5f);
                const bool same = !memcmp(on, off, sizeof on);
                CHECK(api->set_hardware || same);
                CHECK_MSG(k_old[c] != SC_ENGINE_FM || !same, "sound %d misses the converter", id);
                changed += !same;
                ++sounds;
                if (k_old[c] == SC_ENGINE_FM) /* nine bits, and nothing within four steps of zero */
                    for (uint32_t i = 0; i < NOTE; ++i) {
                        const float at = on[i] * 256.0f;
                        if (at != floorf(at) || (at != 0.0f && fabsf(at) < 4.0f) || at > 259.0f || at < -259.0f) {
                            CHECK_MSG(false, "sound %d: %g is no step of the converter", id, (double)at);
                            break;
                        }
                    }
            }
        }
        /* a voice that was taken over plays what a fresh one does, once the rest of the old note is gone.
         * (The 8-bit engine lets a wave run on instead, with or without the mode.) */
        if (k_old[c] == SC_ENGINE_CHIP)
            continue;
        CHECK(voice_alone(api, SC_SEAT_CHORDS, 64, 50000, 1, 256, 0, on));
        CHECK(voice_alone(api, SC_SEAT_CHORDS, 64, 50000, 1, 256, 4000, cut));
        CHECK(memcmp(on, cut, sizeof on) != 0);
        CHECK_MSG(!memcmp(on + 100, cut + 100, sizeof on - 100 * sizeof on[0]), "engine %u: a stolen voice differs",
                  k_old[c]);
    }
    CHECK(changed > sounds / 3);
    printf("voices: %d sounds, %d of them changed by their voice\n", sounds, changed);
}

/* What stands behind the voices: silent on silence, no jump when it is switched while it sounds, off again
 * to the bit, and no word about it means off. */
static void check_board(void)
{
    enum { N = 6000, AT = 3001 };
    static float x[N], plain[N], off[N], on[N], sw[N];
    int boards = 0;
    for (int c = 0; c < OLD_CHIPS; ++c) {
        const sc_character_api *api = sc_character_api_get(sc_engine_api_get(k_old[c])->native_character);
        union { double d; void *p; int64_t n; uint8_t bytes[SC_CHAR_STATE_MAX]; } st;
        if (!api->set_hardware)
            continue;
        ++boards;
        for (int way = 0; way < 2; ++way) { /* off to on, on to off */
            for (int i = 0; i < N; ++i)
                x[i] = 1.4f * sinf((float)i * 0.031f) + 0.3f * sinf((float)i * 0.2f);
            for (int k = 0; k < 4; ++k) {
                float *y = k == 0 ? plain : k == 1 ? off : k == 2 ? on : sw;
                memcpy(y, x, sizeof x);
                memset(&st, 0, sizeof st);
                api->init(st.bytes, RATE);
                if (k == 1) api->set_hardware(st.bytes, false);
                if (k == 2) api->set_hardware(st.bytes, true);
                if (k == 3) api->set_hardware(st.bytes, way == 1);
                for (int i = 0; i < N;) {
                    const int end = i < AT ? AT : N, n = end - i < 173 ? end - i : 173;
                    if (i == AT && k == 3)
                        api->set_hardware(st.bytes, way == 0);
                    api->process(st.bytes, y + i, (uint32_t)n);
                    i += n;
                }
            }
            float step = 0.0f;
            for (int i = 1; i < N; ++i)
                step = fmaxf(step, fmaxf(fabsf(off[i] - off[i - 1]), fabsf(on[i] - on[i - 1])));
            CHECK(!memcmp(plain, off, sizeof off) && memcmp(on, off, sizeof on) != 0 && buf_finite(on, N));
            CHECK(!memcmp(sw, way ? on : off, AT * sizeof sw[0]));
            for (int i = AT; i < N; ++i)
                CHECK_MSG(fabsf(sw[i] - sw[i - 1]) < 1.5f * step, "engine %u jumps by %g at %d, a wave by %g", k_old[c],
                          (double)fabsf(sw[i] - sw[i - 1]), i - AT, (double)step);
        }
        memset(x, 0, sizeof x);
        memset(&st, 0, sizeof st);
        api->init(st.bytes, RATE);
        api->set_hardware(st.bytes, true);
        api->process(st.bytes, x, N);
        CHECK(buf_peak(x, N) == 0.0f); /* no hiss that nobody asked for */
    }
    CHECK(boards == 4);
}

/* A whole band, dry and in mono, so that nothing but the output stages is left of the mode: every seat of
 * every chip goes through them, a sampled kit too, and the loudness stays. */
static void check_character(int step)
{
    double worst = 0.0;
    for (int c = 0; c < OLD_CHIPS; ++c)
        for (int k = 0; k < sc_style_count(); k += step * 5)
            for (int kit = 0; kit < 2; ++kit) {
                sc_song s, on;
                band(&s, k, k_old[c]);
                s.width = 0;
                s.space = s.tone = -100;
                for (int i = 0; i < SC_MAX_SEATS; ++i) {
                    s.seats[i].patch.ensemble = 0;
                    if (kit && s.seats[i].role == SC_SEAT_DRUMS)
                        CHECK(sc_seat_set_voice(&s.seats[i], SC_VOICE_KIT + SC_KIT_SAMPLED));
                }
                const size_t n = RATE * 2;
                for (int seat = -1; seat < SC_MAX_SEATS; ++seat) {
                    if (seat >= 0 && !s.seats[seat].enabled)
                        continue;
                    on = s;
                    for (int i = 0; seat >= 0 && i < SC_MAX_SEATS; ++i)
                        on.seats[i].enabled = i == seat;
                    float *a = play(&on, n, 256);
                    on.hardware = 1;
                    float *b = play(&on, n, 256);
                    double ea = 0.0, eb = 0.0;
                    for (size_t i = 0; i < n; ++i) {
                        ea += (double)a[2 * i] * a[2 * i];
                        eb += (double)b[2 * i] * b[2 * i];
                    }
                    if (ea > 1.0e-3) {
                        CHECK_MSG(!SAME(a, b, n), "%s on %u: seat %d has nothing of its chip", sc_style_id(k), k_old[c],
                                  seat);
                        const double db = 10.0 * log10(eb / ea);
                        if (seat < 0 && fabs(db) > fabs(worst))
                            worst = db;
                    }
                    free(a);
                    free(b);
                }
            }
    printf("output stages: a band gets louder or softer by %.1f dB at most\n", worst);
    CHECK(fabs(worst) < 3.0);
}

/* ---- The stage ----------------------------------------------------------------------------- */

/* A line-up in letters: c chords, s section, a arp, b bass, d drums, l lead, - an empty seat; a capital
 * is the same on the modern engine. Under it who stands where: L, R, . the centre, m where it was. */
static void check_lineup(const char *who, const char *where)
{
    static const char k_role[] = "csabdl", k_modern[] = "CSABDL";
    static const uint8_t k_id[] = { SC_SEAT_CHORDS, SC_SEAT_SECTION, SC_SEAT_ARP, SC_SEAT_BASS, SC_SEAT_DRUMS,
                                    SC_SEAT_LEAD };
    static const uint8_t width[] = { 0, 1, 45, 60, 100, 255 };
    static const int8_t pan[] = { 0, 9, -10, 100, -128 };
    CHECK(strlen(who) == strlen(where) && strlen(who) <= SC_MAX_SEATS);
    for (int c = 0; c < OLD_CHIPS; ++c)
        for (size_t w = 0; w < sizeof width; ++w)
            for (size_t p = 0; p < sizeof pan; ++p) {
                sc_song s;
                sc_place at;
                sc_song_demo(&s);
                s.width = width[w];
                for (int i = 0; i < SC_MAX_SEATS; ++i) {
                    const char ch = i < (int)strlen(who) ? who[i] : '-';
                    const char *old = strchr(k_role, ch), *modern = strchr(k_modern, ch);
                    s.seats[i].enabled = ch != '-';
                    s.seats[i].muted = (uint8_t)(i & 1); /* who is heard does not matter */
                    s.seats[i].pan = pan[p];
                    s.seats[i].spread = 80;
                    s.seats[i].patch.engine = modern ? SC_ENGINE_WAVE : k_old[c];
                    s.seats[i].role = old ? k_id[old - k_role] : modern ? k_id[modern - k_modern] : SC_SEAT_CHORDS;
                }
                for (int i = 0; i < (int)strlen(who); ++i) {
                    if (who[i] == '-')
                        continue;
                    float x, spread;
                    sc__seat_stage(&s.seats[i], &x, &spread);
                    s.hardware = 0;
                    sc__seat_place(&s, i, &at);
                    CHECK(at.pan == x && at.spread == spread && at.hard == 0.0f && at.answer == 0.0f);
                    s.hardware = 1;
                    sc__seat_place(&s, i, &at);
                    const float share = width[w] >= 100 || width[w] == 0 ? 1.0f : (float)width[w] / 100.0f;
                    const float want = where[i] == 'L' ? -1.0f : where[i] == 'R' ? 1.0f : 0.0f;
                    if (where[i] == 'm') {
                        CHECK(at.pan == x && at.spread == spread && at.hard == 0.0f);
                        CHECK(fabsf(at.answer * share - (x >= 0.1f ? -1.0f : 1.0f)) < 1.0e-6f);
                    } else {
                        CHECK_MSG(at.pan == 0.0f && at.spread == 0.0f && fabsf(at.hard * share - want) < 1.0e-6f,
                                  "%s, seat %d: at %g", who, i, (double)(at.hard * share));
                        CHECK(fabsf(at.answer * share - (want > 0.0f ? -1.0f : 1.0f)) < 1.0e-6f);
                    }
                }
            }
}

static void check_places(void)
{
    check_lineup("cbd", "L..");          /* the usual band */
    check_lineup("cbald", "L.R..");
    check_lineup("cb-lsd", "L...R.");
    check_lineup("cbalscd", "L.R.RL.");  /* everybody: two and two */
    check_lineup("cb-l-cd", "L....R.");  /* second keys across from the first */
    check_lineup("cbslssd", "L.R.RL.");
    check_lineup("cccc", "LRRL");
    check_lineup("-bs", "..R");
    check_lineup("scba", "RL.R");        /* by role, not by the order of the seats */
    check_lineup("Cbscd", "m.RL.");      /* a modern seat keeps its place and is not counted */
    check_lineup("cSAd", "Lmm.");
    check_lineup("CSABDL", "mmmmmm");

    /* Which engines have the mode, said once more and on purpose: a new engine is not among them until
     * it is entered, and then this line and its echo have to be written too. */
    for (int e = 0; e < 256; ++e) {
        const bool old = e == SC_ENGINE_CHIP || e == SC_ENGINE_FM || e == SC_ENGINE_SID || e == SC_ENGINE_QUAD ||
                         e == SC_ENGINE_OPL;
        CHECK(sc_engine_has_hardware((uint8_t)e) == old);
        sc_song s;
        sc_echo_cfg c;
        sc_song_demo(&s);
        s.hardware = 1;
        s.seats[SC_SEAT_CHORDS].echo = 50;
        s.seats[SC_SEAT_CHORDS].patch.engine = (uint8_t)e;
        CHECK(sc__hardware(&s, SC_SEAT_CHORDS) == old);
        CHECK(sc__echo_config(&s, 0xFFu, RATE, &c) && (c.hard != 0) == old);
        CHECK(!old || (c.repeats == 1 && c.level > 0.0f && c.level < 1.0f));
        s.hardware = 0;
        CHECK(!sc__hardware(&s, SC_SEAT_CHORDS));
    }

    /* every style as the app seats it: the chords left, and nobody else there */
    int right = 0, echo = 0, either = 0;
    for (int k = 0; k < sc_style_count(); ++k) {
        sc_song s;
        sc_song_demo(&s);
        CHECK(sc_song_apply_style(&s, k, 0, SC_TIER_GROOVE, false));
        s.seats[SC_SEAT_ARP].enabled = 0;
        s.hardware = 1;
        int side[3] = { 0, 0, 0 };
        bool sent = false;
        for (int i = 0; i < SC_MAX_SEATS; ++i) {
            if (!s.seats[i].enabled || s.seats[i].muted || !(s.seats[i].level > 0.0f))
                continue;
            sc_place at;
            sc__seat_place(&s, i, &at);
            ++side[at.hard < 0.0f ? 0 : at.hard > 0.0f ? 2 : 1];
            sent = sent || (s.seats[i].role == SC_SEAT_CHORDS && sc__seat_echo(&s, i) > 0.0f);
        }
        CHECK_MSG(side[0] == 1 && side[1] >= 1, "%s: %d left, %d centre", sc_style_id(k), side[0], side[1]);
        right += side[2] > 0;
        echo += sent;
        either += side[2] > 0 || sent;
    }
    printf("places: %d styles with the chords left; a player right in %d, a repeat right in %d, either in %d\n",
           sc_style_count(), right, echo, either);
}

/* One player alone, dry: all in one speaker, down to the lows, at any width. */
static void check_one_side(void)
{
    static const int k_who[3] = { SC_SEAT_CHORDS, SC_SEAT_BASS, SC_SEAT_ARP };
    for (int c = 0; c < OLD_CHIPS; ++c)
        for (int dir = -1; dir <= 1; ++dir) {
            sc_song s, mono;
            band(&s, 0, k_old[c]);
            s.hardware = 1;
            s.space = -100;
            for (int i = 0; i < SC_MAX_SEATS; ++i)
                s.seats[i].enabled = i == k_who[dir + 1];
            s.seats[SC_SEAT_ARP].muted = 0;
            s.seats[SC_SEAT_ARP].level = 0.3f;
            for (int i = 0; i < SC_MAX_SEATS; ++i)
                s.seats[i].level /= SC_OUTPUT_GAIN; /* clear of the limiter, which would hold the side back */
            s.width = c & 1 ? 100 : 45;
            mono = s;
            mono.width = 0;
            const size_t n = RATE * (g_all ? 3 : 1);
            float *a = play(&s, n, 256), *b = play(&mono, n, 256);
            float in[2] = { 0.0f, 0.0f }, worst = 0.0f;
            for (size_t i = 0; i < n; ++i) {
                in[0] = fmaxf(in[0], fabsf(a[2 * i]));
                in[1] = fmaxf(in[1], fabsf(a[2 * i + 1]));
                CHECK(b[2 * i] == b[2 * i + 1]);
                if (dir)
                    worst = fmaxf(worst, fabsf(a[2 * i + (dir > 0)] - 2.0f * b[2 * i]));
            }
            CHECK(in[0] + in[1] > 0.05f);
            if (dir == 0)
                CHECK_MSG(SAME(a, b, n), "engine %u: the centre is not mono", k_old[c]);
            else
                CHECK_MSG(in[dir < 0] < 1.0e-6f && worst < 2.0e-6f, "engine %u, side %d: other speaker %g, own off by %g",
                          k_old[c], dir, (double)in[dir < 0], (double)worst);
            CHECK(worst_mono(a, b, n) < 1.0e-6);
            free(a);
            free(b);
        }
}

/* The whole band: the mono sum of a wide mix is the mono mix. */
static void check_mono(int step)
{
    double worst = 0.0;
    for (int k = 0; k < sc_style_count(); k += step)
        for (int c = 0; c < OLD_CHIPS; ++c) {
            sc_song s, m;
            band(&s, k, k_old[c]);
            s.hardware = 1;
            m = s;
            m.width = 0;
            const size_t n = RATE * (g_all ? 3 : 1);
            float *a = play(&s, n, 256), *b = play(&m, n, 256);
            worst = fmax(worst, worst_mono(a, b, n));
            CHECK(!SAME(a, b, n) && buf_finite(a, 2 * n));
            free(a);
            free(b);
        }
    printf("mono sum against the mono mix: off by %.2g at most\n", worst);
    CHECK(worst < 1.0e-6);
}

/* ---- The echo -------------------------------------------------------------------------------- */

/* A short live note on a seat, with and without echo. The difference is the repeat, and it must be the
 * note itself, late, quieter, in the other speaker, and once. */
static void check_repeat(uint8_t engine, int seat, float bpm, uint8_t swing)
{
    sc_song s;
    sc_song_demo(&s);
    sc_song_set_engine(&s, engine);
    s.hardware = 1;
    s.width = 60;
    s.tempo_bpm = bpm;
    s.swing_pct = swing;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s.seats[i].enabled = i == seat;
    sc_seat *st = &s.seats[seat];
    st->muted = 0;
    st->level = 0.3f;
    st->pan = 50; /* waits for the mode to go */
    st->room = 100; /* none of these is heard */
    st->tone = 100;
    st->patch.ensemble = 100;
    st->echo = 40;
    sc_echo_cfg c;
    CHECK(sc__echo_config(&s, 0xFFu, RATE, &c) && c.hard && c.repeats == 1 && c.engine == engine);
    CHECK((int64_t)2 * c.delay <= (int64_t)SC_ECHO_SPAN_S * RATE && c.delay > SC_ECHO_BLOCK);
    int64_t ticks = swing >= 54 ? SC_PPQ : 3 * SC_TICKS_PER_16;
    while (sc__tick_frames(&s, RATE, ticks) > c.delay)
        ticks /= 2;
    CHECK(sc__tick_frames(&s, RATE, ticks) == c.delay);

    const size_t D = (size_t)c.delay, n = 4 * D + 4 * RATE;
    float *b[2];
    for (int k = 0; k < 2; ++k) {
        test_engine t = te_make(RATE, 1024u);
        st->echo = k ? 40 : 0;
        te_post_song(&t, &s);
        te_post_note(&t, SC_CMD_NOTE_ON, (uint8_t)seat, 60, 60000);
        float *head = te_render(&t, 1600, 160);
        te_post_note(&t, SC_CMD_NOTE_OFF, (uint8_t)seat, 60, 0);
        float *tail = te_render(&t, n - 1600, 512);
        b[k] = malloc(sizeof(float) * 2u * n);
        if (!b[k]) exit(2);
        memcpy(b[k], head, sizeof(float) * 3200u);
        memcpy(b[k] + 3200, tail, sizeof(float) * 2u * (n - 1600));
        CHECK(!sc__room_ringing(&t.e->room) && t.e->room.bank[0].size == 0 && !t.e->ens.seat[seat].on);
        free(head);
        free(tail);
        te_free(&t);
    }
    const int other = seat == SC_SEAT_ARP ? 0 : 1; /* chords are left, the lead in the centre */
    const float gain = c.level * 0.40f;
    float worst = 0.0f, wrong = 0.0f, peak = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const float wet = b[1][2 * i + (size_t)other] - b[0][2 * i + (size_t)other];
        const float mono = i < D ? 0.0f : 0.5f * (b[0][2 * (i - D)] + b[0][2 * (i - D) + 1]);
        worst = fmaxf(worst, fabsf(wet - 2.0f * gain * mono));
        wrong = fmaxf(wrong, fabsf(b[1][2 * i + (size_t)!other] - b[0][2 * i + (size_t)!other]));
        peak = fmaxf(peak, fabsf(wet));
    }
    CHECK_MSG(peak > 0.005f && worst < 1.0e-6f && wrong < 1.0e-6f,
              "engine %u seat %d: repeat of %g off by %g, in the wrong speaker %g", engine, seat, (double)peak,
              (double)worst, (double)wrong);
    free(b[0]);
    free(b[1]);
}

static void check_echo(void)
{
    static const float bpm[] = { 20.0f, 61.0f, 118.4f, 400.0f };
    for (int c = 0; c < OLD_CHIPS; ++c)
        for (int k = g_all ? 0 : 1 + c % 3; k < (g_all ? 4 : 2 + c % 3); ++k) /* or one a chip, all three places */
            check_repeat(k_old[c], k % 3 == 0 ? SC_SEAT_LEAD : k == 1 ? SC_SEAT_CHORDS : SC_SEAT_ARP, bpm[k], k & 1 ? 62 : 50);

    /* the repeat is quieter than its note at any setting there is */
    sc_song s;
    band(&s, 0, SC_ENGINE_FM);
    s.hardware = 1;
    sc_song_set_space(&s, 100);
    sc_echo_cfg c;
    CHECK(sc__echo_config(&s, 0xFFu, RATE, &c));
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        CHECK(sc__seat_echo(&s, i) * c.level < 0.75f && sc__seat_room(&s, i) == 0.0f && sc__seat_tone(&s, i) == 0.0f);

    /* in a band of both kinds the chords' engine says which echo it is, and the modern seat keeps the rest */
    s.seats[SC_SEAT_LEAD].patch.engine = SC_ENGINE_WAVE;
    CHECK(sc__echo_config(&s, 0xFFu, RATE, &c) && c.hard);
    CHECK(sc__seat_room(&s, SC_SEAT_LEAD) > 0.0f);
    s.seats[SC_SEAT_CHORDS].patch.engine = SC_ENGINE_WAVE;
    CHECK(sc__echo_config(&s, 0xFFu, RATE, &c) && !c.hard && c.repeats > 1);

    /* SPACE is the echo alone, and what was set comes back with the switch */
    for (int k = 0; k < sc_style_count(); ++k) {
        sc_song a, b;
        band(&a, k, SC_ENGINE_CHIP);
        CHECK(sc_song_apply_style(&a, k, 0, 1, false));
        sc_song_set_engine(&a, SC_ENGINE_CHIP);
        b = a;
        b.hardware = 1;
        CHECK(sc_song_tone_home(&b) == 0 && sc_song_space_home(&b) <= sc_song_space_home(&a));
        sc_song_set_space(&b, 0);
        for (int i = 0; i < SC_MAX_SEATS; ++i)
            CHECK(sc__seat_echo(&b, i) == 0.0f);
        sc_song_set_space(&b, 100);
        CHECK(sc__seat_echo(&b, SC_SEAT_CHORDS) >= 0.5f);
        sc_song_set_space(&b, sc_song_space_home(&b));
        b.hardware = 0;
        CHECK(memcmp(&a, &b, sizeof a) == 0);
    }
}

/* Another width while repeats ring. The mode is always full width, so whatever the two widths are, once
 * the change has glided over the output is that of a song that had the new one all along: every repeat
 * comes from its own speaker, also one that was sent before. */
static float *change_width(const sc_song *from, const sc_song *to, bool band_plays, size_t at, size_t n, uint32_t block)
{
    test_engine t = te_make(RATE, 1024u);
    te_post_song(&t, from);
    if (band_plays)
        te_post(&t, SC_CMD_PLAY);
    else
        te_post_note(&t, SC_CMD_NOTE_ON, SC_SEAT_CHORDS, 60, 60000);
    float *a = te_render(&t, 1600, block);
    te_post_note(&t, SC_CMD_NOTE_OFF, SC_SEAT_CHORDS, 60, 0);
    float *b = te_render(&t, at - 1600, block);
    te_post_song(&t, to);
    float *c = te_render(&t, n - at, block), *out = malloc(sizeof(float) * 2u * n);
    if (!out) exit(2);
    memcpy(out, a, sizeof(float) * 3200u);
    memcpy(out + 3200, b, sizeof(float) * 2u * (at - 1600));
    memcpy(out + 2 * at, c, sizeof(float) * 2u * (n - at));
    free(a);
    free(b);
    free(c);
    te_free(&t);
    return out;
}

static void check_width_change(void)
{
    static const uint8_t width[][2] = { { 100, 45 }, { 45, 100 }, { 75, 60 }, { 0, 60 }, { 60, 0 } };
    float worst[2] = { 0.0f, 0.0f }, stray = 0.0f;
    for (int c = 0; c < OLD_CHIPS; ++c)
        for (int w = 0; w < (int)(sizeof width / sizeof width[0]); ++w)
            for (int k = 0; k < 3; ++k) { /* a chord let go; the band; the band, and another tempo with it */
                if (!g_all && k && w != (c + k) % 4)
                    continue;
                sc_song from, to, all;
                band(&from, 9, k_old[c]);
                from.hardware = 1;
                from.chord_count = 2;
                sc_song_compile(&from);
                for (int i = 0; !k && i < SC_MAX_SEATS; ++i)
                    from.seats[i].enabled = i == SC_SEAT_CHORDS;
                for (int i = 0; i < SC_MAX_SEATS; ++i)
                    from.seats[i].level /= SC_OUTPUT_GAIN; /* clear of the limiter, whose release is still under way */
                from.width = width[w][0];
                to = from;
                to.width = width[w][1];
                if (k == 2)
                    to.tempo_bpm = 101.0f;
                all = from;
                all.width = to.width;
                sc_echo_cfg e;
                CHECK(sc__echo_config(&from, 0xFFu, RATE, &e) && e.hard);
                const size_t D = (size_t)e.delay, bar = (size_t)sc__tick_frames(&from, RATE, SC_TICKS_PER_BAR);
                const size_t at = k ? bar - 4000 : D / 2, heard = k ? bar : at, n = heard + 2 * D + RATE / 2;
                float *a = change_width(&from, &to, k != 0, at, n, 256), *b = change_width(&all, &to, k != 0, at, n, 256);
                float off[2] = { 0.0f, 0.0f }, peak = 0.0f;
                for (size_t i = heard + RATE / 20; i < n; ++i)
                    for (size_t ch = 0; ch < 2; ++ch) {
                        off[ch] = fmaxf(off[ch], fabsf(a[2 * i + ch] - b[2 * i + ch]));
                        peak = fmaxf(peak, fabsf(b[2 * i + ch]));
                    }
                for (size_t i = D; !k && to.width && i < n; ++i) /* the repeat of the chord: right only */
                    stray = fmaxf(stray, fabsf(a[2 * i]) - fabsf(b[2 * i]));
                CHECK_MSG(peak > 0.005f && off[0] < 2.0e-6f && off[1] < 2.0e-6f,
                          "engine %u, width %u to %u, case %d: left off by %g, right by %g, of a peak of %g", k_old[c],
                          width[w][0], width[w][1], k, (double)off[0], (double)off[1], (double)peak);
                worst[0] = fmaxf(worst[0], off[0]);
                worst[1] = fmaxf(worst[1], off[1]);
                float *x = change_width(&from, &to, k != 0, at, n, w & 1 ? 77u : 1000u);
                CHECK_MSG(SAME(a, x, n), "engine %u, case %d: block size, at %zu", k_old[c], k, first_diff(a, x, n));
                free(x);
                free(a);
                free(b);
            }
    printf("width changed under a repeat: left off by %.2g, right by %.2g, %.2g of a repeat in the wrong speaker\n",
           (double)worst[0], (double)worst[1], (double)stray);
}

/* ---- Loops, changes, prints --------------------------------------------------------------------- */

static void check_loops(int step)
{
    static const uint32_t blocks[] = { 64u, 333u, 1024u };
    int bands = 0;
    for (int k = 0; k < sc_style_count(); k += step)
        for (int c = 0; c < OLD_CHIPS; ++c) {
            sc_song s;
            band(&s, k, k_old[c]);
            s.hardware = 1;
            if (k & 1)
                s.tape = s.vinyl = 50;
            const size_t L = (size_t)sc_song_loop_frames(&s, RATE);
            if (!g_all && (k / step + c) % 2)
                continue; /* two chips a style, all four in two styles */
            float *b = play(&s, 3 * L, 256);
            CHECK_MSG(SAME(b + 2 * L, b + 4 * L, L), "%s on %u: pass 2 and 3 differ at %zu", sc_style_id(k), k_old[c],
                      first_diff(b + 2 * L, b + 4 * L, L));
            float *x = play(&s, L, blocks[bands % 3]);
            CHECK_MSG(SAME(b, x, L), "%s on %u: block %u differs", sc_style_id(k), k_old[c], blocks[bands % 3]);
            free(x);
            free(b);
            ++bands;
        }
    printf("loops: %d bands, every pass the same\n", bands);
}

/* The kits made of samples play in the mode as they do without it: a seat in the centre, exact loops at any
 * block size, and a print that is a pass of what is heard. */
static void check_sampled(void)
{
    const int kits = SC_KIT_COUNT - SC_KIT_BANKED;
    CHECK(kits > 0);
    for (int c = 0; c < OLD_CHIPS; ++c)
        for (int kit = 0; kit < kits; ++kit) {
            if (!g_all && kit != c % kits)
                continue; /* one a chip */
            sc_song s, own;
            sc_print p;
            sc_print_plan q;
            band(&s, 1, k_old[c]);
            s.hardware = 1;
            s.chord_count = 2;
            sc_song_compile(&s);
            sc_print_default(&p);
            p.loops = 1;
            CHECK(sc_print_plan_make(&s, &p, RATE, &q));
            s.tempo_bpm = q.tempo_bpm; /* a tempo a print need not fit */
            own = s;
            int at = 0;
            while (at < SC_MAX_SEATS - 1 && s.seats[at].role != SC_SEAT_DRUMS)
                ++at;
            sc_seat *st = &s.seats[at];
            CHECK(st->role == SC_SEAT_DRUMS && st->enabled && !st->muted);
            own.seats[at].patch.voice = 0; /* the chip's own kit */
            CHECK(sc_seat_set_voice(st, (uint8_t)(SC_VOICE_KIT + SC_KIT_BANKED + kit)));
            CHECK(sc_seat_voice(st) == SC_VOICE_KIT + SC_KIT_BANKED + kit && sc__hardware(&s, at));
            const size_t L = (size_t)sc_song_loop_frames(&s, RATE);
            float *a = play(&s, 3 * L, 256), *b = play(&s, L, 77), *o = play(&own, L, 256);
            CHECK_MSG(SAME(a + 2 * L, a + 4 * L, L), "kit %d on %u: pass 2 and 3 differ at %zu", kit, k_old[c],
                      first_diff(a + 2 * L, a + 4 * L, L));
            CHECK_MSG(SAME(a, b, L), "kit %d on %u: block size", kit, k_old[c]);
            CHECK(buf_finite(a, 6 * L) && !SAME(a, o, L)); /* the samples are heard */
            take_buf f = file_print(&s, &p);
            CHECK(f.n == L);
            CHECK_MSG(SAME(f.x, a + 4 * L, L), "kit %d on %u: print and playback differ at %zu", kit, k_old[c],
                      first_diff(f.x, a + 4 * L, L));
            free(f.x);
            free(a);
            free(b);
            free(o);
            for (int i = 0; i < SC_MAX_SEATS; ++i)
                s.seats[i].enabled = i == at;
            a = play(&s, L, 256);
            CHECK(buf_peak(a, 2 * L) > 0.02f);
            for (size_t i = 0; i < L; ++i)
                if (a[2 * i] != a[2 * i + 1]) { CHECK(!"a sampled drum is not in the centre"); break; }
            free(a);
        }
}

/* Switched off and on at bar lines: the same however it is cut, and back where it was after it. */
static void check_switch(void)
{
    for (int c = 0; c < OLD_CHIPS; c += g_all ? 1 : OLD_CHIPS) {
        sc_song off, on;
        band(&off, 5, k_old[c]);
        off.chord_count = 2; /* two bars: passes to spare */
        sc_song_compile(&off);
        on = off;
        on.hardware = 1;
        const size_t L = (size_t)sc_song_loop_frames(&off, RATE), n = 8 * L;
        const size_t at[4] = { 0, L / 4, L, n };
        const sc_song *const song[3] = { &off, &on, &off };
        static const uint32_t blocks[] = { 256u, 1u, 77u };
        float *first = NULL;
        for (int k = 0; k < 3; k += g_all ? 1 : 2) {
            test_engine t = te_make(RATE, 512u);
            float *out = malloc(sizeof(float) * 2u * n);
            if (!out) exit(2);
            te_post_song(&t, song[0]);
            te_post(&t, SC_CMD_PLAY);
            for (int i = 0; i < 3; ++i) {
                if (i) te_post_song(&t, song[i]);
                float *x = te_render(&t, at[i + 1] - at[i], blocks[k]);
                memcpy(out + 2 * at[i], x, sizeof(float) * 2u * (at[i + 1] - at[i]));
                free(x);
            }
            te_free(&t);
            CHECK(buf_finite(out, 2 * n));
            if (!first) {
                first = out;
                continue;
            }
            CHECK_MSG(SAME(first, out, n), "engine %u, block %u: differs at %zu", k_old[c], blocks[k],
                      first_diff(first, out, n));
            free(out);
        }
        float *plain = play(&off, n, 256);
        CHECK(!SAME(first + L, plain + L, L / 2)); /* it was heard */
        CHECK_MSG(SAME(first + 2 * 7 * L, plain + 2 * 7 * L, L), "engine %u: not back where it was, at %zu", k_old[c],
                  first_diff(first + 2 * 7 * L, plain + 2 * 7 * L, L));
        free(plain);
        free(first);
    }
}

static void check_prints(int style, uint8_t engine)
{
    sc_song s, off;
    sc_print p;
    sc_print_plan q;
    band(&s, style, engine);
    s.hardware = 1;
    off = s;
    off.hardware = 0;
    const size_t fade = RATE / 200;
    for (int end = 0; end < 3; ++end) { /* a loop cut at its end, one that rings out, chops */
        const bool chops = end == 2;
        if (chops)
            sc_print_chops(&p, 16);
        else
            sc_print_default(&p);
        p.loops = 2;
        if (!chops)
            p.end = (uint8_t)(end ? SC_PRINT_END_RING : SC_PRINT_END_STOP);
        CHECK(sc_print_plan_make(&s, &p, RATE, &q));
        const size_t L = (size_t)q.loop_frames, D = (size_t)q.preroll_frames;
        take_buf f = file_print(&s, &p);
        CHECK(f.n >= 2 * L && (end || f.n == 2 * L));
        CHECK(!chops || L % 16u == 0);
        take_buf m = file_print(&off, &p); /* the mode is in it, whatever the kind */
        CHECK(!SAME(m.x, f.x, L));
        free(m.x);
        /* chops start from silence, so only their first loop has no echo of the one before */
        CHECK_MSG(chops || SAME(f.x, f.x + 2 * L, L), "%s on %u: loops 1 and 2 of a print differ", sc_style_id(style), engine);
        /* live, after the same band played in the other mode: nothing of that is left in it */
        test_engine t = te_make(RATE, 512u);
        te_post_song(&t, &off);
        te_post(&t, SC_CMD_PLAY);
        free(te_render(&t, 40000, 333));
        te_post_song(&t, &s);
        sc_cmd c;
        memset(&c, 0, sizeof c);
        c.type = SC_CMD_PRINT;
        c.u.print = p;
        CHECK(sc_engine_post(t.e, &c));
        float *l = te_render(&t, fade + D + f.n, 333);
        CHECK_MSG(SAME(l + 2 * (fade + D), f.x, f.n), "%s on %u: the live print differs at %zu of %zu",
                  sc_style_id(style), engine, first_diff(l + 2 * (fade + D), f.x, f.n), f.n);
        free(l);
        te_free(&t);
        /* what is heard: the print is a pass of playback, at a tempo that needs no fitting */
        if (!end) {
            sc_song fit = s;
            fit.tempo_bpm = q.tempo_bpm;
            float *b = play(&fit, 3 * L, 256);
            CHECK((size_t)sc_song_loop_frames(&fit, RATE) == L);
            CHECK_MSG(SAME(b + 4 * L, f.x, L), "%s on %u: print and playback differ at %zu", sc_style_id(style), engine,
                      first_diff(b + 4 * L, f.x, L));
            free(b);
        }
        free(f.x);
    }

    /* stems */
    if (!g_all && engine != k_old[0])
        return;
    sc_print_default(&p);
    CHECK(sc_print_plan_make(&s, &p, RATE, &q));
    take_buf mix = file_print(&s, &p);
    float *sum = calloc(mix.n * 2, sizeof(float));
    if (!sum) exit(2);
    int count = 0;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        if (!((q.seats >> i) & 1u))
            continue;
        p.stem = (uint8_t)(1u << i);
        take_buf b = file_print(&s, &p);
        CHECK(b.n == mix.n);
        for (size_t k = 0; k < 2 * mix.n; ++k)
            sum[k] += b.x[k];
        free(b.x);
        ++count;
    }
    float worst = 0.0f;
    for (size_t k = 0; k < 2 * mix.n; ++k)
        worst = fmaxf(worst, fabsf(sum[k] - mix.x[k]));
    printf("%s on %u: %d stems add up to within %.2g\n", sc_style_id(style), engine, count, (double)worst);
    CHECK(count >= 5 && worst < 2.0e-6f);
    free(sum);
    free(mix.x);
}

/* One-shots: the repeat is in them, on its side, and slices end when it does; no other tail. */
static void check_shots(uint8_t engine)
{
    sc_song s, dry;
    sc_shots_plan u, v;
    sc_echo_cfg c;
    band(&s, 3, engine);
    s.hardware = 1;
    dry = s;
    dry.space = -100;
    CHECK(sc_shots_plan_make(&s, SC_SHOTS_CHORDS, RATE, &u));
    CHECK(sc_shots_plan_make(&dry, SC_SHOTS_CHORDS, RATE, &v));
    CHECK(sc__echo_config(&s, 1u << SC_SEAT_CHORDS, RATE, &c) && c.hard);
    CHECK(v.slice_frames == v.hit_frames); /* no room, no ensemble: a dry slice is a bar */
    CHECK(u.slice_frames >= u.hit_frames + (uint64_t)sc__echo_span(&c) &&
          u.slice_frames <= u.hit_frames + (uint64_t)sc__echo_span(&c) + u.hit_frames / 4 + 4);
    take_buf a = shots(&s, SC_SHOTS_CHORDS), again = shots(&s, SC_SHOTS_CHORDS), b = shots(&dry, SC_SHOTS_CHORDS);
    CHECK(a.n == again.n && SAME(a.x, again.x, a.n));
    /* the first chord as a stab: in the left speaker only, then once more in the right one, the same chord
     * as much quieter as the take has it. Nothing is drawn towards the centre to make it loud. */
    const size_t R = (size_t)u.slice_frames, stab = R * (u.slices > 8 && u.hits == u.slices ? 0 : u.slices / 2);
    const size_t D = (size_t)c.delay, faded = RATE / 20;
    const float *hit = a.x + 2 * stab;
    const float gain = c.level * sc__seat_echo(&s, SC_SEAT_CHORDS);
    float early = 0.0f, off = 0.0f, left = 0.0f, right = 0.0f;
    for (size_t i = 0; i < R - faded; ++i) {
        const float want = i < D ? 0.0f : gain * hit[2 * (i - D)];
        off = fmaxf(off, fabsf(hit[2 * i + 1] - want));
        early = i < D ? fmaxf(early, fabsf(hit[2 * i + 1])) : early;
        left = fmaxf(left, fabsf(hit[2 * i]));
        right = fmaxf(right, fabsf(hit[2 * i + 1]));
    }
    CHECK_MSG(early < 1.0e-6f && off < 2.0e-6f && left > 0.1f && right > 0.02f,
              "engine %u: %g right before the repeat, repeat off by %g, peaks %g and %g", engine, (double)early,
              (double)off, (double)left, (double)right);
    /* the set is as loud as one speaker takes */
    CHECK(fabsf(buf_peak(b.x, 2 * b.n) - 0.94f) < 0.002f && fabsf(buf_peak(a.x, 2 * a.n) - 0.94f) < 0.002f);
    for (size_t i = 0; i < b.n; ++i)
        if (fabsf(b.x[2 * i + 1]) > 1.0e-6f) { CHECK(!"a dry chord is not on the left alone"); break; }
    /* a little tape or vinyl leaves it there: they are put on a set the limiter has no work with */
    for (int k = 0; k < 2; ++k) {
        sc_song m = dry;
        *(k ? &m.vinyl : &m.tape) = 1;
        take_buf t = shots(&m, SC_SHOTS_CHORDS);
        double on[2] = { 0.0, 0.0 };
        CHECK(t.n == b.n);
        for (size_t i = 0; i < 2 * t.n; ++i)
            on[i & 1] += (double)t.x[i] * (double)t.x[i];
        const double leak = sqrt(on[1] / on[0]);
        printf("engine %u, chord shots with a little %s: %.4f of the left speaker in the right, peak %.3f\n", engine,
               k ? "vinyl" : "tape", leak, (double)buf_peak(t.x, 2 * t.n));
        CHECK(leak < 0.03 && fabsf(buf_peak(t.x, 2 * t.n) - 0.94f) < 0.002f);
        free(t.x);
    }
    free(a.x);
    free(again.x);
    free(b.x);
    /* the kit: in the centre and without a room, in slices of two seconds */
    CHECK(sc_shots_plan_make(&s, SC_SHOTS_DRUMS, RATE, &u) && u.slice_frames == 2u * RATE);
    a = shots(&s, SC_SHOTS_DRUMS);
    for (size_t i = 0; i < a.n; ++i)
        if (a.x[2 * i] != a.x[2 * i + 1]) { CHECK(!"a drum is not in the centre"); break; }
    free(a.x);
}

/* Effect sounds are voices like any other: with the mode on they go through their chip's own way out, end in
 * silence, begin from the same state whatever the voice played before, and print the same every time. */
static size_t effect_note(uint8_t engine, uint8_t id, bool on, bool taken, uint32_t block, float *out, size_t n)
{
    static const float neutral[SC_MACROS] = { 0.3f, 0.25f, 0.0f, 0.0f };
    static union { double d; void *p; uint8_t b[SC_VOICE_STATE_MAX]; } z;
    const sc_engine_api *api = sc_engine_api_get(engine);
    float old[RATE / 400u];
    memset(&z, 0, sizeof z);
    memset(out, 0, n * sizeof *out);
    api->voice_init(z.b, RATE);
    if (taken) { /* the same effect, broken off */
        api->note_on(z.b, id, sc__fx_pitch(id, 5), 60000, neutral);
        if (api->set_hardware)
            api->set_hardware(z.b, on);
        for (int i = 0; i < 20; ++i) {
            memset(old, 0, sizeof old);
            api->render(z.b, old, RATE / 400u);
        }
    }
    api->note_on(z.b, id, sc__fx_pitch(id, 0), 52000, neutral);
    if (api->set_hardware)
        api->set_hardware(z.b, on);
    if (SC_FX_TIMED(id))
        api->set_span(z.b, RATE + 17u);
    for (size_t at = 0; at < n; at += block)
        api->render(z.b, out + at, n - at < block ? (uint32_t)(n - at) : block);
    while (n > 0 && out[n - 1] == 0.0f)
        --n;
    return n; /* silent from here on */
}

static void check_effects(uint8_t engine)
{
    enum { N = 2 * RATE };
    static float a[N], b[N];
    const size_t fade = RATE / 400u;
    int other = 0;
    for (int k = 0; k < SC_FX_PER_ENGINE; ++k) {
        const uint8_t id = sc__fx_of(engine, k);
        const char *name = sc_fx_name(engine, id);
        const size_t last = effect_note(engine, id, true, false, 512, a, N);
        CHECK(buf_finite(a, N) && buf_peak(a, N) > 0.1f && buf_peak(a, N) < 1.6f);
        CHECK_MSG(last < (SC_FX_TIMED(id) ? RATE + 17u : N * 9u / 10u), "%s on %u goes on to %zu", name, engine, last);
        effect_note(engine, id, true, false, 77, b, N);
        CHECK_MSG(!memcmp(a, b, sizeof a), "%s on %u: block size", name, engine);
        effect_note(engine, id, true, true, 512, b, N);
        CHECK_MSG(!memcmp(a + fade, b + fade, (N - fade) * sizeof *a), "%s on %u again on its own voice", name, engine);
        effect_note(engine, id, false, false, 512, b, N);
        other += memcmp(a, b, sizeof a) != 0;
    }
    /* its converter is heard: in all of them on FM, in all but bare pulses and noise on the others. The 8-bit
     * chip has none in the voice, its mixer is behind the seat */
    CHECK_MSG(engine == SC_ENGINE_CHIP ? other == 0 : engine == SC_ENGINE_FM ? other == SC_FX_PER_ENGINE : other >= 4,
              "engine %u: %d effects are different", engine, other);

    sc_song s, off;
    band(&s, 3, engine);
    s.hardware = 1;
    off = s;
    off.hardware = 0;
    static const uint8_t kinds[2] = { SC_SHOTS_EFFECTS, SC_SHOTS_TIMED };
    for (int k = 0; k < 2; ++k) {
        sc_shots_plan q;
        CHECK(sc_shots_plan_make(&s, kinds[k], RATE, &q) && q.hits == (k ? 2u : 6u));
        test_engine t = te_make(RATE, 256u); /* one engine for all three: nothing of a print is left in the next */
        take_buf f[3] = { { NULL, 0, 0 }, { NULL, 0, 0 }, { NULL, 0, 0 } };
        for (int i = 0; i < 3; ++i) {
            const uint64_t n = sc_shots_render(t.e, i == 1 ? &off : &s, kinds[k], collect, &f[i]);
            CHECK(n == f[i].n && n > 0);
        }
        te_free(&t);
        CHECK(f[0].n == q.frames && f[2].n == q.frames);
        CHECK_MSG(SAME(f[0].x, f[2].x, f[0].n), "effects on %u: two prints differ at %zu", engine, first_diff(f[0].x, f[2].x, f[0].n));
        for (uint32_t i = 0; i < q.hits; ++i) { /* each of them, not just the set, has the mode in it */
            const float *x = f[0].x + 2u * i * q.slice_frames, *y = f[1].x + 2u * i * (f[1].n / q.slices);
            CHECK(buf_peak(x, 2u * (size_t)q.slice_frames) > 0.2f && !SAME(x, y, RATE / 4u));
            CHECK(buf_peak(x + 2u * (size_t)(q.slice_frames - 1u), 2u) < 0.001f);
        }
        for (int i = 0; i < 3; ++i)
            free(f[i].x);
    }
}

/* ---- Who is told ------------------------------------------------------------------------------------ */

static char g_log[64]; /* what a pretend engine and character were asked, in order */
static void note_down(char c) { const size_t n = strlen(g_log); if (n + 1 < sizeof g_log) { g_log[n] = c; g_log[n + 1] = 0; } }
static void fake_tell(void *vs, bool on) { (void)vs; note_down(on ? '1' : '0'); }
static void fake_init(void *cs, uint32_t rate) { (void)cs; (void)rate; note_down('i'); }
static void fake_process(void *cs, float *buf, uint32_t n) { (void)cs; (void)buf; (void)n; }

static int on_voices(const sc_engine *e, int seat, bool on)
{
    int n = 0;
    for (int i = 0; i < SC_MAX_VOICES; ++i)
        n += e->pool.voices[i].active && e->pool.voices[i].seat == seat && (e->pool.voices[i].hardware != 0) == on;
    return n;
}

static void check_told(void)
{
    static sc_voice v; /* the call itself, on an engine that listens */
    sc_engine_api api = *sc_engine_api_get(SC_ENGINE_CHIP);
    api.set_hardware = fake_tell;
    v.api = &api;
    sc_voice_set_hardware(&v, true);
    CHECK(v.hardware == 1);
    sc_voice_set_hardware(&v, false);
    CHECK(v.hardware == 0 && !strcmp(g_log, "10"));

    /* every engine: notes of the band, live ones and drum fills know it from their song */
    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        sc_song s, off;
        band(&s, 0, engine);
        off = s;
        s.hardware = 1;
        const bool want = engine != SC_ENGINE_WAVE && engine != SC_ENGINE_SAMPLER && engine != SC_ENGINE_DISC &&
                          engine != SC_ENGINE_CART;
        test_engine t = te_make(RATE, 512u);
        te_post_song(&t, &s);
        te_post(&t, SC_CMD_PLAY);
        te_post_note(&t, SC_CMD_NOTE_ON, SC_SEAT_LEAD, 71, 50000);
        free(te_render(&t, 6000, 64));
        CHECK(on_voices(t.e, SC_SEAT_LEAD, want) > 0 && on_voices(t.e, SC_SEAT_LEAD, !want) == 0);
        CHECK(on_voices(t.e, SC_SEAT_CHORDS, !want) == 0 && on_voices(t.e, SC_SEAT_BASS, !want) == 0);
        CHECK(t.e->mix[0].hardware == want);
        /* the song changes; the held note stays as it began, new ones do not */
        te_post_song(&t, &off);
        free(te_render(&t, (size_t)sc_song_loop_frames(&s, RATE) / 2, 512));
        CHECK(on_voices(t.e, SC_SEAT_LEAD, want) == 1);
        te_post_note(&t, SC_CMD_NOTE_ON, SC_SEAT_LEAD, 76, 50000);
        free(te_render(&t, 512, 512));
        CHECK(on_voices(t.e, SC_SEAT_LEAD, false) >= 1 && t.e->mix[0].hardware == 0);
        te_free(&t);
    }

    /* a character that listens is told once per change, the seat and its side, and is not started anew.
     * With the mode off the seat is spread again, so its side begins (i), and begins untold: off */
    const sc_character_api fake = { "fake", 0, fake_init, fake_process, fake_tell };
    sc_song s, off;
    band(&s, 0, SC_ENGINE_CHIP);
    off = s;
    s.hardware = 1;
    test_engine t = te_make(RATE, 512u);
    te_post_song(&t, &off);
    free(te_render(&t, 512, 512));
    t.e->mix[0].capi = &fake;
    g_log[0] = 0;
    te_post_song(&t, &s);
    free(te_render(&t, 2048, 512));
    CHECK_MSG(!strcmp(g_log, "11"), "told %s", g_log);
    te_post_song(&t, &off);
    free(te_render(&t, 2048, 512));
    CHECK_MSG(!strcmp(g_log, "110i"), "told %s", g_log);
    te_free(&t);
}

int main(int argc, char **argv)
{
    const bool all = argc > 1 && !strcmp(argv[1], "all");
    const int step = all ? 1 : 16;
    g_all = all;
    check_places();
    check_modern(step);
    check_voices();
    check_board();
    check_character(step);
    check_one_side();
    check_mono(step);
    check_echo();
    check_width_change();
    check_loops(step);
    check_sampled();
    check_switch();
    for (int c = 0; c < OLD_CHIPS; ++c) {
        for (int k = all ? 0 : c; k < sc_style_count(); k += all ? 6 : sc_style_count())
            if (g_all || c < 2) /* two chips in the short sweep */
                check_prints(k, k_old[c]);
        if (g_all || c >= 2)
            check_shots(k_old[c]); /* and the other two */
        check_effects(k_old[c]);
    }
    check_told();
    return test_finish("test_hardware");
}
