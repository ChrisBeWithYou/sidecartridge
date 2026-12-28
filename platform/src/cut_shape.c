/* See cut_shape.h. */
#include "cut_shape.h"

#include <math.h>

void cut_plan(const float *pts, int n, int axis, float bx, float by, float tx, float ty, cut_line *out)
{
    const float dx = tx - bx, dy = ty - by, len = sqrtf(dx * dx + dy * dy);
    const int use = axis && len > 1.0f;
    out->ax = use ? dx / len : 0.0f;
    out->ay = use ? dy / len : 1.0f;
    float lo = 0.0f, hi = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float d = pts[2 * i] * out->ax + pts[2 * i + 1] * out->ay;
        if (i == 0 || d < lo) lo = d;
        if (i == 0 || d > hi) hi = d;
    }
    out->from = lo;
    out->length = hi - lo;
}

/* What lies on the side of the line where sign * (distance along - at) >= 0. */
static int keep(const float *in, int n, const cut_line *c, float at, float sign, float *out)
{
    int m = 0;
    for (int i = 0; i < n; ++i) {
        const float *p = &in[2 * i], *q = &in[2 * ((i + 1) % n)];
        const float a = sign * (p[0] * c->ax + p[1] * c->ay - at), b = sign * (q[0] * c->ax + q[1] * c->ay - at);
        if (a >= 0.0f && m < CUT_PTS) {
            out[2 * m] = p[0];
            out[2 * m++ + 1] = p[1];
        }
        if ((a > 0.0f && b < 0.0f) || (a < 0.0f && b > 0.0f)) {
            const float u = a / (a - b);
            if (m < CUT_PTS) {
                out[2 * m] = p[0] + u * (q[0] - p[0]);
                out[2 * m++ + 1] = p[1] + u * (q[1] - p[1]);
            }
        }
    }
    return m;
}

int cut_slice(const float *pts, int n, const cut_line *c, int k, float gap, float move, float *out)
{
    float half[2 * CUT_PTS];
    if (n < 3 || n > CUT_PTS - 2 || k < 0 || k >= CUT_SLICES)
        return 0;
    const float step = c->length / (float)CUT_SLICES;
    const float lo = c->from + step * (float)k + (k > 0 ? 0.5f * gap : 0.0f);
    const float hi = c->from + step * (float)(k + 1) - (k < CUT_SLICES - 1 ? 0.5f * gap : 0.0f);
    if (hi <= lo)
        return 0;
    /* The two ends are the shape's own: nothing is cut there. */
    const int m = keep(pts, n, c, k > 0 ? lo : lo - 1.0f, 1.0f, half);
    const int got = m < 3 ? 0 : keep(half, m, c, k < CUT_SLICES - 1 ? hi : hi + 1.0f, -1.0f, out);
    for (int i = 0; i < got; ++i) {
        out[2 * i] -= move * c->ay;
        out[2 * i + 1] += move * c->ax;
    }
    return got < 3 ? 0 : got;
}

float cut_jump(int k)
{
    static const float jump[CUT_SLICES] = { 0.55f, -0.8f, 1.0f, -0.45f, 0.7f };
    return k >= 0 && k < CUT_SLICES ? jump[k] : 0.0f;
}

float cut_wave(int i)
{
    /* four hits that die away, the first of a bar the loudest */
    static const float hit[4] = { 1.0f, 0.55f, 0.8f, 0.62f };
    const int at = ((i % CUT_COLUMNS) + CUT_COLUMNS) % CUT_COLUMNS, in = at % 16;
    const float grain = 0.72f + 0.28f * (float)((at * 37 + 11) % 17) / 16.0f;
    float left = 1.0f; /* exp(-0.24 in), without the call: it needs a newer system than the port promises */
    for (int k = 0; k < in; ++k)
        left *= 0.786627861f;
    return hit[at / 16] * grain * (0.12f + 0.88f * left);
}
