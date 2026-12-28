/* The mist material, for the 64-bit cart era engine. Its machine could shade a surface smoothly and hide in
 * fog whatever it had no time to draw, and did both everywhere. So shapes here are round and lit from the
 * upper left, and what lies behind them is three lines of hills that dissolve in the fog of the chord's
 * colour, rolling past slowly. No outline is hard except where nobody plays. See material.h. */
#include "material.h"
#include "mist_shape.h"
#include "theme.h"

#include <math.h>
#include <string.h>

#define GROUND  SC_RGB(0x111722)
#define ACCENT  SC_RGB(0x9D8CF0)
#define WHITE   SC_RGB(0xFFFFFF)
#define DARK    SC_RGB(0x05080E)

static double mist_pose(double d)
{
    return d * d * (3.0 - 2.0 * d);
}

static void outline(gfx *g, const mat_shape *s, float thick, uint32_t argb)
{
    for (int i = 0, j = s->n - 1; i < s->n; j = i++)
        gfx_line(g, s->pts[2 * j], s->pts[2 * j + 1], s->pts[2 * i], s->pts[2 * i + 1], thick, argb);
}

static void mist_fill(gfx *g, const mat_shape *s)
{
    if (s->n < 3)
        return;
    if (s->keyline)
        outline(g, s, 5.0f, s->ground);
    if (s->n > MIST_POINTS) {
        gfx_poly(g, s->pts, s->n, s->colour);
        return;
    }
    double up = 0.4 * s->hit;
    if (s->glint_on) {
        const double away = fabs((double)(s->pts[0] + 0.6f * s->pts[1] - s->glint));
        up = away < 40.0 ? fmax(up, 0.5 * (1.0 - away / 40.0)) : up;
    }
    /* the light breathes with the beat */
    const float off = 0.34f + (s->phase < 1.0 ? 0.08f * sinf(6.2831853f * (float)s->phase) : 0.0f);
    const uint32_t rim = material_mix(material_mix(s->colour, DARK, 0.42), WHITE, 0.6 * up);
    const uint32_t body = material_mix(s->colour, WHITE, up);
    const uint32_t light = material_mix(s->colour, WHITE, fmin(0.55 + up, 0.9));
    float mid[2 * MIST_POINTS], top[2 * MIST_POINTS];
    mist_lit(s->pts, s->n, 0.42f, off, mid);
    gfx_shade(g, s->pts, mid, s->n, 1, rim, body);
    if (s->degrade) {
        gfx_poly(g, mid, s->n, body);
        return;
    }
    gfx_poly(g, mid, s->n, body); /* under the seams */
    mist_lit(s->pts, s->n, 0.86f, off, top);
    gfx_shade(g, mid, top, s->n, 1, body, light);
    gfx_poly(g, top, s->n, light);
}

static void mist_edge(gfx *g, const mat_shape *s)
{
    if (s->n < 3)
        return;
    if (s->keyline)
        outline(g, s, 5.0f, s->ground);
    if (s->backing)
        gfx_poly(g, s->pts, s->n, s->backing);
    if (!s->degrade && s->n <= MIST_POINTS) { /* glass: a little of the colour along the inside */
        float in[2 * MIST_POINTS];
        const uint32_t behind = s->backing ? s->backing : s->ground;
        mist_lit(s->pts, s->n, 0.45f, 0.0f, in);
        gfx_shade(g, s->pts, in, s->n, 1, material_mix(s->colour, behind, 0.62), behind);
        gfx_poly(g, in, s->n, behind);
    }
    outline(g, s, s->keyline ? 2.0f : 1.5f, s->colour);
}

static void circle(float cx, float cy, float r, float tall, int n, float *out)
{
    for (int i = 0; i < n; ++i) {
        const float a = 6.2831853f * (float)i / (float)n;
        out[2 * i] = cx + r * cosf(a);
        out[2 * i + 1] = cy + tall * r * sinf(a);
    }
}

/* A soft ring: nothing at its edges. */
static void mist_ring(gfx *g, float cx, float cy, float r, float thick, uint32_t argb)
{
    enum { N = 40 };
    float in[2 * N], on[2 * N], out[2 * N];
    const float w = 3.0f * thick;
    if (r <= w)
        return;
    circle(cx, cy, r - w, 1.0f, N, in);
    circle(cx, cy, r, 1.0f, N, on);
    circle(cx, cy, r + w, 1.0f, N, out);
    gfx_shade(g, in, on, N, 1, SC_ALPHA(argb, 0), argb);
    gfx_shade(g, on, out, N, 1, argb, SC_ALPHA(argb, 0));
}

/* Puffs that grow as they go. */
static void mist_burst(gfx *g, float cx, float cy, float size, float dist, uint32_t argb)
{
    enum { N = 10 };
    if (dist < 1.0f)
        return;
    for (int i = 0; i < 6; ++i) {
        const float a = 6.2831853f * ((float)i + 0.5f) / 6.0f, r = 0.5f * size + dist;
        float in[2 * N], out[2 * N];
        circle(cx + r * cosf(a), cy + r * sinf(a), 0.5f, 1.0f, N, in);
        circle(cx + r * cosf(a), cy + r * sinf(a), 4.0f + 0.12f * dist, 1.0f, N, out);
        gfx_shade(g, in, out, N, 1, argb, SC_ALPHA(argb, 0));
    }
}

