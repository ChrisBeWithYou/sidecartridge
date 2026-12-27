/* Dynamics: how hard the pitched seats strike their notes. `test_band_dynamics list` prints what every
 * role plays with in ten styles, written and played. */
#include "test_util.h"
#include "sc_internal.h"

#define RATE 48000u
#define CAP 8192
#define BAR SC_TICKS_PER_BAR_44

static sc_band_plan g_plan;
typedef struct part { sc_note v[CAP]; int n; } part;
static part g_flat, g_played, g_other;

static void collect(const sc_song *s, int seat, part *out)
{
    sc_band_plan_build(&g_plan, s);
    out->n = 0;
    for (int64_t t = 0; t < g_plan.tl.total_ticks; t += SC_TICKS_PER_16)
        out->n += sc_band_seat_notes(&g_plan, s, seat, t, t + SC_TICKS_PER_16, RATE, out->v + out->n, CAP - out->n);
    CHECK(out->n < CAP);
}

static void band(sc_song *s, int style, int feel, int tier, uint32_t take)
{
    sc_song_demo(s);
    CHECK(sc_song_apply_style(s, style, feel, tier, true));
    for (int p = 0; p < SC_MAX_SEATS; ++p)
        s->seats[p].take_seed ^= take * 0x9e3779b9u;
    sc_song_compile(s);
}

static sc_song flat(const sc_song *s)
{
    sc_song f = *s;
    for (int p = 0; p < SC_MAX_SEATS; ++p)
        f.seats[p].feel.accent_shape = SC_ACCENT_FLAT;
    return f;
}

static bool pitched(const sc_song *s, int p)
{
    return s->seats[p].enabled && s->seats[p].feel.pattern && s->seats[p].role != SC_SEAT_DRUMS &&
           s->seats[p].role != SC_SEAT_LEAD;
}

/* One note at a time: a long one is more of it. Chords are counted by their strokes. */
static bool by_length(const sc_song *s, int p) { return s->seats[p].role == SC_SEAT_BASS; }

typedef struct spread { int distinct, lo, hi, p10, p90; double power; } spread;

static int by_size(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }

/* How many strengths, in steps of 1 % of full scale. */
static spread measure(const part *x, bool by_length)
{
    double sum = 0.0;
    static int v[CAP];
    spread s = { 0, 0, 0, 0, 0, 0.0 };
    bool seen[101] = { false };
    for (int i = 0; i < x->n; ++i) {
        v[i] = x->v[i].velocity;
        const double held = by_length ? x->v[i].length_ticks : 1.0;
        s.power += (double)v[i] * v[i] * held;
        sum += held;
        const int step = (v[i] * 100 + 32767) / 65535;
        s.distinct += !seen[step];
        seen[step] = true;
    }
    if (x->n == 0)
        return s;
    s.power /= sum;
    qsort(v, (size_t)x->n, sizeof v[0], by_size);
    s.lo = v[0];
    s.hi = v[x->n - 1];
    s.p10 = v[x->n / 10];
    s.p90 = v[x->n - 1 - x->n / 10];
    return s;
}

static double db(double hi, double lo) { return 20.0 * log10(hi / lo); }

