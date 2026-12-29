/* The chord flowers of the styles: the table, shapes, motion and worlds. Plain C, no SDL. */
#include "flower_world.h"
#include "motion.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int checks, failures;

#define CHECK(c)                                                                  \
    do {                                                                          \
        ++checks;                                                                 \
        if (!(c)) {                                                               \
            ++failures;                                                           \
            printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);          \
        }                                                                         \
    } while (0)

#define PI_F 3.14159265f

static int near(float a, float b, float eps) { return fabsf(a - b) <= eps; }

static int convex(const float *p, int n)
{
    int left = 0, right = 0;
    for (int i = 0; i < n; ++i) {
        const float *a = &p[2 * i], *b = &p[2 * ((i + 1) % n)], *c = &p[2 * ((i + 2) % n)];
        const float t = (b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0]);
        left += t < -0.02f;
        right += t > 0.02f;
    }
    return !left || !right;
}

/* Every look there is; the first is soul's. Returns how many. */
static int looks(const flower_look *out[64], const char *name[64])
{
    int n = 0;
    out[n] = &flower_soul;
    name[n++] = "soul";
    for (int i = 0; i < sc_style_count() && n < 64; ++i)
        if (flower_has_look(i)) {
            out[n] = flower_look_of(i);
            name[n++] = sc_style_id(i);
        }
    return n;
}

static void test_table(void)
{
    const flower_look *k[64];
    const char *name[64];
    static const char *const first[] = { "metal", "reggae", "classical", "disco", "bluegrass" };
    CHECK(looks(k, name) == 6); /* a row whose style is misspelt would be missing */
    for (int i = 0; i < 5; ++i) {
        int style = -1;
        for (int j = 0; j < sc_style_count(); ++j)
            if (!strcmp(sc_style_id(j), first[i]))
                style = j;
        CHECK(style >= 0 && flower_has_look(style));
    }
    CHECK(flower_look_of(-1) == &flower_soul && flower_look_of(9999) == &flower_soul);
    for (int i = 0; i < sc_style_count(); ++i)
        if (!strcmp(sc_style_id(i), "soul"))
            CHECK(flower_look_of(i) == &flower_soul);
    for (int i = 1; i < looks(k, name); ++i) {
        CHECK(k[i]->outline < PETAL_OUTLINES && k[i]->far < SIGHT_KINDS && k[i]->near < SIGHT_KINDS && k[i]->weather < WEATHER_KINDS);
        CHECK(k[i]->length >= 0.8f && k[i]->length <= 1.2f && k[i]->width >= 0.4f && k[i]->width <= 1.5f);
        CHECK(k[i]->arc == 360 || (k[i]->arc >= 150 && k[i]->arc <= 300) || (k[i]->arc <= -150 && k[i]->arc >= -300));
        CHECK(k[i]->arc == 360 || k[i]->turn_how == TURN_ROCK); /* a fan may only rock */
        CHECK(k[i]->turn_how != TURN_COUNT);                    /* the loop would not close */
        CHECK(k[i]->centre_r >= 14.0f && k[i]->centre_r <= 32.0f && k[i]->swell <= 0.18f);
        CHECK(k[i]->place == PLACE_CHIP || world_luminance(k[i]->night) <= 0.03f);
    }
}

static void test_petals(void)
{
    float p[2 * PETAL_PTS];
    for (int o = 0; o < PETAL_OUTLINES; ++o)
        for (int lean = -30; lean <= 30; lean += 10)
            for (int a = 0; a < 12; ++a) {
                flower_petal(o, 320.0f, 208.0f, 0.55f * (float)a, 28.0f, 100.0f, 34.0f, (float)lean * PI_F / 180.0f, p);
                CHECK(convex(p, PETAL_PTS));
                for (int i = 0; i < PETAL_PTS; ++i) { /* no two points in one place */
                    const int j = (i + 1) % PETAL_PTS;
                    CHECK(fabsf(p[2 * i] - p[2 * j]) + fabsf(p[2 * i + 1] - p[2 * j + 1]) > 0.2f);
                }
            }
    /* the first flower's petal, to the last bit */
    static const float at[7] = { 0.0f, 0.18f, 0.42f, 0.64f, 0.82f, 0.94f, 1.0f };
    static const float wide[7] = { 0.42f, 0.70f, 0.94f, 1.0f, 0.86f, 0.58f, 0.26f };
    const float dx = sinf(0.7f), dy = -cosf(0.7f);
    flower_petal(PETAL_SPOON, 320.0f, 208.0f, 0.7f, 28.0f, 111.3f, 35.0f, 0.0f, p);
    for (int i = 0; i < 7; ++i) {
        const float r = 28.0f + (111.3f - 28.0f) * at[i], w = 35.0f * wide[i];
        CHECK(near(p[2 * i], 320.0f + dx * r - dy * w, 1e-4f) && near(p[2 * i + 1], 208.0f + dy * r + dx * w, 1e-4f));
        CHECK(near(p[2 * (13 - i)], 320.0f + dx * r + dy * w, 1e-4f) && near(p[2 * (13 - i) + 1], 208.0f + dy * r - dx * w, 1e-4f));
    }
}

