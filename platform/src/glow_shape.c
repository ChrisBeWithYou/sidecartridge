/* Geometry of the glow material. See glow_shape.h. No SDL. */
#include "glow_shape.h"

#include <math.h>

#define PI_F   3.14159265f
#define CURVE  5       /* points on a rounded corner */
#define SIDE   2       /* and between two of them, on shapes with few corners */

/* The unit vector from a to b, and how long the way is. */
static float unit(const float *a, const float *b, float *x, float *y)
{
    float dx = b[0] - a[0], dy = b[1] - a[1], len = sqrtf(dx * dx + dy * dy);
    *x = len > 1e-4f ? dx / len : 0.0f;
    *y = len > 1e-4f ? dy / len : 0.0f;
    return len;
}

/* Twice the area; positive when the points run clockwise on the screen (y down). */
static float area2(const float *p, int n)
{
    float s = 0.0f;
    for (int i = 0, j = n - 1; i < n; j = i++)
        s += p[2 * j] * p[2 * i + 1] - p[2 * i] * p[2 * j + 1];
    return s;
}

static float shorter_side(const float *p, int n)
{
    float x0 = p[0], x1 = x0, y0 = p[1], y1 = y0;
    for (int i = 1; i < n; ++i) {
        if (p[2 * i] < x0) x0 = p[2 * i];
        if (p[2 * i] > x1) x1 = p[2 * i];
        if (p[2 * i + 1] < y0) y0 = p[2 * i + 1];
        if (p[2 * i + 1] > y1) y1 = p[2 * i + 1];
    }
    return x1 - x0 < y1 - y0 ? x1 - x0 : y1 - y0;
}

int glow_round(const float *pts, int n, float *out)
{
    if (n < 3 || n * 2 > GLOW_PTS)
        return 0;
    if (n > 8) { /* nearly round already: one pass of corner cutting */
        for (int i = 0; i < n; ++i) {
            const float *p = &pts[2 * i], *q = &pts[2 * ((i + 1) % n)];
            for (int k = 0; k < 2; ++k) {
                out[4 * i + k] = p[k] + 0.25f * (q[k] - p[k]);
                out[4 * i + 2 + k] = p[k] + 0.75f * (q[k] - p[k]);
            }
        }
        return 2 * n;
    }
    const float r = shorter_side(pts, n) / 8.0f;
    const int side = n <= 4 ? SIDE : 0, each = CURVE + side;
    for (int i = 0; i < n; ++i) {
        const float *c = &pts[2 * i];
        float ax, ay, bx, by;
        float la = unit(c, &pts[2 * ((i + n - 1) % n)], &ax, &ay);
        float lb = unit(c, &pts[2 * ((i + 1) % n)], &bx, &by);
        /* the circle of radius r touches both edges this far from the corner */
        float cs = ax * bx + ay * by; /* the cosine of the corner's angle */
        float reach = r * sqrtf((1.0f + cs) / (1.0f - cs > 1e-3f ? 1.0f - cs : 1e-3f));
        float most = 0.45f * (la < lb ? la : lb);
        if (reach > most) reach = most;
        for (int k = 0; k < CURVE; ++k) {
            float t = (float)k / (float)(CURVE - 1), u = 1.0f - t;
            float *o = &out[2 * (i * each + k)];
            o[0] = c[0] + reach * (u * u * ax + t * t * bx);
            o[1] = c[1] + reach * (u * u * ay + t * t * by);
        }
    }
    for (int i = 0; i < n && side; ++i) {
        const float *a = &out[2 * (i * each + CURVE - 1)], *b = &out[2 * (((i + 1) % n) * each)];
        for (int k = 1; k <= side; ++k) {
            const float t = (float)k / (float)(side + 1);
            float *o = &out[2 * (i * each + CURVE - 1 + k)];
            o[0] = a[0] + (b[0] - a[0]) * t;
            o[1] = a[1] + (b[1] - a[1]) * t;
        }
    }
    return n * each;
}

/* Moves point p by d along the mean normal of the edges with directions a and b. */
static void shift(const float *p, float ax, float ay, float bx, float by, float d, float *out)
{
    float nx = ay + by, ny = -(ax + bx), len = sqrtf(nx * nx + ny * ny);
    if (len < 1e-4f) {
        out[0] = p[0];
        out[1] = p[1];
        return;
    }
    /* keep the distance to both edges, but do not shoot out at a sharp corner */
    float k = 2.0f / len;
    if (k > 1.6f) k = 1.6f;
    out[0] = p[0] + nx / len * d * k;
    out[1] = p[1] + ny / len * d * k;
}

