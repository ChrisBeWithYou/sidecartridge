/* Bass notes that slide: the glide lands on the note, on every engine and every bass sound; the plan knows
 * where the note before was; the note before hands over; and a loop of it repeats to the sample. */
#include "../core/src/sc_internal.h"
#include "band_plan.h"
#include "test_util.h"

#define RATE 48000u
#define SAME(a, b, n) (memcmp((a), (b), (n) * 2 * sizeof(float)) == 0)

typedef union { double align; void *p; uint8_t bytes[SC_VOICE_STATE_MAX]; } state;

static void play(const sc_engine_api *api, uint8_t voice, uint8_t pitch, float semis, uint32_t glide, uint32_t rate,
                 float *out, size_t n, uint32_t block)
{
    static const float macros[SC_MACROS] = { 0.3f, 0.25f, 0.0f, 0.0f };
    state st;
    memset(&st, 0, sizeof st);
    memset(out, 0, n * sizeof *out);
    api->voice_init(st.bytes, rate);
    api->note_on(st.bytes, voice, pitch, 51117u, macros);
    if (api->set_hardware)
        api->set_hardware(st.bytes, false);
    if (glide)
        api->set_glide(st.bytes, semis, glide);
    for (size_t at = 0; at < n;) {
        const uint32_t part = n - at < block ? (uint32_t)(n - at) : block;
        if (!api->render(st.bytes, out + at, part))
            break;
        at += part;
    }
}

/* Cents between what sounds in x[0..n) and hz: the lag of about so many periods where it is most like itself. */
static double cents_off(const float *x, size_t n, uint32_t rate, double hz, double reach, int rounds)
{
    const int from = (int)(rounds * rate / hz * pow(2.0, -reach / 1200.0)),
              to = (int)(rounds * rate / hz * pow(2.0, reach / 1200.0)) + 2;
    double best = -2.0, was[3] = { 0 }, top[3] = { 0 };
    int at = from;
    for (int lag = from; lag <= to; ++lag) {
        double ab = 0.0, aa = 1e-12, bb = 1e-12;
        for (size_t i = 0; i + (size_t)lag < n; ++i) {
            ab += (double)x[i] * x[i + (size_t)lag];
            aa += (double)x[i] * x[i];
            bb += (double)x[i + (size_t)lag] * x[i + (size_t)lag];
        }
        was[0] = was[1];
        was[1] = was[2];
        was[2] = ab / sqrt(aa * bb);
        if (lag >= from + 2 && was[1] > best) {
            best = was[1];
            at = lag - 1;
            memcpy(top, was, sizeof top);
        }
    }
    const double bow = top[0] - 2.0 * top[1] + top[2];
    const double lag = at + (bow < 0.0 ? 0.5 * (top[0] - top[2]) / bow : 0.0);
    return 1200.0 * log2(rounds * rate / hz / lag);
}

/* Every bass sound of an engine: the same note with and without the glide, once the glide is over. */
static void check_landing(int e)
{
    static float with[RATE], without[RATE], again[RATE];
    static const float from[4] = { -12.0f, -3.0f, 7.0f, 23.0f };
    static const uint32_t rates[3] = { 32000, 44100, 48000 };
    const sc_engine_api *api = sc_engine_api_get((uint8_t)e);
    CHECK(api->set_glide != NULL);
    int sounds = 0;
    double most = 0.0;
    for (int voice = 1; voice < 64; ++voice) {
        if (voice != SC_SEAT_BASS && (voice < 16 || sc_voice_family_of((uint8_t)voice) != SC_FAMILY_BASS ||
                                      !sc_voice_name((uint8_t)e, (uint8_t)voice)))
            continue;
        ++sounds;
        for (int k = 0; k < 4; ++k) {
            const uint32_t rate = rates[(voice + k) % 3], glide = rate / 8;
            const uint8_t pitch = 45;
            const double hz = 110.0;
            play(api, (uint8_t)voice, pitch, from[k], glide, rate, with, rate, 256);
            play(api, (uint8_t)voice, pitch, from[k], glide, rate, again, rate, 77);
            CHECK_MSG(!memcmp(with, again, rate * sizeof *with), "engine %d voice %d: block size", e, voice);
            play(api, (uint8_t)voice, pitch, 0.0f, 0, rate, without, rate, 256);
            CHECK(memcmp(with, without, glide * sizeof *with) != 0);
            CHECK(buf_finite(with, rate));
            const size_t at = glide + rate / 100u, n = rate / 5u;
            if (buf_peak(without + at, n) < 0.004f)
                continue; /* a pluck that is over by then */
            const double a = cents_off(with + at, n, rate, hz, 130.0, 8), b = cents_off(without + at, n, rate, hz, 130.0, 8);
            CHECK_MSG(fabs(a - b) < 4.0, "engine %d voice %d from %+.0f: lands %.1f cents off, %.1f without", e, voice,
                      (double)from[k], a, b);
            most = fmax(most, fabs(a - b));
        }
    }
    CHECK(sounds >= 3);
    /* half way through it is half way there: the role's own bass, an octave in half a second */
    play(api, SC_SEAT_BASS, 45, -12.0f, RATE / 2u, RATE, with, RATE, 256);
    const double mid = cents_off(with + RATE / 4u - RATE / 50u, RATE / 25u, RATE, 110.0 * pow(2.0, -0.5), 200.0, 2);
    CHECK_MSG(fabs(mid) < 60.0, "engine %d: %.0f cents from the middle", e, mid);
    printf("glides on %s: %d bass sounds, at most %.2f cents off\n", api->name, sounds, most);
}

