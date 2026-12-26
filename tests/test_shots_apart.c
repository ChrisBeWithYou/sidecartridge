/* One-shots with every sound by itself: each is the beginning of its slice in the sliced print, sample for
 * sample up to its last 10 ms, as loud as there, and nothing worth hearing is cut off; the words that name
 * them are short, plain and one of a kind. */
#include "sc_internal.h"
#include "test_util.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define RATE 44100u
#define FADE 441u

static void band(sc_song *s, const char *style, int engine)
{
    sc_song_demo(s);
    for (int i = 0; i < sc_style_count(); ++i)
        if (!strcmp(sc_style_id(i), style))
            sc_song_apply_style(s, i, 0, 1, true);
    sc_song_set_engine(s, (uint8_t)engine);
    sc_song_compile(s);
}

typedef struct tape {
    float   *x;
    uint64_t n, cap;
    uint32_t begun, of;
    uint64_t from[33];
} tape;

static bool put(void *user, const float *x, uint32_t n)
{
    tape *t = user;
    if (t->n + n > t->cap)
        return false;
    memcpy(t->x + 2u * t->n, x, 2u * n * sizeof *x);
    t->n += n;
    return true;
}

static bool begin(void *user, uint32_t number, uint32_t of)
{
    tape *t = user;
    CHECK(number == t->begun && number < of && of <= 32u);
    t->of = of;
    t->from[t->begun++] = t->n;
    return true;
}

static bool third_no(void *user, uint32_t number, uint32_t of)
{
    return begin(user, number, of) && number < 2u;
}

static void *s_mem;
static size_t s_bytes;

static sc_engine *fresh(void)
{
    const sc_config cfg = { RATE, 512u };
    s_bytes = sc_engine_size(&cfg);
    if (!s_mem)
        s_mem = malloc(s_bytes);
    return sc_engine_init(s_mem, s_bytes, &cfg);
}