/* One line of hills from its top down to y1, fading into `low`. */
static void hills(gfx *g, int layer, float x0, float w, float base, float tall, float y1, float on, int points,
                  uint32_t high, uint32_t low)
{
    float a[2 * MIST_HILLS], b[2 * MIST_HILLS];
    for (int i = 0; i < points; ++i) {
        const float u = (float)i / (float)(points - 1);
        a[2 * i] = b[2 * i] = x0 + u * w;
        a[2 * i + 1] = fminf(base - tall * mist_hill(layer, 0.5f * u, on), y1);
        b[2 * i + 1] = y1;
    }
    gfx_shade(g, a, b, points, 0, high, low);
}

static void even(gfx *g, float x0, float x1, float y0, float y1, uint32_t top, uint32_t bottom)
{
    const float a[4] = { x0, y0, x1, y0 }, b[4] = { x0, y1, x1, y1 };
    gfx_shade(g, a, b, 2, 0, top, bottom);
}

static void land(gfx *g, float x0, float y0, float w, float h, float horizon, double beats, int points,
                 uint32_t ground, uint32_t fog, double bar)
{
    const float on = (float)fmod(beats > 0.0 ? beats / 64.0 : 0.0, 1.0);
    const uint32_t haze = material_mix(ground, fog, 0.27 + 0.05 * bar);
    even(g, x0, x0 + w, y0, y0 + horizon, ground, haze);
    for (int k = 0; k < 3; ++k) {
        /* the nearer, the darker, the lower and the faster */
        const float base = y0 + horizon + 0.07f * h * (float)k, tall = h * (0.24f - 0.05f * (float)k);
        const float foot = k < 2 ? base + 0.09f * h : y0 + h;
        const uint32_t top = material_mix(ground, fog, 0.17 - 0.06 * (double)k);
        const uint32_t low = k < 2 ? material_mix(ground, fog, 0.22 - 0.07 * (double)k) : material_mix(ground, DARK, 0.5);
        hills(g, k, x0, w, base, tall, foot, (float)fmod((double)on * (double)(k + 1), 1.0), points, top, low);
    }
}

static void mist_back(gfx *g, const mat_scene *c)
{
    gfx_clear(g, c->ground);
    land(g, 0.0f, 0.0f, (float)c->w, (float)c->h, (float)c->horizon, c->beats, c->degrade ? 13 : MIST_HILLS, c->ground,
         c->glow, c->bar);
}

static void mist_shadow(gfx *g, float cx, float feet, float size, float lift)
{
    enum { N = 20 };
    float in[2 * N], out[2 * N];
    if (size > 120.0f)
        return;
    const float r = size * (lift > 2.0f ? 0.46f : 0.6f);
    circle(cx, feet, 0.3f * r, 0.14f, N, in);
    circle(cx, feet, r, 0.16f, N, out);
    gfx_poly(g, in, N, SC_ALPHA(DARK, 170));
    gfx_shade(g, in, out, N, 1, SC_ALPHA(DARK, 170), SC_ALPHA(DARK, 0));
}

static void mist_dot(gfx *g, float cx, float cy, float r, uint32_t argb)
{
    enum { N = 12 };
    float in[2 * N], out[2 * N];
    circle(cx, cy, 0.5f * r, 1.0f, N, in);
    circle(cx, cy, 1.4f * r, 1.0f, N, out);
    gfx_poly(g, in, N, argb);
    gfx_shade(g, in, out, N, 1, argb, SC_ALPHA(argb, 0));
}

static void mist_window(gfx *g, const SDL_Rect *r, double beats)
{
    gfx_clip(g, r);
    gfx_rect(g, r->x, r->y, r->w, r->h, GROUND);
    land(g, (float)r->x, (float)r->y, (float)r->w, (float)r->h, 0.62f * (float)r->h, beats, 13, GROUND, ACCENT, 0.6);
    gfx_clip(g, NULL);
}

static void mist_sky(gfx *g, const mat_sky *s)
{
    enum { PARTS = 6 };
    const float hz = s->horizon > 0.0f ? s->horizon : 0.5f * (float)s->h;
    gfx_clear(g, s->far);
    for (int k = 0; k < PARTS; ++k) {
        const float a = (float)k / (float)PARTS, b = (float)(k + 1) / (float)PARTS;
        even(g, 0.0f, (float)s->w, a * hz, b * hz, material_mix(s->night, s->far, (double)mist_fog(1.0f - a)),
             material_mix(s->night, s->far, (double)mist_fog(1.0f - b)));
    }
}

static void mist_flat(gfx *g, const float *pts, int n, uint32_t argb, uint32_t ground, int land_)
{
    float in[2 * MIST_POINTS];
    if (n < 3)
        return;
    if (land_ || n > MIST_POINTS) {
        gfx_poly(g, pts, n, argb);
        return;
    }
    mist_lit(pts, n, 0.5f, 0.3f, in);
    gfx_shade(g, pts, in, n, 1, material_mix(argb, ground, 0.4), argb);
    gfx_poly(g, in, n, argb);
}

const material material_mist = {
    "mist", mist_pose, mist_fill, mist_edge, mist_ring, mist_burst, mist_back, mist_shadow,
    NULL, NULL, mist_dot, mist_window, NULL, NULL, mist_sky, mist_flat, 0, LETTERS_SMOOTH, PLATE_LIT, GROUND, ACCENT
};
