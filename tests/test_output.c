/* The output gain (SC_OUTPUT_GAIN) and what stands behind it: the finished mix is raised by exactly that,
 * noise of tape and record included; past the ceiling the limiter holds it, in hardware mode too, with the
 * stems still adding up and the loop still repeating; one-shots do not get it. */
#include "test_util.h"
#include "band_tables.h"
#include "sc_internal.h"

#define RATE 48000u

static void band(sc_song *s, int style, uint8_t engine, bool hardware, float level)
{
    sc_song_demo(s);
    CHECK(sc_song_apply_style(s, style, 0, SC_TIER_GROOVE, false));
    sc_song_set_engine(s, engine);
    CHECK(sc_song_apply_style_sounds(s, style));
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        s->seats[i].print = 1;
        s->seats[i].level *= level;
    }
    s->hardware = hardware;
    s->chord_count = 2;
    s->tempo_bpm = 160.0f; /* whole frames, so prints keep it */
    sc_song_compile(s);
}

static test_engine playing(const sc_song *s)
{
    test_engine t = te_make(RATE, 512u);
    te_post_song(&t, s);
    te_post(&t, SC_CMD_PLAY);
    return t;
}

/* Frame by frame against the mix the limiter is given, with tape and record at work in it. */
static void check_gain(uint8_t engine, bool hardware)
{
    sc_song s;
    band(&s, SC_BAND_STYLE_reggae, engine, hardware, 0.25f);
    s.tape = s.vinyl = 60;
    test_engine t = playing(&s);
    size_t wrong = 0, heard = 0;
    float out[2];
    for (uint32_t i = 0; i < RATE; ++i) {
        sc_engine_render(t.e, out, 1);
        const float m = t.e->mid_out[0][0], sd = t.e->side_out[0][0] * t.e->width;
        const float l = m * SC_OUTPUT_GAIN + sd * SC_OUTPUT_GAIN, r = m * SC_OUTPUT_GAIN - sd * SC_OUTPUT_GAIN;
        wrong += fabsf(out[0] - l) > 1.0e-6f || fabsf(out[1] - r) > 1.0e-6f;
        heard += out[0] != 0.0f;
    }
    CHECK_MSG(wrong == 0 && heard > RATE / 2, "engine %u: %zu frames are not the mix raised", engine, wrong);
    te_free(&t);
}

typedef struct sheet { float *x; size_t n, cap; } sheet;

static bool take_in(void *user, const float *stereo, uint32_t n)
{
    sheet *s = user;
    if (s->n + n > s->cap)
        return false;
    memcpy(s->x + 2 * s->n, stereo, 2u * n * sizeof(float));
    s->n += n;
    return true;
}

static sheet print(const sc_song *s, uint8_t stem)
{
    sc_print p;
    sc_print_plan plan;
    sc_print_default(&p);
    p.stem = stem;
    CHECK(sc_print_plan_make(s, &p, RATE, &plan));
    sheet out = { malloc((size_t)plan.frames * 2u * sizeof(float)), 0, (size_t)plan.frames };
    if (!out.x)
        exit(2);
    test_engine t = te_make(RATE, 512u);
    CHECK(sc_print_render(t.e, s, &p, take_in, &out) == plan.frames);
    te_free(&t);
    return out;
}

/* Loud enough that the limiter works all the time. */
static void check_loud(uint8_t engine, bool hardware)
{
    sc_song s, flat;
    band(&s, SC_BAND_STYLE_funk, engine, hardware, 3.0f);
    flat = s;
    flat.width = 0;
    const size_t L = (size_t)sc_song_loop_frames(&s, RATE);
    test_engine t = playing(&s), u = playing(&s), v = playing(&flat);
    float *a = te_render(&t, 3 * L, 512), *b = te_render(&u, 3 * L, 61), *mono = te_render(&v, L, 256);
    CHECK_MSG(buf_finite(a, 6 * L) && buf_peak(a, 6 * L) <= 0.95f && buf_peak(a, 6 * L) > 0.94f,
              "engine %u: peak %.4f", engine, (double)buf_peak(a, 6 * L));
    CHECK_MSG(!memcmp(a, b, 6 * L * sizeof(float)), "engine %u: depends on the block size", engine);
    CHECK_MSG(!memcmp(a + 2 * L, a + 4 * L, 2 * L * sizeof(float)), "engine %u: the passes differ", engine);
    float off = 0.0f;
    for (size_t i = 0; i < L; ++i)
        off = fmaxf(off, fabsf(0.5f * (a[2 * i] + a[2 * i + 1]) - mono[2 * i]));
    CHECK_MSG(off < 1.0e-6f, "engine %u: the mono sum is off by %g", engine, (double)off);
    free(a);
    free(b);
    free(mono);
    te_free(&t);
    te_free(&u);
    te_free(&v);

    sheet mix = print(&s, 0);
    float *sum = calloc(2 * mix.n, sizeof(float));
    if (!sum)
        exit(2);
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        if (!s.seats[i].enabled)
            continue;
        sheet one = print(&s, (uint8_t)(1u << i));
        CHECK(one.n == mix.n);
        for (size_t k = 0; k < 2 * mix.n; ++k)
            sum[k] += one.x[k];
        free(one.x);
    }
    off = 0.0f;
    for (size_t k = 0; k < 2 * mix.n; ++k)
        off = fmaxf(off, fabsf(sum[k] - mix.x[k]));
    CHECK_MSG(off < 2.0e-5f, "engine %u: the stems miss the mix by %g", engine, (double)off);
    free(sum);
    free(mix.x);
}

/* A band held at mono by a drum is wide again soon: to a third of what was held back in 30 ms. */
static void check_width_back(void)
{
    sc_song s;
    band(&s, SC_BAND_STYLE_funk, SC_ENGINE_CHIP, false, 0.05f);
    test_engine t = playing(&s);
    free(te_render(&t, 4800, 480));
    t.e->lim_narrow = 1.0f;
    free(te_render(&t, RATE * 3 / 100, 160));
    CHECK_MSG(fabsf(t.e->lim_narrow - 0.368f) < 0.01f, "%.3f is still held back", (double)t.e->lim_narrow);
    te_free(&t);
}

/* A slice's last chunk is a whole one, so its last frame is that of the mix as well. */
typedef struct shot_look { sc_engine *e; size_t same, other; } shot_look;

static bool compare(void *user, const float *stereo, uint32_t n)
{
    shot_look *k = user;
    if (n == SC_CHUNK && stereo[2 * (n - 1)] != 0.0f) {
        if (stereo[2 * (n - 1)] == k->e->mid_out[0][n - 1])
            k->same++;
        else
            k->other++; /* the fade at the end */
    }
    return true;
}

static void check_shots(uint8_t engine)
{
    sc_song s;
    band(&s, SC_BAND_STYLE_funk, engine, false, 1.0f);
    s.width = 0;
    s.space = -100;
    test_engine t = te_make(RATE, 512u);
    shot_look k = { t.e, 0, 0 };
    CHECK(sc_shots_render(t.e, &s, SC_SHOTS_DRUMS, compare, &k) > 0);
    CHECK_MSG(k.same > 200 && k.other <= 32, "engine %u: %zu blocks as mixed, %zu not", engine, k.same, k.other);
    te_free(&t);
}

int main(void)
{
    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        for (int hw = 0; hw < 2; ++hw) {
            check_gain(engine, hw != 0);
            check_loud(engine, hw != 0);
        }
        check_shots(engine);
    }
    check_width_back();
    return test_finish("test_output");
}
