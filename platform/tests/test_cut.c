/* The cut material's geometry: slices of a convex shape, the recording behind the Stage. No SDL. */
#include "cut_shape.h"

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

static float area(const float *p, int n)
{
    float s = 0.0f;
    for (int i = 0, j = n - 1; i < n; j = i++)
        s += p[2 * j] * p[2 * i + 1] - p[2 * i] * p[2 * j + 1];
    return 0.5f * fabsf(s);
}

static int convex(const float *p, int n)
{
    int left = 0, right = 0;
    for (int i = 0; i < n; ++i) {
        const float *a = &p[2 * i], *b = &p[2 * ((i + 1) % n)], *c = &p[2 * ((i + 2) % n)];
        const float t = (b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0]);
        left += t < -0.05f;
        right += t > 0.05f;
    }
    return !left || !right;
}

static void check_shape(const float *pts, int n, int axis, float bx, float by, float tx, float ty)
{
    cut_line c;
    float out[2 * CUT_PTS], whole = 0.0f, gapped = 0.0f;
    cut_plan(pts, n, axis, bx, by, tx, ty, &c);
    CHECK(fabsf(c.ax * c.ax + c.ay * c.ay - 1.0f) < 1e-4f && c.length > 0.0f);
    for (int k = 0; k < CUT_SLICES; ++k) {
        int m = cut_slice(pts, n, &c, k, 0.0f, 0.0f, out);
        CHECK(m >= 3 && m <= CUT_PTS && convex(out, m));
        whole += area(out, m);
        m = cut_slice(pts, n, &c, k, 2.0f, 0.0f, out);
        const float still = m ? area(out, m) : 0.0f;
        gapped += still;
        /* sideways: as large as before, and at the same place along the shape */
        const float step = c.length / (float)CUT_SLICES;
        m = cut_slice(pts, n, &c, k, 2.0f, 7.0f, out);
        CHECK(!m || fabsf(area(out, m) - still) < 0.01f * still + 0.05f);
        for (int i = 0; i < m; ++i) {
            const float d = out[2 * i] * c.ax + out[2 * i + 1] * c.ay - c.from;
            CHECK(d > step * (float)k - 0.02f && d < step * (float)(k + 1) + 0.02f);
        }
    }
    /* uncut pieces make up the shape, and the cuts take a little of it */
    CHECK(fabsf(whole - area(pts, n)) < 0.002f * whole + 0.05f);
    CHECK(gapped < whole && gapped > 0.6f * whole);
}

int main(void)
{
    float round[2 * 24];
    for (int i = 0; i < 24; ++i) {
        round[2 * i] = 100.0f + 40.0f * cosf(6.2831853f * (float)i / 24.0f);
        round[2 * i + 1] = 80.0f + 30.0f * sinf(6.2831853f * (float)i / 24.0f);
    }
    const float box[8] = { 0, 0, 50, 0, 50, 50, 0, 50 }, petal[10] = { 0, 0, 30, 6, 80, 30, 40, 40, 8, 22 };
    check_shape(round, 24, 0, 0, 0, 0, 0);
    check_shape(round, 24, 1, 60, 80, 140, 90);
    check_shape(box, 4, 0, 0, 0, 0, 0);
    check_shape(box, 4, 1, 25, 50, 25, 0);
    check_shape(petal, 5, 1, 0, 0, 80, 30);
    check_shape(petal, 5, 1, 5, 5, 5, 5); /* no way to go: cut level */

    /* nothing to cut, too much to cut, no such slice */
    cut_line c;
    float out[2 * CUT_PTS];
    cut_plan(box, 4, 0, 0, 0, 0, 0, &c);
    CHECK(cut_slice(box, 2, &c, 0, 0, 0, out) == 0 && cut_slice(box, CUT_PTS, &c, 0, 0, 0, out) == 0);
    CHECK(cut_slice(box, 4, &c, -1, 0, 0, out) == 0 && cut_slice(box, 4, &c, CUT_SLICES, 0, 0, out) == 0);
    CHECK(cut_slice(box, 4, &c, 2, 60.0f, 0, out) == 0); /* the gap is wider than the slice */

    /* neighbours jump different ways */
    for (int k = 0; k < CUT_SLICES; ++k)
        CHECK(fabsf(cut_jump(k)) <= 1.0f && fabsf(cut_jump(k)) > 0.3f && (!k || cut_jump(k) * cut_jump(k - 1) < 0.0f));
    CHECK(cut_jump(-1) == 0.0f && cut_jump(CUT_SLICES) == 0.0f);

    /* the recording stays in its row, joins up with itself, and a hit is louder than its tail */
    for (int i = -CUT_COLUMNS; i < 2 * CUT_COLUMNS; ++i)
        CHECK(cut_wave(i) > 0.0f && cut_wave(i) <= 1.0f && cut_wave(i) == cut_wave(i + CUT_COLUMNS));
    for (int b = 0; b < 4; ++b)
        CHECK(cut_wave(16 * b) > 2.0f * cut_wave(16 * b + 12));

    printf("test_cut: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