static void list(void)
{
    static const char *const role[] = { "chords", "bass", "arp", "lead", "section", "drums" };
    static const int style[] = { SC_BAND_STYLE_soul, SC_BAND_STYLE_rnb, SC_BAND_STYLE_jazz, SC_BAND_STYLE_funk,
                                 SC_BAND_STYLE_house, SC_BAND_STYLE_rock, SC_BAND_STYLE_latin, SC_BAND_STYLE_reggae,
                                 SC_BAND_STYLE_classical, SC_BAND_STYLE_techno, SC_BAND_STYLE_pop,
                                 SC_BAND_STYLE_afropop };
    printf("%-10s %-8s %5s | %-26s | %-26s | power\n", "style", "seat", "notes", "written: distinct lo-hi dB",
           "played: distinct lo-hi dB");
    for (size_t k = 0; k < sizeof style / sizeof style[0]; ++k) {
        sc_song s, f;
        band(&s, style[k], -1, 1, 0);
        f = flat(&s);
        for (int p = 0; p < SC_MAX_SEATS; ++p) {
            if (!s.seats[p].enabled || !s.seats[p].feel.pattern)
                continue;
            collect(&f, p, &g_flat);
            collect(&s, p, &g_played);
            const spread a = measure(&g_flat, by_length(&s, p)), b = measure(&g_played, by_length(&s, p));
            printf("%-10s %-8s %5d | %3d  %3d-%3d %%  %4.1f (%4.1f) | %3d  %3d-%3d %%  %4.1f (%4.1f) | %+.2f dB\n",
                   sc_style_id(style[k]), role[s.seats[p].role], g_flat.n, a.distinct, a.lo * 100 / 65535,
                   a.hi * 100 / 65535, db(a.hi, a.lo), db(a.p90, a.p10), b.distinct, b.lo * 100 / 65535,
                   b.hi * 100 / 65535, db(b.hi, b.lo), db(b.p90, b.p10), 10.0 * log10(b.power / a.power));
        }
    }
}

/* Every style in every feel and tier: only the strengths change, there are many more of them, and the
 * part is as loud as it was. */
static void test_every_style(void)
{
    double worst = 0.0;
    int parts = 0, rich = 0;
    for (int k = 0; k < sc_style_count(); ++k)
        for (int feel = 0; feel < sc_style_feel_count(k); ++feel)
            for (int tier = 0; tier < SC_TIER_COUNT; ++tier) {
                sc_song s, f;
                band(&s, k, feel, tier, (uint32_t)(k + feel));
                f = flat(&s);
                for (int p = 0; p < SC_MAX_SEATS; ++p) {
                    if (!pitched(&s, p))
                        continue;
                    CHECK_MSG(s.seats[p].feel.accent_shape > SC_ACCENT_FLAT && s.seats[p].feel.accent_shape < SC_ACCENT_COUNT,
                              "%s has no manner", sc_style_id(k));
                    collect(&f, p, &g_flat);
                    collect(&s, p, &g_played);
                    CHECK(g_flat.n == g_played.n);
                    for (int i = 0; i < g_flat.n && i < g_played.n; ++i) {
                        sc_note a = g_flat.v[i];
                        CHECK(g_played.v[i].velocity > 0);
                        a.velocity = g_played.v[i].velocity;
                        CHECK(!memcmp(&a, &g_played.v[i], sizeof a));
                    }
                    if (g_flat.n == 0)
                        continue;
                    const spread a = measure(&g_flat, by_length(&s, p)), b = measure(&g_played, by_length(&s, p));
                    const double off = 10.0 * log10(b.power / a.power);
                    worst = fabs(off) > fabs(worst) ? off : worst;
                    CHECK_MSG(fabs(off) < 1.2, "%s feel %d tier %d seat %d: %+.2f dB", sc_style_id(k), feel, tier, p, off);
                    if (s.seats[p].feel.accent_shape != SC_ACCENT_MACHINE && g_flat.n >= 24) {
                        ++parts;
                        rich += b.distinct >= 12 && b.distinct >= 2 * a.distinct;
                    }
                }
            }
    printf("%d of %d parts of 24 notes and more have twelve strengths and twice as many as are written; power at most %+.2f dB off\n",
           rich, parts, worst);
    CHECK(rich * 100 >= parts * 95);
}

