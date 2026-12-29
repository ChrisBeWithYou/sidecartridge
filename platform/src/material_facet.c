/* The facet material, for the 32-bit disc era engine: every shape is a solid of a few flat triangles, and
 * the light goes round it once a bar. Its corners sit on whole pixels and slip by one now and then, as
 * they did on a machine that could count no finer. A strike turns the shape on its heel. Behind it all
 * a floor of triangles comes towards us below hills of the same. Flat tones: no texture. See material.h. */
#include "material.h"
#include "facet_shape.h"
#include "theme.h"

#include <math.h>

#define GROUND  SC_RGB(0x10131C)
#define ACCENT  SC_RGB(0xD9B44A)
#define WHITE   SC_RGB(0xFFFFFF)
#define FLOOR_LINES 7
#define FLOOR_COLS  10

static double facet_pose(double d)
{
    return d;
}

static uint32_t lit(uint32_t argb, uint32_t ground, float light)
{
    return light > 0.0f ? material_mix(argb, WHITE, 0.42 * (double)light) : material_mix(argb, ground, -0.42 * (double)light);
}

static void draw_fan(gfx *g, const facet_fan *f, uint32_t argb, uint32_t ground, float up)
{
    for (int k = 0; k < f->n; ++k) {
        const int q = (k + 1) % f->n;
        gfx_tri(g, f->cx, f->cy, f->x[k], f->y[k], f->x[q], f->y[q], lit(argb, ground, up + (1.0f - up) * f->light[k]));
    }
}

/* The fan a little larger, in one tone, to stand clear of what lies behind. */
static void draw_around(gfx *g, const facet_fan *f, float by, uint32_t argb)
{
    float p[2 * FACET_MAX];
    for (int k = 0; k < f->n; ++k) {
        const float dx = f->x[k] - f->cx, dy = f->y[k] - f->cy, r = sqrtf(dx * dx + dy * dy);
        const float u = r > 0.5f ? (r + by) / r : 1.0f;
        p[2 * k] = f->cx + dx * u;
        p[2 * k + 1] = f->cy + dy * u;
    }
    if (f->n >= 3)
        gfx_poly(g, p, f->n, argb);
}

static void facet_fill(gfx *g, const mat_shape *s)
{
    facet_fan f;
    const int beats = s->phase < 1.0; /* running */
    const double turn = 0.62 + (beats ? 0.25 * s->phase : 0.0);
    const int tick = beats ? (int)(s->phase * 8.0) : 0;
    facet_plan(s->pts, s->n, s->axis ? facet_nearest(s->pts, s->n, s->tx, s->ty) : -1, turn, tick,
               s->axis ? 0.0f : (float)s->hit, &f);
    if (!f.n) {
        gfx_poly(g, s->pts, s->n, s->colour);
        return;
    }
    if (s->keyline)
        draw_around(g, &f, 3.0f, s->ground);
    float up = 0.45f * (float)s->hit;
    if (s->glint_on) {
        const float away = fabsf(f.cx + 0.6f * f.cy - s->glint);
        up = away < 40.0f ? fmaxf(up, 0.6f * (1.0f - away / 40.0f)) : up;
    }
    draw_fan(g, &f, s->colour, s->ground, up);
}

static void facet_edge(gfx *g, const mat_shape *s)
{
    facet_fan f;
    facet_plan(s->pts, s->n, s->axis ? facet_nearest(s->pts, s->n, s->tx, s->ty) : -1, 0.0, 0, 0.0f, &f);
    if (!f.n)
        return;
    if (s->keyline)
        draw_around(g, &f, 3.0f, s->ground);
    if (s->backing)
        draw_around(g, &f, 0.0f, s->backing);
    const uint32_t seam = material_mix(s->colour, s->backing ? s->backing : s->ground, 0.6);
    for (int k = 0; k < f.n; ++k) { /* the bare wires */
        const int q = (k + 1) % f.n;
        if (!s->degrade)
            gfx_line(g, f.cx, f.cy, f.x[k], f.y[k], 1.0f, seam);
        gfx_line(g, f.x[k], f.y[k], f.x[q], f.y[q], s->keyline ? 2.0f : 1.5f, s->colour);
    }
}

