/* The shell material, for the FM engines: every shape is a set of nested wavy outlines, the
 * seat's colour outside and light inside. A hit starts new shells at the middle; they
 * travel outward, the edge shivers, and both ring on longer than a block does. At the end
 * of a hit each shell has moved exactly one place, so the shape comes to rest without a
 * jump. See material.h. */
#include "material.h"
#include "theme.h"

#include <math.h>

#define PI_F       3.14159265f
#define MAX_PTS    48
#define SHELLS     3
#define WAVE_PX    30.0f  /* length of one wave along the outline */
#define SMALL_SIZE 30.0f  /* below this a shape keeps one shell and no waves */

typedef struct outline {
    float pts[2 * MAX_PTS]; /* the resting outline, waves included */
    float cx, cy;           /* what the shells grow from */
    float size;             /* mean distance from there */
    int   n;
} outline;

/* Walks the polygon in even steps and lays a wave along it. */
static void trace(const mat_shape *s, float shiver, outline *o)
{
    float total = 0.0f, x0 = 1e9f, x1 = -1e9f;
    o->cx = o->cy = 0.0f;
    for (int i = 0, j = s->n - 1; i < s->n; j = i++) {
        float dx = s->pts[2 * i] - s->pts[2 * j], dy = s->pts[2 * i + 1] - s->pts[2 * j + 1];
        float len = sqrtf(dx * dx + dy * dy);
        total += len;
        o->cx += len * 0.5f * (s->pts[2 * i] + s->pts[2 * j]);
        o->cy += len * 0.5f * (s->pts[2 * i + 1] + s->pts[2 * j + 1]);
        if (s->pts[2 * i] < x0) x0 = s->pts[2 * i];
        if (s->pts[2 * i] > x1) x1 = s->pts[2 * i];
    }
    if (total < 1.0f)
        total = 1.0f;
    o->cx /= total;
    o->cy /= total;
    if (s->axis) { /* petals open from the root, like a scallop */
        o->cx = s->bx + 0.30f * (s->tx - s->bx);
        o->cy = s->by + 0.30f * (s->ty - s->by);
    }
    int small = total < 3.5f * SMALL_SIZE;
    int waves = small ? 0 : (int)(total / WAVE_PX + 0.5f);
    if (waves > MAX_PTS / 6) waves = MAX_PTS / 6;
    int n = small ? 16 : 6 * waves;
    if (n < 16) n = 16;
    if (n > MAX_PTS) n = MAX_PTS;
    float swing = small ? 0.0f : 1.3f + 2.2f * shiver, sum = 0.0f;

    int i = 0;
    float walked = 0.0f, len = 0.0f, ax = 0.0f, ay = 0.0f, dx = 0.0f, dy = 0.0f;
    for (int k = 0; k < n; ++k) {
        float at = total * (float)k / (float)n;
        while (i == 0 || (walked + len < at && i < s->n)) {
            walked += len;
            int b = (i + 1) % s->n;
            ax = s->pts[2 * i];
            ay = s->pts[2 * i + 1];
            dx = s->pts[2 * b] - ax;
            dy = s->pts[2 * b + 1] - ay;
            len = sqrtf(dx * dx + dy * dy);
            ++i;
        }
        float u = len > 0.0f ? (at - walked) / len : 0.0f;
        float x = ax + dx * u - o->cx, y = ay + dy * u - o->cy, r = sqrtf(x * x + y * y);
        float f = r > 1.0f
                      ? 1.0f + swing * sinf(2.0f * PI_F * (float)(waves * k) / (float)n) / r : 1.0f;
        o->pts[2 * k] = x * f;
        o->pts[2 * k + 1] = y * f;
        sum += r;
    }
    o->n = n;
    o->size = sum / (float)n > 1.0f ? sum / (float)n : 1.0f;
}

/* The outline at a part f of its size. */
static void at_size(const outline *o, float f, float *pts)
{
    for (int k = 0; k < o->n; ++k) {
        pts[2 * k] = o->cx + o->pts[2 * k] * f;
        pts[2 * k + 1] = o->cy + o->pts[2 * k + 1] * f;
    }
}