/* ---- The plan ---------------------------------------------------------------------------- */

static void band(sc_song *s, int figure, uint8_t engine, int busy)
{
    sc_song_demo(s);
    sc_song_apply_style(s, SC_BAND_STYLE_soul, 0, SC_TIER_GROOVE, false);
    s->seats[SC_SEAT_ARP].enabled = 0;
    sc_song_set_engine(s, engine);
    s->seats[SC_SEAT_BASS].feel.pattern = (uint8_t)(figure + 1);
    s->seats[SC_SEAT_BASS].feel.busy = (uint8_t)busy;
    s->tempo_bpm = 120.0f;
    sc_song_compile(s);
}

static int notes_of(const sc_song *s, sc_note *n, int max)
{
    static sc_band_plan plan;
    sc_band_plan_build(&plan, s);
    int k = 0;
    for (int64_t t = 0; t < plan.tl.total_ticks; t += SC_TICKS_PER_16)
        k += sc_band_seat_notes(&plan, s, SC_SEAT_BASS, t, t + SC_TICKS_PER_16, RATE, n + k, max - k);
    return k;
}

static void check_plan(void)
{
    static sc_song s;
    static sc_note n[SC_BAND_BASS_MAX_NOTES];
    const int figures[3] = { SC_BAND_BASS_sample_glide_sub, SC_BAND_BASS_sample_scoop,
                             SC_BAND_BASS_sample_glide_crowd };
    for (int f = 0; f < 3; ++f)
        for (uint32_t take = 0; take < 4; ++take) {
            band(&s, figures[f], SC_ENGINE_FM, 50);
            sc_song_set_take(&s, take);
            sc_song_compile(&s);
            const int count = notes_of(&s, n, SC_BAND_BASS_MAX_NOTES);
            const int64_t loop = (int64_t)s.chord_count * SC_TICKS_PER_BAR_44;
            int slides = 0;
            CHECK(count > 4);
            for (int i = 0; i < count; ++i) {
                const sc_note *was = &n[(i + count - 1) % count];
                CHECK((n[i].glide_ticks == 0) == (n[i].glide_semis == 0) && n[i].glide_ticks <= n[i].length_ticks);
                CHECK(!(n[i].flags & SC_NOTE_LEGATO) || n[i].glide_ticks > 0);
                if (n[i].flags & SC_NOTE_LEGATO) { /* from where the note before was, which reaches it */
                    CHECK(n[i].glide_semis == was->pitch - n[i].pitch);
                    int64_t gap = (n[i].tick - was->tick - was->length_ticks + loop) % loop;
                    CHECK_MSG(gap <= SC_TICKS_PER_16 / 4 && (was->flags & SC_NOTE_FULL), "%d ticks between", (int)gap);
                } else if (n[i].glide_ticks) {
                    CHECK(f == 1 && n[i].glide_semis >= -3 && n[i].glide_semis <= -1);
                }
                slides += n[i].glide_ticks > 0;
            }
            CHECK_MSG(slides > 0, "figure %d take %u has no slide", f, (unsigned)take);
        }
    /* a bare bass holds roots and slides nowhere; figures without slides have none */
    for (int f = 0; f < SC_BAND_BASS_COUNT; ++f) {
        bool slides = f == figures[0] || f == figures[1] || f == figures[2];
        for (int i = 0; i < sc_band_bass_figures[f].steps; ++i)
            slides |= sc_band_bass_slides[sc_band_bass_figures[f].offset + i].len > 0;
        band(&s, f, SC_ENGINE_FM, slides ? SC_BUSY_BARE : 50);
        const int count = notes_of(&s, n, SC_BAND_BASS_MAX_NOTES);
        for (int i = 0; i < count; ++i)
            CHECK(!n[i].glide_ticks && !n[i].glide_semis && !(n[i].flags & SC_NOTE_LEGATO));
    }
    /* two notes that begin and end a gap: nothing to slide from after more than a beat */
    sc_band_bass_plan p;
    for (int gap = 0; gap < 3; ++gap) {
        memset(&p, 0, sizeof p);
        p.count = 2;
        p.note[0] = (sc_band_bass_note){ .tick = 0, .length = 480, .pitch = 40, .tier = 1 };
        p.note[1] = (sc_band_bass_note){ .tick = 480 + (gap == 0 ? 200 : gap == 1 ? 700 : 1000), .length = 240, .pitch = 35,
                                         .tier = 1, .slide = SC_BAND_SLIDE_PREV, .slide_len = 4 };
        sc_band_bass_join(&p, 4 * SC_TICKS_PER_BAR_44);
        CHECK(p.note[1].slide == (gap < 2 ? 5 : 0) && p.note[1].joins == (gap < 2) && p.note[1].slide_len == (gap < 2 ? 4 : 0));
        CHECK(p.note[0].length == (gap == 0 ? 680 : 480));
    }
}

