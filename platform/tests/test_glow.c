/* The glow material's geometry: rounded outlines, moved outlines, waves. Plain C, no SDL. */
#include "glow_shape.h"

#include <math.h>
#include <stdio.h>

static int checks, failures;

#define CHECK(c)                                                                  \
    do {                                                                          \
        ++checks;                                                                 \
        if (!(c)) {                                                               \
            ++failures;                                                           \
            printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);          \
        }                                                                         \
    } while (0)

static int approx(float a, float b, float eps) { return fabsf(a - b) <= eps; }

static float area(const float *p, int n)
{
    float s = 0.0f;
    for (int i = 0, j = n - 1; i < n; j = i++)
        s += p[2 * j] * p[2 * i + 1] - p[2 * i] * p[2 * j + 1];
    return 0.5f * fabsf(s);
}

/* Every turn goes the same way: no corner folded over. */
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

static const float square[8] = { 0, 0, 80, 0, 80, 80, 0, 80 };
static const float back[8] = { 0, 80, 80, 80, 80, 0, 0, 0 }; /* the other way round */
static const float hexagon[12] = { 20, 0, 60, 0, 80, 40, 60, 80, 20, 80, 0, 40 };
static const float arrow[6] = { 40, 0, 80, 80, 0, 80 };

static void test_round(void)
{
    static const struct { const float *p; int n; } shape[4] = { { square, 4 }, { back, 4 },
                                                                { hexagon, 6 }, { arrow, 3 } };
    float out[2 * GLOW_PTS], big[2 * GLOW_PTS], in[2 * GLOW_PTS];
    for (int i = 0; i < 4; ++i) {
        const int n = glow_round(shape[i].p, shape[i].n, out);
        const float full = area(shape[i].p, shape[i].n), a = area(out, n);
        CHECK(n > shape[i].n && n <= GLOW_PTS);
        CHECK(a < full && a > 0.93f * full && convex(out, n));
        glow_offset(out, n, 3.0f, big); /* outward is outward for either winding */
        glow_offset(out, n, -3.0f, in);
        CHECK(area(big, n) > a && area(in, n) < a && convex(big, n) && convex(in, n));
    }
    int n = glow_round(square, 4, out); /* the sides stay where they are */
    float low = 1e9f, high = -1e9f;
    for (int i = 0; i < n; ++i) {
        if (out[2 * i] < low) low = out[2 * i];
        if (out[2 * i] > high) high = out[2 * i];
    }
    CHECK(approx(low, 0.0f, 1e-3f) && approx(high, 80.0f, 1e-3f));
    glow_offset(out, n, 2.0f, big);
    low = 1e9f;
    for (int i = 0; i < n; ++i)
        if (big[2 * i] < low) low = big[2 * i];
    CHECK(approx(low, -2.0f, 0.05f));

    float ring[2 * 16]; /* many corners: cut once */
    for (int i = 0; i < 16; ++i) {
        ring[2 * i] = 30.0f * cosf(0.39269908f * (float)i);
        ring[2 * i + 1] = 30.0f * sinf(0.39269908f * (float)i);
    }
    CHECK(glow_round(ring, 16, out) == 32 && convex(out, 32));
    CHECK(glow_round(ring, 2, out) == 0 && glow_round(ring, GLOW_PTS, out) == 0);
}

static void test_inside(void)
{
    float out[2 * GLOW_PTS], cx, cy;
    glow_centre(square, 4, &cx, &cy);
    CHECK(approx(cx, 40.0f, 1e-3f) && approx(cy, 40.0f, 1e-3f));
    CHECK(glow_inset(square, 4, 2.0f) == 2.0f);
    const float thin[8] = { 0, 0, 80, 0, 80, 2, 0, 2 }; /* never through to the other side */
    CHECK(glow_inset(thin, 4, 2.0f) < 1.0f && glow_inset(thin, 4, 2.0f) > 0.0f);
    const float none[8] = { 5, 5, 5, 5, 5, 5, 5, 5 };
    CHECK(glow_inset(none, 4, 2.0f) == 0.0f);

    glow_melt(square, 4, cx, cy, 1.0f, 10.0f, out);
    for (int i = 0; i < 8; ++i)
        CHECK(approx(out[i], square[i], 1e-3f));
    glow_melt(square, 4, cx, cy, 0.0f, 10.0f, out); /* at last a circle */
    for (int i = 0; i < 4; ++i) {
        const float x = out[2 * i] - cx, y = out[2 * i + 1] - cy;
        CHECK(approx(sqrtf(x * x + y * y), 10.0f, 1e-3f));
    }
}

static void test_waves(void)
{
    static float w[GLOW_WAVES][GLOW_SAMPLES];
    glow_waves(w);
    int in = 1, starts = 1;
    for (int k = 0; k < GLOW_WAVES; ++k) {
        float top = 0.0f;
        for (int i = 0; i < GLOW_SAMPLES; ++i) {
            in &= w[k][i] >= -1.0f && w[k][i] <= 1.0f;
            if (w[k][i] > top) top = w[k][i];
        }
        starts &= approx(w[k][0], 0.0f, 1e-4f);
        CHECK(top > 0.7f); /* every line of the landscape is a real wave */
    }
    CHECK(in && starts);
    CHECK(approx(w[0][16], 1.0f, 1e-3f) && approx(w[0][8], 0.7071f, 1e-3f)); /* a sine in front */
    CHECK(w[6][4] > 0.6f && w[6][16] > 0.6f && w[6][28] > 0.6f);              /* a square behind */
    CHECK(fabsf(w[4][8]) > fabsf(w[4][24]) + 0.2f);                           /* a leaning saw */

    CHECK(approx(glow_wave_at(w, 0.0f, 0.25f), 1.0f, 1e-3f));
    CHECK(approx(glow_wave_at(w, 0.0f, 3.25f), glow_wave_at(w, 0.0f, 0.25f), 1e-3f));
    CHECK(approx(glow_wave_at(w, 0.0f, -0.75f), 1.0f, 1e-3f));
    const float half = 0.5f * (glow_wave_at(w, 3.0f, 0.1f) + glow_wave_at(w, 4.0f, 0.1f));
    CHECK(approx(glow_wave_at(w, 3.5f, 0.1f), half, 1e-4f));
    CHECK(glow_wave_at(w, 99.0f, 0.1f) == glow_wave_at(w, 6.0f, 0.1f));
    CHECK(glow_wave_at(w, -1.0f, 0.1f) == glow_wave_at(w, 0.0f, 0.1f));
    /* no jump where the cycle closes */
    CHECK(approx(glow_wave_at(w, 6.0f, 0.9999f), glow_wave_at(w, 6.0f, 0.0001f), 0.01f));
}

static void test_beside(void)
{
    const float flat[6] = { 0, 10, 10, 10, 20, 10 };
    float out[6];
    glow_beside(flat, 3, 4.0f, out);
    CHECK(approx(out[1], 6.0f, 1e-4f) && approx(out[3], 6.0f, 1e-4f) && approx(out[5], 6.0f, 1e-4f));
    const float steep[4] = { 0, 0, 30, 40 }; /* 4 pixels across the line, not straight up */
    glow_beside(steep, 2, 4.0f, out);
    CHECK(approx(out[0], 3.2f, 1e-3f) && approx(out[1], -2.4f, 1e-3f));
}

int main(void)
{
    test_round();
    test_inside();
    test_beside();
    test_waves();
    printf("test_glow: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