static void facet_ring(gfx *g, float cx, float cy, float r, float thick, uint32_t argb)
{
    enum { SIDES = 10 };
    for (int i = 0; i < SIDES; ++i) {
        const float a = 6.2831853f * (float)i / (float)SIDES, b = 6.2831853f * (float)(i + 1) / (float)SIDES;
        gfx_line(g, cx + r * cosf(a), cy + r * sinf(a), cx + r * cosf(b), cy + r * sinf(b), thick, argb);
    }
}

/* Splinters, turning as they go. */
static void facet_burst(gfx *g, float cx, float cy, float size, float dist, uint32_t argb)
{
    if (dist < 1.0f)
        return;
    for (int i = 0; i < 7; ++i) {
        const float a = 6.2831853f * ((float)i + 0.5f) / 7.0f, r = 0.5f * size + dist, t = a + 0.12f * dist;
        const float x = cx + r * cosf(a), y = cy + r * sinf(a), l = i & 1 ? 5.0f : 8.0f;
        gfx_tri(g, x + l * cosf(t), y + l * sinf(t), x + l * cosf(t + 2.3f), y + l * sinf(t + 2.3f),
                x + 0.6f * l * cosf(t + 4.2f), y + 0.6f * l * sinf(t + 4.2f), argb);
    }
}

/* Hills from edge to edge standing on y, each of two slopes, the one towards the light lighter. */
static void hills(gfx *g, int x0, int w, int y, int tall, int count, uint32_t light, uint32_t dark)
{
    const float step = (float)w / (float)count;
    for (int i = 0; i <= count; ++i) {
        const float x = (float)x0 + step * (float)i, top = (float)y - facet_hill(i) * (float)tall;
        const float l = fmaxf(x - 0.95f * step, (float)x0), r = fminf(x + 0.95f * step, (float)(x0 + w));
        const float mid = fminf(x + 0.2f * step, r);
        if (l < x)
            gfx_tri(g, l, (float)y, x, top, mid, (float)y, light);
        if (mid < r)
            gfx_tri(g, mid, (float)y, x, top, r, (float)y, dark);
    }
}

/* The floor between y0 and y1: every other triangle, coming towards us a row a beat. */
static void ground_of(gfx *g, int x0, int w, int y0, int y1, double beats, int cols, uint32_t a, uint32_t b)
{
    const double on = beats < 0.0 ? 0.0 : beats - floor(beats);
    const int row0 = (int)fmod(beats < 0.0 ? 0.0 : floor(beats), 2.0);
    const float mid = (float)x0 + 0.5f * (float)w, tall = (float)(y1 - y0);
    for (int k = -1; k < FLOOR_LINES; ++k) {
        const float u = k < 0 ? 0.0f : facet_floor(k, FLOOR_LINES, on), v = facet_floor(k + 1, FLOOR_LINES, on);
        if (v <= u)
            continue;
        const float yu = floorf((float)y0 + u * tall), yv = floorf((float)y0 + v * tall);
        const float su = (0.35f + 1.3f * u) * (float)w / (float)cols, sv = (0.35f + 1.3f * v) * (float)w / (float)cols;
        for (int i = -cols; i < cols; ++i) {
            const float ul = mid + su * (float)i, vl = mid + sv * (float)i;
            if (fmaxf(ul + su, vl + sv) <= (float)x0 || fminf(ul, vl) >= (float)(x0 + w))
                continue;
            gfx_tri(g, ul, yu, vl, yv, vl + sv, yv, (i + k + row0) & 1 ? a : b);
        }
    }
}

