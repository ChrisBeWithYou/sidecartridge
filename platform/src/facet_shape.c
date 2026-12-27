/* See facet_shape.h. */
#include "facet_shape.h"

#include <math.h>

#define TURN 6.2831853f

int facet_nearest(const float *pts, int n, float x, float y)
{
    int best = 0;
    float least = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float dx = pts[2 * i] - x, dy = pts[2 * i + 1] - y, d = dx * dx + dy * dy;
        if (i == 0 || d < least) {
            least = d;
            best = i;
        }
    }
    return best;
}

/* A pixel to one side now and then, as from a machine that counts in whole ones. */
static float slip(int corner, int tick)
{
    if (tick < 0)
        return 0.0f;
    const unsigned h = ((unsigned)corner * 73u + (unsigned)tick * 151u + 29u) * 2654435761u >> 28;
    return h < 2u ? -1.0f : h > 13u ? 1.0f : 0.0f;
}

void facet_plan(const float *pts, int n, int first, double turn, int tick, float tilt, facet_fan *out)
{
    out->n = 0;
    if (n < 3)
        return;
    const int m = n < FACET_MAX ? n : FACET_MAX, from = first > 0 && first < n ? first : 0;
    float cx = 0.0f, cy = 0.0f;
    for (int k = 0; k < m; ++k) {
        const int i = (from + k * n / m) % n;
        out->x[k] = pts[2 * i];
        out->y[k] = pts[2 * i + 1];
        cx += out->x[k] / (float)m;
        cy += out->y[k] / (float)m;
    }
    const float narrow = 1.0f - 0.5f * (tilt > 0.0f ? (tilt < 1.0f ? tilt : 1.0f) : 0.0f);
    for (int k = 0; k < m; ++k) {
        out->x[k] = cx + (out->x[k] - cx) * narrow;
        if (tick >= 0) {
            out->x[k] = floorf(out->x[k] + 0.5f) + slip(k, tick);
            out->y[k] = floorf(out->y[k] + 0.5f) + slip(k + FACET_MAX, tick);
        }
    }
    out->n = m;
    out->cx = cx;
    out->cy = cy;
    const float lamp = TURN * (float)(turn - floor(turn));
    for (int k = 0; k < m; ++k) {
        const int q = (k + 1) % m;
        const float x = 0.5f * (out->x[k] + out->x[q]) - cx, y = 0.5f * (out->y[k] + out->y[q]) - cy;
        const float r = sqrtf(x * x + y * y);
        out->light[k] = r > 0.01f ? (x * cosf(lamp) + y * sinf(lamp)) / r : 0.0f;
    }
}

float facet_hill(int i)
{
    static const float peak[FACET_HILLS] = { 0.35f, 0.80f, 0.50f, 1.00f, 0.42f, 0.66f, 0.30f, 0.90f, 0.55f, 0.72f, 0.45f };
    return peak[(i % FACET_HILLS + FACET_HILLS) % FACET_HILLS];
}

float facet_floor(int k, int lines, double on)
{
    if (lines < 1)
        return 1.0f;
    const float u = ((float)k + (float)(on - floor(on))) / (float)lines; /* evenly spaced, and nearer ones further apart */
    return u <= 0.0f ? 0.0f : u >= 1.0f ? 1.0f : u * u;
}