static float turned(float a)
{
    while (a < 0.0f) a += 2.0f * PI_F;
    while (a >= 2.0f * PI_F) a -= 2.0f * PI_F;
    return a;
}

static void test_arrangement(void)
{
    const flower_look *k[64];
    const char *name[64];
    const int count = looks(k, name);
    for (int c = 0; c < count; ++c)
        for (int n = 1; n <= SC_MAX_CHORD_NOTES; ++n) {
            CHECK(flower_petal_width(k[c], n) >= (n > 5 ? 11.0f : 13.0f));
            /* stated tones stand apart, and every one of them has a place */
            for (int i = 0; i < n; ++i)
                for (int j = 0; j < i; ++j) {
                    const float d = turned(flower_angle(k[c], i, n, 0) - flower_angle(k[c], j, n, 0));
                    CHECK(d > 0.4f && d < 2.0f * PI_F - 0.4f);
                }
            /* both petals of every added tone are to be seen: no two in one place */
            for (int added = 1; added <= n; ++added)
                for (int i = 0; i < 2 * n; ++i)
                    for (int j = 0; j < i; ++j) {
                        if (i % n >= added || j % n >= added)
                            continue;
                        const float d = turned(flower_added_angle(k[c], i, n, added) - flower_added_angle(k[c], j, n, added));
                        CHECK(n == 1 || (d > 0.1f && d < 2.0f * PI_F - 0.1f));
                    }
        }
    flower_look fan = flower_soul;
    fan.arc = 200;
    CHECK(near(flower_angle(&fan, 1, 3, 1), 0.0f, 1e-5f)); /* the root upright, whichever it is */
    CHECK(near(flower_angle(&fan, 0, 3, 1), -flower_angle(&fan, 2, 3, 1), 1e-5f));
    CHECK(near(flower_angle(&fan, 0, 4, 0), -flower_angle(&fan, 1, 4, 0), 1e-5f)); /* even: both sides alike */
    CHECK(flower_drop(&fan) > 0.0f);
    fan.arc = -170;
    CHECK(near(flower_angle(&fan, 0, 3, 0), PI_F, 1e-5f) && flower_drop(&fan) < 0.0f);
    CHECK(flower_pair(&fan, 0, 4, 0) == 0 && flower_pair(&fan, 1, 4, 0) == 1 && flower_pair(&fan, 2, 4, 0) == 1);
    CHECK(flower_pair(&flower_soul, 3, 4, 0) == 1 && flower_pair(&flower_soul, 2, 4, 0) == 2);
}

static void test_motion(void)
{
    const flower_look *k[64];
    const char *name[64];
    const int count = looks(k, name);
    static stage_model m;
    stage_init(&m);
    for (int c = 0; c < count; ++c) {
        petal_answer a;
        petal_way w;
        flower_answer(k[c], 0.0, &a);
        CHECK(a.longer == 0.0f && a.wider == 1.0f && a.lean == 0.0f);
        flower_answer(k[c], 1.0, &a);
        CHECK(a.longer > 3.0f || a.wider > 1.1f || fabsf(a.lean) > 0.05f); /* a hit is seen */
        for (int u = 0; u <= 20; ++u) {
            flower_answer(k[c], 0.05 * u, &a);
            if (c) /* within its circle */
                CHECK((flower_longest(k[c]) + a.longer) * (1.0f + k[c]->swell) <= FLOWER_REACH + 0.01f);
        }
        for (int n = 2; n <= SC_MAX_CHORD_NOTES; ++n)
            for (int i = 0; i < n; ++i) {
                flower_open(k[c], i, n, 0, 0.0, &w);
                CHECK(w.u == 0.0f);
                flower_open(k[c], i, n, 0, 1e9, &w);
                CHECK(near(w.u, 1.0f, 1e-5f) && near(w.twist, 0.0f, 1e-5f) && near(w.sink, 0.0f, 1e-5f));
                flower_open(k[c], i, n, 0, 60.0 + 30.0 * i + 160.0, &w);
                CHECK(k[c]->open == OPEN_PAIRS || w.u > 0.9f);
            }
        CHECK(flower_fold_ms(k[c]) <= T_XL);
        /* the end of an eight-bar loop is where it began */
        flower_time t = { 0.0, 500.0, 0.0, 0.0, 0.5, 0, 1, &m }, e = t;
        e.at = 32.0;
        CHECK(near(flower_turn(k[c], &t, 0.0), flower_turn(k[c], &e, 0.0), 1e-4f));
    }
    /* the first flower: as it was */
    petal_way w;
    for (int i = 0; i < 6; ++i)
        for (double x = 0.0; x < 500.0; x += 7.0) {
            flower_open(&flower_soul, i, 6, 0, x, &w);
            CHECK(w.u == (float)stage_petal_open(i, x));
        }

    flower_look p = flower_soul;
    flower_time t = { 0.0, 500.0, 0.0, 0.0, 0.66, 0, 1, &m };
    static const struct { uint8_t pulse; double at; } on[] = {
        { PULSE_BACKBEAT, 1.0 }, { PULSE_BACKBEAT, 3.0 }, { PULSE_OFFBEAT, 0.66 }, { PULSE_OFFBEAT, 5.66 }, { PULSE_HALF, 2.0 }, { PULSE_HALF, 6.0 }
    };
    for (size_t i = 0; i < sizeof on / sizeof on[0]; ++i) {
        p.pulse = on[i].pulse;
        t.at = on[i].at + 0.001;
        CHECK(flower_pulse(&p, &t) > 0.98);
        t.at = on[i].at + 0.6;
        CHECK(flower_pulse(&p, &t) < 0.2);
    }
    t.playing = 0;
    CHECK(flower_pulse(&p, &t) == 0.0);

    /* a fill draws it in or whirls it round, and lets go afterwards */
    float size, turn;
    t.playing = 1;
    t.now = 1000.0;
    m.fill = 1;
    m.t_fill = 500.0;
    m.fill_hits = 40;
    p.fill = FILL_STRAIN;
    flower_strain(&p, &t, &size, &turn);
    CHECK(near(size, 0.88f, 1e-4f) && turn == 0.0f);
    p.fill = FILL_WHIRL;
    m.fill_hits = 2;
    flower_strain(&p, &t, &size, &turn);
    CHECK(size == 1.0f && near(turn, 30.0f * PI_F / 180.0f, 1e-4f));
    m.fill = 0;
    t.now = 500.0 + T_XL;
    flower_strain(&p, &t, &size, &turn);
    CHECK(size == 1.0f && turn == 0.0f);
}