void glow_offset(const float *pts, int n, float d, float *out)
{
    if (area2(pts, n) < 0.0f)
        d = -d;
    float ax, ay, bx, by;
    (void)unit(&pts[2 * (n - 1)], &pts[0], &ax, &ay);
    for (int i = 0; i < n; ++i) {
        (void)unit(&pts[2 * i], &pts[2 * ((i + 1) % n)], &bx, &by);
        shift(&pts[2 * i], ax, ay, bx, by, d, &out[2 * i]);
        ax = bx;
        ay = by;
    }
}

void glow_beside(const float *pts, int n, float d, float *out)
{
    float ax = 0.0f, ay = 0.0f, bx = 0.0f, by = 0.0f;
    for (int i = 0; i < n; ++i) {
        if (i + 1 < n)
            (void)unit(&pts[2 * i], &pts[2 * i + 2], &bx, &by);
        if (i == 0) {
            ax = bx;
            ay = by;
        }
        shift(&pts[2 * i], ax, ay, bx, by, d, &out[2 * i]);
        ax = bx;
        ay = by;
    }
}

void glow_melt(const float *pts, int n, float cx, float cy, float keep, float r, float *out)
{
    for (int i = 0; i < n; ++i) {
        const float c[2] = { cx, cy };
        float x, y;
        (void)unit(c, &pts[2 * i], &x, &y);
        out[2 * i] = cx + (pts[2 * i] - cx) * keep + x * r * (1.0f - keep);
        out[2 * i + 1] = cy + (pts[2 * i + 1] - cy) * keep + y * r * (1.0f - keep);
    }
}

void glow_centre(const float *pts, int n, float *cx, float *cy)
{
    *cx = *cy = 0.0f;
    for (int i = 0; i < n; ++i) {
        *cx += pts[2 * i] / (float)n;
        *cy += pts[2 * i + 1] / (float)n;
    }
}

float glow_inset(const float *pts, int n, float most)
{
    float a = area2(pts, n), way = 0.0f, x, y;
    for (int i = 0; i < n; ++i)
        way += unit(&pts[2 * i], &pts[2 * ((i + 1) % n)], &x, &y);
    if (a < 0.0f) a = -a;
    /* area over circumference is never more than the largest circle's radius inside */
    float d = way > 1e-3f ? 0.25f * a / way : 0.0f;
    return d < most ? d : most;
}

void glow_waves(float wave[GLOW_WAVES][GLOW_SAMPLES])
{
    /* the first five harmonics of a sine, a triangle, a saw and a square */
    static const float part[4][5] = { { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f },
                                      { 0.81f, 0.0f, -0.09f, 0.0f, 0.03f },
                                      { 0.55f, 0.28f, 0.18f, 0.14f, 0.11f },
                                      { 0.90f, 0.0f, 0.30f, 0.0f, 0.18f } };
    for (int k = 0; k < GLOW_WAVES; ++k) {
        int left = k / 2 < 2 ? k / 2 : 2;
        float u = 0.5f * (float)k - (float)left;
        for (int i = 0; i < GLOW_SAMPLES; ++i) {
            float v = 0.0f;
            for (int h = 0; h < 5; ++h)
                v += (part[left][h] + (part[left + 1][h] - part[left][h]) * u) *
                     sinf(2.0f * PI_F * (float)((h + 1) * i) / (float)GLOW_SAMPLES);
            wave[k][i] = v > 1.0f ? 1.0f : v < -1.0f ? -1.0f : v;
        }
    }
}

float glow_wave_at(float wave[GLOW_WAVES][GLOW_SAMPLES], float k, float cycles)
{
    if (!(k > 0.0f)) k = 0.0f;
    if (k > (float)(GLOW_WAVES - 1)) k = (float)(GLOW_WAVES - 1);
    int a = (int)k;
    if (a > GLOW_WAVES - 2) a = GLOW_WAVES - 2;
    float x = (cycles - floorf(cycles)) * (float)GLOW_SAMPLES;
    int i = (int)x % GLOW_SAMPLES, j = (i + 1) % GLOW_SAMPLES;
    float f = x - floorf(x), u = k - (float)a;
    float lo = wave[a][i] + (wave[a][j] - wave[a][i]) * f;
    float hi = wave[a + 1][i] + (wave[a + 1][j] - wave[a + 1][i]) * f;
    return lo + (hi - lo) * u;
}