static void shell(gfx *g, const outline *o, float f, float thick, uint32_t c)
{
    float out[2 * MAX_PTS], in[2 * MAX_PTS];
    float g0 = f - thick / o->size;
    at_size(o, f, out);
    at_size(o, g0 > 0.0f ? g0 : 0.0f, in);
    gfx_band(g, out, in, o->n, c);
}

static void solid(gfx *g, const outline *o, float f, uint32_t c)
{
    float pts[2 * MAX_PTS];
    at_size(o, f, pts);
    gfx_fan(g, o->cx, o->cy, pts, o->n, c);
}

/* Rings on: a slower start of the fall than the decay it comes from, the same end. */
static double shell_pose(double d)
{
    return d * (2.0 - d);
}

static void shell_fill(gfx *g, const mat_shape *s)
{
    const uint32_t ink = theme_dark.ink;
    outline o;
    float hit = (float)s->hit;
    trace(s, hit, &o);
    if (s->keyline)
        solid(g, &o, 1.0f + 4.0f / o.size, s->ground);
    if (o.n == 16 && o.size < 0.6f * SMALL_SIZE) { /* a copy, a bud's petal */
        solid(g, &o, 1.0f, s->colour);
        shell(g, &o, 0.66f, 2.0f, material_mix(s->colour, s->ground, 0.6));
        return;
    }

    solid(g, &o, 1.0f, material_mix(s->colour, s->ground, 0.66 - 0.22 * s->hit));
    /* how far the shells have travelled: with the hit, and in a petal also with the beat */
    float go = s->hit > 0.0 ? 1.0f - hit : 0.0f;
    if (s->axis && s->hit <= 0.0 && s->phase < 1.0)
        go = (float)(s->phase * (2.0 - s->phase));
    int count = s->degrade ? SHELLS - 1 : SHELLS;
    for (int k = -1; k < count; ++k) { /* one more is born inside while they travel */
        float f = ((float)k + 0.55f + go) / ((float)count + 0.55f);
        if (f < 0.08f) continue;
        if (f > 1.0f) f = 1.0f;
        shell(g, &o, f, 3.0f + 1.5f * hit, material_mix(ink, s->colour, (double)f));
    }
    shell(g, &o, 1.0f, 4.0f + 1.5f * hit, material_mix(s->colour, ink, 0.45 * s->hit));
    solid(g, &o, 0.13f + 0.07f * hit, ink);
}

static void shell_edge(gfx *g, const mat_shape *s)
{
    outline o;
    trace(s, 0.0f, &o);
    if (s->keyline)
        solid(g, &o, 1.0f + 4.0f / o.size, s->ground);
    if (s->backing)
        solid(g, &o, 1.0f, s->backing);
    shell(g, &o, 1.0f, 3.0f, s->colour);
}

static void shell_ring(gfx *g, float cx, float cy, float r, float thick, uint32_t argb)
{
    float rim[4][2 * MAX_PTS];
    const float at[4] = { r, r - thick, r - 2.2f * thick, r - 2.7f * thick };
    for (int i = 0; i < MAX_PTS; ++i) {
        float a = 2.0f * PI_F * (float)i / (float)MAX_PTS, c = cosf(a), n = sinf(a);
        float w = r > 24.0f ? 1.0f + 0.018f * sinf(8.0f * a) : 1.0f;
        for (int k = 0; k < 4; ++k) {
            float d = at[k] > 0.0f ? at[k] * w : 0.0f;
            rim[k][2 * i] = cx + d * c;
            rim[k][2 * i + 1] = cy + d * n;
        }
    }
    gfx_band(g, rim[0], rim[1], MAX_PTS, argb);
    gfx_band(g, rim[2], rim[3], MAX_PTS, argb); /* its echo */
}

static void shell_burst(gfx *g, float cx, float cy, float size, float dist, uint32_t argb)
{
    if (dist < 1.0f)
        return;
    for (int i = 0; i < 5; ++i) {
        float a = PI_F * (1.1f + 0.2f * (float)i), r = 0.5f * size + dist;
        gfx_ring(g, cx + cosf(a) * r, cy + sinf(a) * r, 2.0f, 5.0f, 10, argb);
    }
}

const material material_shell = {
    "shell", shell_pose, shell_fill, shell_edge, shell_ring, shell_burst
};