/* ---- In the band --------------------------------------------------------------------------- */

static float *sound(const sc_song *s, size_t frames, uint32_t block, int *bass_voices)
{
    test_engine t = te_make(RATE, 512);
    te_post_song(&t, s);
    te_post(&t, SC_CMD_PLAY);
    float *x = malloc(frames * 2 * sizeof *x);
    if (!x) exit(2);
    for (size_t at = 0; at < frames; at += block) {
        const uint32_t n = frames - at < block ? (uint32_t)(frames - at) : block;
        sc_engine_render(t.e, x + 2 * at, n);
        int k = 0;
        for (int i = 0; i < SC_MAX_VOICES; ++i)
            k += t.e->pool.voices[i].active && t.e->pool.voices[i].seat == SC_SEAT_BASS && !t.e->pool.voices[i].released;
        if (bass_voices && k > *bass_voices)
            *bass_voices = k;
    }
    te_free(&t);
    return x;
}

static void check_band(int e)
{
    static sc_song s;
    const int figures[3] = { SC_BAND_BASS_sample_glide_sub, SC_BAND_BASS_sample_scoop,
                             SC_BAND_BASS_sample_glide_crowd };
    for (int f = 0; f < 3; ++f)
        for (int hw = 0; hw < 2; ++hw) {
            band(&s, figures[f], (uint8_t)e, 50);
            s.hardware = (uint8_t)hw;
            for (int i = 0; i < SC_MAX_SEATS; ++i)
                s.seats[i].muted = i != SC_SEAT_BASS;
            sc_song_compile(&s);
            const size_t L = (size_t)sc_song_loop_frames(&s, RATE);
            int held = 0;
            float *a = sound(&s, 3 * L, 256, f == 1 ? NULL : &held), *b = sound(&s, 3 * L, 77, NULL);
            CHECK_MSG(SAME(a, b, 3 * L), "engine %d figure %d: the block size matters", e, f);
            CHECK_MSG(SAME(a + 2 * L, a + 4 * L, L), "engine %d figure %d: loops differ", e, f);
            CHECK(buf_peak(a, 6 * L) > 0.01f && buf_finite(a, 6 * L));
            CHECK_MSG(held <= 2, "engine %d figure %d: %d bass notes held", e, f, held);
            free(a);
            free(b);
        }
}

/* The note before is gone 8 ms after the next has begun, and does not stop with a jump. */
static void check_hand_over(int e)
{
    sc_voice_pool *p = calloc(1, sizeof *p);
    sc_patch patch;
    static float x[4800];
    if (!p) exit(2);
    memset(&patch, 0, sizeof patch);
    patch.engine = (uint8_t)e;
    p->sample_rate = RATE;
    sc_voice *v = sc_voice_start(p, &patch, 1, SC_SEAT_BASS, 2, 40, 50000, INT64_MAX, false, 0);
    sc_voice *live = sc_voice_start(p, &patch, 1, SC_SEAT_BASS, 4, 47, 50000, INT64_MAX, true, 0);
    sc_voice *other = sc_voice_start(p, &patch, 2, SC_SEAT_BASS, 2, 52, 50000, INT64_MAX, false, 0);
    CHECK(v->api->render(v->state.bytes, x, 4800));
    sc_voice_hand_over(p, 1);
    CHECK(v->released && v->fade_len == RATE / 125u && v->fade_left == v->fade_len);
    CHECK(!live->released && !other->released);
    free(p);
}

int main(void)
{
    check_plan();
    for (int e = 0; e < SC_ENGINE_COUNT; ++e) {
        check_landing(e);
        check_band(e);
        check_hand_over(e);
    }
    return test_finish("test_glide");
}