/* The top of a chord over what is between, a written ghost note under everything, a machine without a hand. */
static void test_rules(void)
{
    sc_song s;
    band(&s, SC_BAND_STYLE_soul, 0, 1, 3);
    collect(&s, SC_SEAT_CHORDS, &g_played);
    int inner = 0;
    for (int i = 0; i < g_played.n; ++i) {
        const sc_note *n = &g_played.v[i];
        if (n->voice_index == 0 || n->voice_index + 1 >= n->voice_count)
            continue;
        ++inner;
        const sc_note *top = n + (n->voice_count - 1 - n->voice_index);
        CHECK(top->velocity > n->velocity);
    }
    CHECK(inner > 10);

    int ghosts = 0;
    for (int k = 0; k < sc_style_count(); ++k) {
        band(&s, k, 0, 1, 1);
        if (s.seats[SC_SEAT_BASS].role != SC_SEAT_BASS || !pitched(&s, SC_SEAT_BASS))
            continue;
        collect(&s, SC_SEAT_BASS, &g_played);
        int ghost = 0, plain = 65535;
        for (int i = 0; i < g_played.n; ++i) {
            const int v = g_played.v[i].velocity;
            if (g_played.v[i].accent == 0) {
                ghost = v > ghost ? v : ghost;
                ++ghosts;
            } else {
                plain = v < plain ? v : plain;
            }
        }
        CHECK_MSG(ghost < plain, "%s: a ghost note at %d, a plain one at %d", sc_style_id(k), ghost, plain);
    }
    CHECK(ghosts > 0);

    /* another take of a machine is played the same where it has the same notes */
    band(&s, SC_BAND_STYLE_techno, 0, 1, 0);
    s.seats[SC_SEAT_BASS].feel.pattern = SC_BAND_BASS_root_pump + 1;
    collect(&s, SC_SEAT_BASS, &g_played);
    s.seats[SC_SEAT_BASS].take_seed ^= 1u; /* a home take too */
    collect(&s, SC_SEAT_BASS, &g_other);
    CHECK(g_played.n == g_other.n);
    for (int i = 0; i < g_played.n && i < g_other.n; ++i)
        CHECK(g_played.v[i].velocity == g_other.v[i].velocity);
}

/* The phrase: up over two bars and further over four, down again on the next; a bar alone stands still. */
static void test_phrase(void)
{
    static const int bars[] = { 1, 2, 3, 4, 5, 6, 8, 16, 32 };
    for (int shape = SC_ACCENT_STEADY; shape < SC_ACCENT_COUNT; ++shape)
        for (size_t k = 0; k < sizeof bars / sizeof bars[0]; ++k) {
            sc_band_dynamics d;
            memset(&d, 0, sizeof d);
            d.shape = (uint8_t)shape;
            d.depth = 100;
            d.total = bars[k] * BAR;
            const int last = sc_band_dynamics_phrase(&d, d.total - 1), first = sc_band_dynamics_phrase(&d, 0);
            CHECK(bars[k] == 1 ? last == 1000 && first == 1000 : bars[k] % 4 == 1 || (last > 1020 && first < 1000));
            if (bars[k] >= 4) {
                CHECK(sc_band_dynamics_phrase(&d, 2 * BAR - 1) > sc_band_dynamics_phrase(&d, 2 * BAR));
                CHECK(sc_band_dynamics_phrase(&d, 4 * BAR - 1) > sc_band_dynamics_phrase(&d, 2 * BAR - 1));
            }
        }
}

/* The tiers stay apart as they were, and a number this version does not know is played as written. */
static void test_meaning(void)
{
    for (int k = 0; k < sc_style_count(); ++k) {
        sc_song s;
        double power[3];
        band(&s, k, 0, 1, 0);
        for (int t = 0; t < 3; ++t) {
            s.seats[SC_SEAT_BASS].feel.busy = (uint8_t)(17 + 33 * t);
            collect(&s, SC_SEAT_BASS, &g_played);
            power[t] = measure(&g_played, true).power;
        }
        CHECK_MSG(g_played.n == 0 || (power[0] < power[1] * 0.80 && power[1] <= power[2] * 1.001),
                  "%s: %.0f %.0f %.0f", sc_style_id(k), sqrt(power[0]), sqrt(power[1]), sqrt(power[2]));
        const sc_song f = flat(&s);
        s.seats[SC_SEAT_BASS].feel.accent_shape = 200;
        collect(&f, SC_SEAT_BASS, &g_flat);
        collect(&s, SC_SEAT_BASS, &g_played);
        CHECK(g_flat.n == g_played.n && !memcmp(g_flat.v, g_played.v, sizeof g_flat.v[0] * (size_t)g_flat.n));
    }
}

