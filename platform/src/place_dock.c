/* The 32-bit disc era's place: a harbour at night, seen by a fixed camera that cuts to another view on every bar.
 * Few triangles whose corners sit on whole pixels, two lamps that paint what is near them, and black beyond.
 * The glints on the water are the chord's. See place.h. */
#include "place.h"
#include "place_shape.h"
#include "theme.h"

#include <math.h>

#define ORANGE SC_RGB(0xF0903C)

/* A view: how much larger, how far to the side, and how high above the players' feet the quay ends. */
typedef struct view { float zoom, off, edge; } view;

static float snap(float v)
{
    return 2.0f * floorf(0.5f * v + 0.5f);
}

static void quad(gfx *g, float ax, float ay, float bx, float by, float cx, float cy, float dx, float dy, uint32_t argb)
{
    const float q[8] = { snap(ax), snap(ay), snap(bx), snap(by), snap(cx), snap(cy), snap(dx), snap(dy) };
    gfx_poly(g, q, 4, argb);
}

/* A container standing on y, its long side to us and one end (dir: which) going back. */
static void box(gfx *g, float x, float y, float w, float h, int dir, uint32_t colour, double lit)
{
    const float d = 0.3f * w * (float)dir, up = 0.22f * h, l = x - 0.5f * w, r = x + 0.5f * w, e = dir > 0 ? r : l;
    const uint32_t front = material_mix(material_mix(SC_RGB(0x07080C), colour, 0.75), ORANGE, 0.3 * lit);
    quad(g, l, y - h, r, y - h, r + d, y - h - up, l + d, y - h - up, material_mix(front, ORANGE, 0.22 * lit));
    quad(g, e, y, e + d, y - up, e + d, y - h - up, e, y - h, material_mix(front, SC_RGB(0x07080C), 0.55));
    quad(g, l, y, r, y, r, y - h, l, y - h, front);
    for (int i = 1; i < 6; ++i) /* ribs */
        gfx_rect(g, (int)snap(l + w * (float)i / 6.0f), (int)snap(y - h + 4.0f), 2, (int)snap(h - 8.0f), material_mix(front, SC_RGB(0x07080C), 0.4));
}

static void lamp(gfx *g, float x, float y, float tall, double on)
{
    const uint32_t post = SC_RGB(0x3A3C44);
    gfx_rect(g, (int)snap(x) - 2, (int)snap(y - tall), 4, (int)snap(tall), post);
    const float head = y - tall, cone[6] = { x, head, x + 0.62f * tall, y, x - 0.62f * tall, y };
    gfx_poly(g, cone, 3, SC_ALPHA(0xF0903C, (uint32_t)(26.0 * on)));
    gfx_disc(g, x, head, 22.0f, 10, SC_ALPHA(0xF0903C, (uint32_t)(50.0 * on)));
    gfx_disc(g, x, head, 8.0f, 8, SC_RGB(0xFFE0A8));
}