static void one(const sc_song *s, uint8_t kind, int noise)
{
    sc_shots_plan p;
    CHECK(sc_shots_plan_make(s, kind, RATE, &p));
    tape all = { malloc((size_t)p.frames * 8u), 0, p.frames, 0, 0, { 0 } };
    tape apart = { malloc((size_t)p.frames * 8u), 0, p.frames, 0, 0, { 0 } };
    CHECK(sc_shots_render(fresh(), s, kind, put, &all) == p.frames);
    const uint64_t got = sc_shots_render_apart(fresh(), s, kind, 0, begin, put, &apart);
    CHECK(got == apart.n && apart.begun == p.hits && apart.of == p.hits);
    apart.from[apart.begun] = apart.n;

    uint32_t slice = 0;
    char words[32][32];
    for (uint32_t i = 0; i < apart.begun; ++i, ++slice) {
        const float *a = apart.x + 2u * apart.from[i];
        const uint64_t len = apart.from[i + 1] - apart.from[i];
        const float *b = all.x + 2u * slice * p.slice_frames;
        for (float peak = 0.0f; !noise && peak == 0.0f; slice += peak == 0.0f) { /* spare slices are silent */
            b = all.x + 2u * slice * p.slice_frames;
            for (uint64_t k = 0; k < 2u * p.slice_frames; ++k)
                peak = fmaxf(peak, fabsf(b[k]));
            if (slice + 1u >= p.slices)
                break;
        }
        CHECK(len > FADE && len <= p.slice_frames);
        /* a slice that is as long as its sound fades sooner than the sound alone does */
        const uint64_t same = len - FADE;
        CHECK(!memcmp(a, b, (size_t)same * 8u));
        CHECK(a[2u * len - 2u] == 0.0f && a[2u * len - 1u] == 0.0f);
        float left = 0.0f;
        for (uint64_t k = 2u * len; k < 2u * p.slice_frames && !noise; ++k)
            left = fmaxf(left, fabsf(b[k]));
        CHECK(left < 0.0002f); /* measured before the last gain, which is at most a little more */

        const int n = sc_shots_word(s, kind, i, 0, words[i], sizeof words[i]);
        CHECK(n > 0 && n == (int)strlen(words[i]));
        for (const char *c = words[i]; *c; ++c)
            CHECK((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '-');
        for (uint32_t k = 0; k < i; ++k)
            CHECK(strcmp(words[k], words[i]));
    }
    CHECK(!sc_shots_word(s, kind, p.hits, 0, words[0], sizeof words[0]) && !words[0][0]);
    tape cut = { apart.x, 0, p.frames, 0, 0, { 0 } };
    (void)sc_shots_render_apart(fresh(), s, kind, 0, third_no, put, &cut);
    CHECK(p.hits < 3u || (cut.begun == 3u && cut.n == apart.from[2])); /* and nothing of the third */
    free(all.x);
    free(apart.x);
}

int main(void)
{
    static sc_song s;
    static const uint8_t kinds[] = { SC_SHOTS_DRUMS, SC_SHOTS_CHORDS, SC_SHOTS_LEAD_NOTES, SC_SHOTS_EFFECTS, SC_SHOTS_TIMED, SC_SHOTS_PERC };
    char w[32];
    for (int e = 0; e < SC_ENGINE_COUNT; ++e)
        for (int how = 0; how < 3; ++how) {
            if (e != SC_ENGINE_CHIP && how != e % 3) /* it takes long under emulation */
                continue;
            band(&s, how == 1 ? "synthwave" : "soul", e);
            if (how == 0)
                sc_song_set_space(&s, 0);
            if (how == 2) {
                s.tape = s.vinyl = 60;
                s.width = 100;
            }
            sc_song_compile(&s);
            for (size_t k = 0; k < sizeof kinds; ++k)
                one(&s, kinds[k], how == 2);
        }

    /* the riser of the 8-bit chip is still loud 5 ms before its end, where a slice is fading: alone it is not */
    band(&s, "soul", SC_ENGINE_CHIP);
    sc_song_set_space(&s, 0);
    sc_song_compile(&s);
    sc_shots_plan p;
    CHECK(sc_shots_plan_make(&s, SC_SHOTS_TIMED, RATE, &p) && p.slice_frames == p.hit_frames);
    tape t = { malloc((size_t)p.frames * 8u), 0, p.frames, 0, 0, { 0 } };
    CHECK(sc_shots_render_apart(fresh(), &s, SC_SHOTS_TIMED, 0, begin, put, &t) == 2u * p.hit_frames); /* a bar each */
    float peak = 0.0f, end[2] = { 0.0f, 0.0f };
    for (int slices = 0; slices < 2; ++slices) {
        t.n = 0;
        t.begun = 0;
        if (slices)
            CHECK(sc_shots_render(fresh(), &s, SC_SHOTS_TIMED, put, &t) == p.frames);
        else
            CHECK(sc_shots_render_apart(fresh(), &s, SC_SHOTS_TIMED, 0, begin, put, &t) == 2u * p.hit_frames);
        for (uint64_t i = 2u * (p.hit_frames - FADE); i < 2u * p.hit_frames; ++i)
            end[slices] = fmaxf(end[slices], fabsf(t.x[i]));
    }
    CHECK(end[0] > 0.5f && end[1] < 0.8f * end[0]);

    /* one note, as loud as a set is */
    t.n = 0;
    t.begun = 0;
    CHECK(sc_shots_render_apart(fresh(), &s, SC_SHOTS_LEAD_NOTES, 60, begin, put, &t) > 0 && t.begun == 1 && t.of == 1);
    peak = 0.0f;
    for (uint64_t i = 0; i < 2u * t.n; ++i)
        peak = fmaxf(peak, fabsf(t.x[i]));
    CHECK(fabsf(peak - 0.6f) < 0.001f);
    free(t.x);

    /* words */
    CHECK(sc_shots_word(&s, SC_SHOTS_LEAD_NOTES, 0, 60, w, sizeof w) == 2 && !strcmp(w, "C4"));
    CHECK(sc_shots_word(&s, SC_SHOTS_LEAD_NOTES, 0, 39, w, sizeof w) == 3 && !strcmp(w, "Eb2"));
    CHECK(sc_shots_word(&s, SC_SHOTS_DRUMS, 13, 0, w, sizeof w) && !strcmp(w, "snare-hard"));
    CHECK(sc_shots_word(&s, SC_SHOTS_PERC, 7, 0, w, sizeof w) && !strcmp(w, "conga-slap"));
    CHECK(sc_shots_word(&s, SC_SHOTS_CHORDS, 1, 0, w, sizeof w) && !strcmp(w, "Fadd9"));
    CHECK(sc_shots_word(&s, SC_SHOTS_CHORDS, 5, 0, w, sizeof w) && !strcmp(w, "Fadd9-stab"));
    CHECK(sc_shots_word(&s, SC_SHOTS_CHORDS, 5, 0, w, 9) == 8 && !strcmp(w, "Fad-stab"));
    CHECK(sc_shots_word(&s, SC_SHOTS_EFFECTS, 4, 0, w, sizeof w) && !strcmp(w, "sparkle"));
    CHECK(sc_shots_word(&s, SC_SHOTS_TIMED, 1, 0, w, sizeof w) && !strcmp(w, "fall"));
    free(s_mem);
    return test_finish("test_shots_apart");
}