static void facet_back(gfx *g, const mat_scene *c)
{
    gfx_clear(g, c->ground);
    const int hz = c->horizon;
    hills(g, 0, c->w, hz, hz / 4, c->degrade ? 5 : 9, material_mix(c->ground, c->glow, 0.15 + 0.05 * c->bar),
          material_mix(c->ground, c->glow, 0.07));
    gfx_rect(g, 0, hz, c->w, 1, material_mix(c->ground, c->glow, 0.28));
    ground_of(g, 0, c->w, hz + 1, c->h, c->beats, c->degrade ? 5 : FLOOR_COLS, material_mix(c->ground, c->glow, 0.10),
              material_mix(c->ground, c->glow, 0.05));
}

static void facet_shadow(gfx *g, float cx, float feet, float size, float lift)
{
    if (size > 120.0f)
        return;
    const float w = size * (lift > 2.0f ? 0.38f : 0.5f);
    const float p[12] = { cx - w, feet, cx - 0.5f * w, feet - 4.0f, cx + 0.5f * w, feet - 4.0f, cx + w, feet,
                          cx + 0.5f * w, feet + 4.0f, cx - 0.5f * w, feet + 4.0f };
    gfx_poly(g, p, 6, SC_RGB(0x07080D));
}

static void facet_dot(gfx *g, float cx, float cy, float r, uint32_t argb)
{
    const float p[8] = { cx, cy - r, cx + r, cy, cx, cy + r, cx - r, cy };
    gfx_poly(g, p, 4, argb);
}

static void facet_window(gfx *g, const SDL_Rect *r, double beats)
{
    const int hz = r->h * 55 / 100;
    gfx_clip(g, r);
    gfx_rect(g, r->x, r->y, r->w, r->h, GROUND);
    hills(g, r->x, r->w, r->y + hz, hz / 2, 5, material_mix(GROUND, ACCENT, 0.24), material_mix(GROUND, ACCENT, 0.11));
    ground_of(g, r->x, r->w, r->y + hz, r->y + r->h, beats, 6, material_mix(GROUND, ACCENT, 0.16), material_mix(GROUND, ACCENT, 0.08));
    gfx_clip(g, NULL);
}

/* The sky in large flat triangles that meet at the horizon. */
static void facet_sky(gfx *g, const mat_sky *s)
{
    enum { PARTS = 6 };
    const float hz = s->horizon > 0.0f ? s->horizon : 0.5f * (float)s->h, step = (float)s->w / (float)PARTS;
    gfx_clear(g, s->night);
    for (int i = 0; i < PARTS; ++i)
        gfx_tri(g, step * (float)i, hz, step * ((float)i + 0.5f), hz * (0.35f + 0.3f * facet_hill(i)), step * (float)(i + 1), hz,
                material_mix(s->night, s->far, i & 1 ? 0.45 : 0.7));
    gfx_rect(g, 0, (int)hz, s->w, s->h - (int)hz, s->far);
}

static void facet_flat(gfx *g, const float *pts, int n, uint32_t argb, uint32_t ground, int land)
{
    facet_fan f;
    if (land) {
        gfx_poly(g, pts, n, argb);
        return;
    }
    facet_plan(pts, n, -1, 0.62, -1, 0.0f, &f);
    for (int k = 0; k < f.n; ++k) {
        const int q = (k + 1) % f.n;
        gfx_tri(g, f.cx, f.cy, f.x[k], f.y[k], f.x[q], f.y[q], material_mix(argb, ground, 0.2 - 0.2 * (double)f.light[k]));
    }
}

const material material_facet = {
    "facet", facet_pose, facet_fill, facet_edge, facet_ring, facet_burst, facet_back, facet_shadow,
    NULL, NULL, facet_dot, facet_window, NULL, NULL, facet_sky, facet_flat, 0, LETTERS_WIDE, PLATE_BEVEL, GROUND, ACCENT
};