static void dock(gfx *g, const mat_scene *c)
{
    enum { COLS = 14, ROWS = 4 };
    static const view cut[3] = { { 1.0f, 0.0f, 96.0f }, { 1.12f, 34.0f, 84.0f }, { 1.12f, -34.0f, 112.0f } };
    static const uint32_t paint[3] = { SC_RGB(0x9A4632), SC_RGB(0x3A7474), SC_RGB(0x8A7434) };
    const int bar = (int)(c->beats / 4.0), beat = (int)c->beats;
    const view v = cut[bar % 3];
    const float feet = (float)c->feet, edge = feet - v.edge;
    const double flicker = 0.92 + 0.08 * (double)((beat ^ (beat >> 2)) & 1);
    const float at[2] = { c->cx + v.zoom * -232.0f + v.off, c->cx + v.zoom * 236.0f + v.off };

    gfx_clear(g, SC_RGB(0x07080C));
    /* the far shore and the water */
    for (int i = 0; i < 26; ++i)
        gfx_rect(g, (int)snap((float)(c->w * i) / 26.0f + v.off * 0.3f + (float)place_pick(i, 3, 14)), (int)(edge - 50.0f) - 2 * place_pick(i, 4, 4), 2, 2,
                 place_pick(i, 5, 3) ? SC_RGB(0x6A5030) : SC_RGB(0x3E5A6A));
    gfx_rect(g, 0, (int)edge - 46, c->w, 48, SC_RGB(0x0C1C24));
    const int glints = 3 + (int)(7.0f * c->level.loudest);
    for (int i = 0; i < glints; ++i) {
        const int x = place_pick(i, 11, c->w - 60) + 4 * place_pick(beat / 2, i, 5), y = (int)edge - 42 + place_pick(i, 12, 9) * 4 + (int)(4.0f * c->level.bass);
        for (int k = 0; k < 3; ++k) /* woven */
            gfx_rect(g, x + 4 * (k & 1), y + 2 * k, 34 - 8 * k, 2, material_mix(SC_RGB(0x0C1C24), c->glow, 0.75 - 0.15 * (double)k));
    }
    /* a crane at the back */
    const float kx = c->cx + v.zoom * 190.0f + v.off, ky = edge - 4.0f;
    const uint32_t steel = SC_RGB(0x8A6224);
    gfx_line(g, kx - 26.0f, ky, kx - 14.0f, ky - 150.0f, 4.0f, steel);
    gfx_line(g, kx + 26.0f, ky, kx + 14.0f, ky - 150.0f, 4.0f, steel);
    gfx_line(g, kx - 22.0f, ky - 50.0f, kx + 18.0f, ky - 100.0f, 3.0f, steel);
    gfx_line(g, kx - 60.0f, ky - 150.0f, kx + 120.0f, ky - 166.0f, 5.0f, steel);
    gfx_line(g, kx - 48.0f, ky - 150.0f, kx - 48.0f, ky - 96.0f, 2.0f, steel);
    /* the quay, each triangle lit by what is near it */
    for (int r = 0; r < ROWS; ++r) {
        const float u0 = (float)(r * r) / (float)(ROWS * ROWS), u1 = (float)((r + 1) * (r + 1)) / (float)(ROWS * ROWS);
        const float y0 = snap(edge + u0 * ((float)c->h - edge)), y1 = snap(edge + u1 * ((float)c->h - edge));
        const float s0 = (0.75f + 0.75f * u0) * (float)c->w / (float)(COLS - 4), s1 = (0.75f + 0.75f * u1) * (float)c->w / (float)(COLS - 4);
        for (int k = 0; k < COLS; ++k) {
            const float o = (float)k - 0.5f * (float)COLS, mid = c->cx + v.off;
            const float p[4][2] = { { snap(mid + o * s0), y0 }, { snap(mid + (o + 1.0f) * s0), y0 }, { snap(mid + (o + 1.0f) * s1), y1 }, { snap(mid + o * s1), y1 } };
            for (int half = 0; half < 2; ++half) {
                const int a = 0, b = half ? 2 : 1, d = half ? 3 : 2;
                const float mx = (p[a][0] + p[b][0] + p[d][0]) / 3.0f, my = (p[a][1] + p[b][1] + p[d][1]) / 3.0f;
                float near = 0.0f;
                for (int l = 0; l < 2; ++l) {
                    const float dx = (mx - at[l]) / 150.0f, dy = (my - feet + 20.0f) / 70.0f;
                    near += 1.0f / (1.0f + 2.5f * (dx * dx + dy * dy));
                }
                gfx_tri(g, p[a][0], p[a][1], p[b][0], p[b][1], p[d][0], p[d][1],
                        material_mix((r + k + half) & 1 ? SC_RGB(0x2A2C34) : SC_RGB(0x343640), SC_RGB(0xC46A24), flicker * fmin(0.62 * (double)near, 0.7)));
            }
        }
    }
    /* containers, never nearer to the middle than the flower reaches */
    const float base = edge + 14.0f, size = 92.0f * v.zoom;
    const float left = fminf(c->cx - 250.0f * v.zoom + v.off, c->cx - 214.0f), right = fmaxf(c->cx + 262.0f * v.zoom + v.off, c->cx + 226.0f);
    box(g, left, base, size, 44.0f, 1, paint[0], flicker);
    box(g, left - 14.0f, base - 44.0f, size, 44.0f, 1, paint[1], 0.6 * flicker);
    box(g, left + 6.0f, base - 88.0f, size, 44.0f, 1, paint[2], 0.35 * flicker);
    box(g, right, base, size, 44.0f, -1, paint[2], flicker);
    box(g, right + 12.0f, base - 44.0f, size, 44.0f, -1, paint[0], 0.6 * flicker);
    lamp(g, at[0] + 66.0f, base + 22.0f, 170.0f, flicker);
    lamp(g, at[1] - 62.0f, base + 22.0f, 150.0f, flicker);
}

static uint32_t ground(int hue)
{
    (void)hue;
    return SC_RGB(0x07080C);
}

static uint32_t wave(int hue)
{
    (void)hue;
    return SC_RGB(0xD8DCE4);
}

/* No box: a dark that fades towards the middle, and a line under the words. */
static void plate(gfx *g, int x, int y, int w, int h, int hue)
{
    const int left = x < 60;
    const float in = (float)(left ? x + w - 26 : x + 26), out = (float)(left ? x : x + w), end = (float)(left ? x + w + 20 : x - 20);
    const float a[4] = { in, (float)y, in, (float)(y + h) }, b[4] = { end, (float)y, end, (float)(y + h) };
    (void)hue;
    gfx_rect(g, (int)(left ? out : in), y, (int)fabsf(in - out), h, SC_RGB(0x08090C));
    gfx_shade(g, a, b, 2, 0, SC_RGB(0x08090C), SC_ALPHA(0x08090C, 0));
    gfx_rect(g, x, y + h, w, 2, ORANGE);
}

const mat_place place_dock = { "dock seven", dock, ground, wave, plate, SC_RGB(0x1A1C24), 0, 0 };