/* Share of a note's power above its fourth harmonic, from 0.1 s on, or at its start. */
static double brightness(uint8_t engine, uint8_t role, uint16_t velocity, bool start)
{
    static const float macros[SC_MACROS] = { 0.3f, 0.0f, 0.0f, 0.0f };
    const sc_engine_api *api = sc_engine_api_get(engine);
    union { double d; void *p; uint8_t b[SC_VOICE_STATE_MAX]; } v;
    static float x[RATE / 2];
    const size_t from = start ? RATE / 200 : RATE / 10, n = RATE / 40; /* whole cycles of 200 Hz and up */
    memset(&v, 0, sizeof v);
    memset(x, 0, sizeof x);
    api->voice_init(v.b, RATE);
    api->note_on(v.b, role, 69, velocity, macros);
    api->render(v.b, x, RATE / 2);
    double all = 0.0, low = 0.0;
    for (size_t i = 0; i < n; ++i)
        all += (double)x[from + i] * x[from + i];
    for (int h = 1; h <= 4; ++h) {
        double re = 0.0, im = 0.0;
        for (size_t i = 0; i < n; ++i) {
            const double w = 6.283185307179586 * h * 440.0 * (double)i / RATE;
            re += x[from + i] * cos(w);
            im += x[from + i] * sin(w);
        }
        low += 2.0 * (re * re + im * im) / (double)n;
    }
    return 1.0 - low / all;
}

/* On the engines whose pulses had one sound at every strength a soft note is rounder now, and on the 8-bit
 * one a hard note starts thinner. What is played by hand and the placeholders keep the sound they had. */
static void test_strike(void)
{
    static const uint8_t engine[2] = { SC_ENGINE_CHIP, SC_ENGINE_QUAD };
    for (int k = 0; k < 2; ++k) {
        const double plain = brightness(engine[k], SC_SEAT_ARP, 52000, false);
        const double soft = brightness(engine[k], SC_SEAT_ARP, 24000, false);
        CHECK_MSG(soft < plain * 0.9, "engine %d: soft %.3f, plain %.3f", engine[k], soft, plain);
        CHECK(fabs(brightness(engine[k], SC_SEAT_ARP, 40000, false) - plain) < 0.02);
    }
    const double at_start = brightness(SC_ENGINE_CHIP, SC_SEAT_CHORDS, 65535, true);
    const double after = brightness(SC_ENGINE_CHIP, SC_SEAT_CHORDS, 65535, false);
    CHECK_MSG(at_start > after * 1.1, "hard: %.3f at its start, %.3f after", at_start, after);
    CHECK(fabs(brightness(SC_ENGINE_CHIP, SC_SEAT_CHORDS, 52000, true) - after) < 0.03);
}

/* The placeholder does not read any of it: the demo is the same, sample for sample. */
static void test_placeholder(void)
{
    sc_song s;
    float *b[2];
    size_t frames = 0;
    sc_song_demo(&s);
    for (int pass = 0; pass < 2; ++pass) {
        for (int p = 0; p < SC_MAX_SEATS && pass; ++p) {
            s.seats[p].feel.accent_shape = SC_ACCENT_POCKET;
            s.seats[p].feel.accent_depth = s.seats[p].feel.balance = 100;
        }
        test_engine t = te_make(RATE, 512u);
        te_post_song(&t, &s);
        te_post(&t, SC_CMD_PLAY);
        frames = (size_t)sc_song_loop_frames(&s, RATE);
        b[pass] = te_render(&t, frames, 512);
        te_free(&t);
    }
    CHECK(buf_peak(b[0], 2 * frames) > 0.01f && !memcmp(b[0], b[1], sizeof(float) * 2 * frames));
    free(b[0]);
    free(b[1]);
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "list")) {
        list();
        return 0;
    }
    test_every_style();
    test_rules();
    test_phrase();
    test_meaning();
    test_strike();
    test_placeholder();
    return test_finish("test_band_dynamics");
}
