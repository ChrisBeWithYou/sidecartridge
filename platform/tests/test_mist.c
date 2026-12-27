/* The mist material's geometry: lit shapes, hills and fog. No SDL. */
#include "mist_shape.h"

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

/* (x, y) lies in the convex outline. */
static int inside(const float *p, int n, float x, float y)
{
    int left = 0, right = 0;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        const float c = (p[2 * i] - p[2 * j]) * (y - p[2 * j + 1]) - (p[2 * i + 1] - p[2 * j + 1]) * (x - p[2 * j]);
        left += c > 1e-3f;
        right += c < -1e-3f;
    }
    return !left || !right;
}

static void test_lit(void)
{
    static const float square[8] = { 10, 20, 50, 20, 50, 60, 10, 60 }, triangle[6] = { 30, 10, 60, 60, 0, 60 };
    for (int s = 0; s < 2; ++s) {
        const float *pts = s ? triangle : square;
        const int n = s ? 3 : 4;
        float p[8];
        mist_lit(pts, n, 0.0f, 0.42f, p);
        for (int i = 0; i < 2 * n; ++i)
            CHECK(fabsf(p[i] - pts[i]) < 1e-4f);
        for (int k = 1; k <= 10; ++k) { /* every ring lies within the shape */
            mist_lit(pts, n, 0.1f * (float)k, 0.42f, p);
            for (int i = 0; i < n; ++i)
                CHECK(inside(pts, n, p[2 * i], p[2 * i + 1]));
        }
        float cx = 0.0f, cy = 0.0f;
        for (int i = 0; i < n; ++i) {
            cx += pts[2 * i] / (float)n;
            cy += pts[2 * i + 1] / (float)n;
        }
        CHECK(p[0] < cx && p[1] < cy); /* the light comes from the upper left */
    }
}

static void test_hills(void)
{
    for (int k = -1; k < 4; ++k)
        for (int i = -20; i < 40; ++i) {
            const float x = (float)i / 20.0f, y = mist_hill(k, x, 0.3f);
            CHECK(y >= 0.0f && y <= 1.0f);
            CHECK(fabsf(y - mist_hill(k, x, 1.3f)) < 1e-3f); /* they come round */
            CHECK(fabsf(y - mist_hill(k, x + 0.1f, 0.2f)) < 1e-3f);
        }
    CHECK(mist_hill(0, 0.3f, 0.0f) != mist_hill(1, 0.3f, 0.0f));
}

static void test_fog(void)
{
    CHECK(mist_fog(-1.0f) == 1.0f && mist_fog(0.0f) == 1.0f && mist_fog(1.0f) == 0.0f && mist_fog(2.0f) == 0.0f);
    for (int i = 0; i < 20; ++i)
        CHECK(mist_fog((float)i / 20.0f) > mist_fog((float)(i + 1) / 20.0f));
}

int main(void)
{
    test_lit();
    test_hills();
    test_fog();
    printf("test_mist: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
