/* See mist_shape.h. */
#include "mist_shape.h"

#include <math.h>

void mist_lit(const float *pts, int n, float u, float off, float *out)
{
    float x0 = pts[0], x1 = pts[0], y0 = pts[1], y1 = pts[1], cx = 0.0f, cy = 0.0f;
    for (int i = 0; i < n; ++i) {
        x0 = fminf(x0, pts[2 * i]);
        x1 = fmaxf(x1, pts[2 * i]);
        y0 = fminf(y0, pts[2 * i + 1]);
        y1 = fmaxf(y1, pts[2 * i + 1]);
        cx += pts[2 * i];
        cy += pts[2 * i + 1];
    }
    cx /= (float)n;
    cy /= (float)n;
    const float half = 0.5f * fminf(x1 - x0, y1 - y0);
    cx -= 0.7f * off * half;
    cy -= off * half;
    for (int i = 0; i < n; ++i) {
        out[2 * i] = pts[2 * i] + (cx - pts[2 * i]) * u;
        out[2 * i + 1] = pts[2 * i + 1] + (cy - pts[2 * i + 1]) * u;
    }
}

float mist_hill(int layer, float x, float on)
{
    static const float first[3] = { 2.0f, 3.0f, 2.0f }, second[3] = { 5.0f, 4.0f, 3.0f }, lift[3] = { 0.1f, 0.45f, 0.75f };
    const int k = layer < 0 ? 0 : layer > 2 ? 2 : layer;
    const float t = 6.2831853f * (x + on);
    return 0.5f + 0.32f * sinf(first[k] * t + 6.0f * lift[k]) + 0.18f * sinf(second[k] * t + 11.0f * lift[k]);
}

float mist_fog(float y)
{
    const float u = y <= 0.0f ? 1.0f : y >= 1.0f ? 0.0f : 1.0f - y;
    return u * u * (3.0f - 2.0f * u);
}
