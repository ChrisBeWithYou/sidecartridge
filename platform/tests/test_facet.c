/* The facet material's geometry: fans of triangles, the hills and the floor. No SDL. */
#include "facet_shape.h"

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

static float area(const float *p, int n)
{
    float s = 0.0f;
    for (int i = 0, j = n - 1; i < n; j = i++)
        s += p[2 * j] * p[2 * i + 1] - p[2 * i] * p[2 * j + 1];
    return 0.5f * fabsf(s);
}

static float fan_area(const facet_fan *f)
{
    float sum = 0.0f;
    for (int k = 0; k < f->n; ++k) {
        const int q = (k + 1) % f->n;
        const float t[6] = { f->cx, f->cy, f->x[k], f->y[k], f->x[q], f->y[q] };
        sum += area(t, 3);
    }
    return sum;
}

static void check_shape(const float *pts, int n)
{
    facet_fan f, g;
    facet_plan(pts, n, -1, 0.3, -1, 0.0f, &f);
    CHECK(f.n == (n < FACET_MAX ? n : FACET_MAX));
    const float whole = fan_area(&f);
    CHECK(whole <= area(pts, n) * 1.001f && whole > 0.85f * area(pts, n)); /* inside the outline, and most of it */
    for (int tick = 0; tick < 40; ++tick) {
        facet_plan(pts, n, -1, 0.3, tick, 0.0f, &g);
        for (int k = 0; k < g.n; ++k) {
            CHECK(fabsf(g.x[k] - f.x[k]) <= 1.51f && fabsf(g.y[k] - f.y[k]) <= 1.51f);
            CHECK(g.x[k] == floorf(g.x[k]) && g.light[k] >= -1.001f && g.light[k] <= 1.001f);
        }
    }
    facet_plan(pts, n, -1, 0.3, -1, 1.0f, &g);
    CHECK(fabsf(fan_area(&g) - 0.5f * whole) < 0.01f * whole); /* turned away it is half as wide */
    facet_plan(pts, n, -1, 1.3, -1, 0.0f, &g); /* the light comes round */
    for (int k = 0; k < g.n; ++k)
        CHECK(fabsf(g.light[k] - f.light[k]) < 1e-3f);
}

int main(void)
{
    float round[2 * 24];
    for (int i = 0; i < 24; ++i) {
        round[2 * i] = 100.0f + 40.0f * cosf(6.2831853f * (float)i / 24.0f);
        round[2 * i + 1] = 80.0f + 30.0f * sinf(6.2831853f * (float)i / 24.0f);
    }
    const float box[8] = { 0, 0, 50, 0, 50, 50, 0, 50 }, petal[10] = { 0, 0, 30, 6, 80, 30, 40, 40, 8, 22 };
    check_shape(round, 24);
    check_shape(box, 4);
    check_shape(petal, 5);

    /* the tip stays a corner, and the light side is the one towards the lamp */
    facet_fan f;
    CHECK(facet_nearest(round, 24, 60.0f, 80.0f) == 12);
    facet_plan(round, 24, 13, 0.0, -1, 0.0f, &f);
    CHECK(f.x[0] == round[26] && f.y[0] == round[27]);
    for (int k = 0; k < f.n; ++k) {
        const float mid = 0.5f * (f.x[k] + f.x[(k + 1) % f.n]) - f.cx;
        CHECK(fabsf(mid) < 1.0f || (mid > 0.0f) == (f.light[k] > 0.0f));
    }
    facet_plan(round, 2, -1, 0.0, 0, 0.0f, &f);
    CHECK(f.n == 0);

    for (int i = -20; i < 40; ++i)
        CHECK(facet_hill(i) > 0.0f && facet_hill(i) <= 1.0f && facet_hill(i) == facet_hill(i + FACET_HILLS));
    for (int k = 0; k < 7; ++k) { /* the lines come nearer and each takes the place of the next */
        CHECK(facet_floor(k, 8, 0.5) > facet_floor(k, 8, 0.0) && facet_floor(k, 8, 0.5) < facet_floor(k + 1, 8, 0.0));
        CHECK(facet_floor(k, 8, 3.25) == facet_floor(k, 8, 0.25));
    }
    CHECK(facet_floor(0, 8, 0.0) == 0.0f && facet_floor(8, 8, 0.0) == 1.0f && facet_floor(3, 0, 0.0) == 1.0f);
    printf("test_facet: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