static void test_worlds(void)
{
    static const int sizes[][2] = { { 640, 480 }, { 720, 480 }, { 720, 720 }, { 960, 540 }, { 1280, 720 } };
    const flower_look *k[64];
    const char *name[64];
    const int count = looks(k, name);
    CHECK(near(world_luminance(0xFFFFFFFFu), 1.0f, 1e-3f) && world_luminance(0xFF000000u) == 0.0f);
    CHECK(world_luminance(world_tone(0xFF101010u, 0xFFFFFFFFu, 1.0f, 0.05f)) <= 0.05f);
    for (int s = 0; s < 5; ++s)
        for (int c = 0; c < count; ++c)
            for (int loud = 0; loud < 2; ++loud) {
                world_piece q[WORLD_PIECES];
                stage_layout l;
                world_view v;
                stage_layout_compute(&l, sizes[s][0], sizes[s][1], 4);
                memset(&v, 0, sizeof v);
                v.w = sizes[s][0];
                v.h = sizes[s][1];
                v.feet = l.feet_y;
                v.cx = l.cx;
                v.cy = l.cy;
                v.scale = l.scale;
                v.at = 3.3;
                v.hue = v.hue_old = 0xFFF4B43Cu;
                v.hit = loud ? 40.0 : 1e9;
                v.bar = v.pulse = loud;
                v.ripple = loud;
                if (loud)
                    v.level.chords = v.level.bass = v.level.drums = v.level.loudest = 1.0f;
                int n = flower_world(k[c], &v, q, WORLD_PIECES);
                CHECK((k[c]->place == PLACE_CHIP) == (n == 0));
                CHECK(n < WORLD_PIECES); /* full would mean that some are missing */
                for (int part = 0; part < 2; ++part) {
                    for (int i = 0; i < n; ++i) {
                        CHECK(q[i].n >= 3 && q[i].n <= WORLD_PTS && convex(q[i].pts, q[i].n));
                        CHECK(world_luminance(q[i].colour) <= world_limit(&v, q[i].pts, q[i].n) + 1e-4f ||
                              q[i].colour == k[c]->night);
                    }
                    n = flower_stem(k[c], &v, l.cx, l.cy + flower_drop(k[c]) * l.scale, q, WORLD_PIECES);
                    CHECK((k[c]->stem == STEM_NONE) == (n == 0));
                }
                for (int i = 0; i < n; ++i) /* a stem passes below the words */
                    for (int j = 0; j < q[i].n && sizes[s][1] < 720; ++j)
                        CHECK(q[i].pts[2 * j] > 230.0f || q[i].pts[2 * j + 1] > 108.0f);
                const int all = flower_world(k[c], &v, q, WORLD_PIECES);
                v.degrade = 1;
                CHECK(flower_world(k[c], &v, q, WORLD_PIECES) <= all);
            }
}

int main(void)
{
    test_table();
    test_petals();
    test_arrangement();
    test_motion();
    test_worlds();
    printf("test_flower: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
