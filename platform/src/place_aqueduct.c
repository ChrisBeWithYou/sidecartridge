/* The 16-bit FM chip's place: a fast run past high arches over the water, at noon. Its machine had two planes
 * whose every line could move at a speed of its own, and few, hard colours; so the sky stands in four steps
 * woven into each other, the arches run, and the water runs faster the nearer it is. The glints on it are the
 * chord's. See place.h. */
#include "place.h"
#include "place_shape.h"
#include "theme.h"

#include <math.h>

#define PX   2
#define DEEP 112  /* from the water's edge to the players' feet */
#define ARCH 64

static const uint32_t blue[4] = { SC_RGB(0x16388A), SC_RGB(0x1A439A), SC_RGB(0x1E4FA8), SC_RGB(0x2C62B8) };

static void sky(gfx *g, const mat_scene *c, int down)
{
    gfx_clear(g, blue[0]);
    for (int i = 1; i < 4; ++i) {
        const int y = down * i / 4 & ~1;
        for (int k = 0; k < 6; ++k) /* lines of the next tone, closer and closer */
            gfx_rect(g, 0, y - 36 + 6 * k, c->w, k < 3 ? 2 : 4, blue[i]);
        gfx_rect(g, 0, y, c->w, down - y, blue[i]);
    }
}

static void cloud(gfx *g, int which, int x, int y)
{
    for (int i = 0; i < CLOUD_ROWS; ++i) {
        int a[CLOUD_SPANS], b[CLOUD_SPANS];
        const int n = cloud_row(which, i, a, b);
        for (int k = 0; k < n; ++k)
            gfx_rect(g, x + a[k], y + 4 * i, b[k] - a[k], 4, i < 5 || (i < 7 && (i & 1)) ? SC_RGB(0xB8D0F0) : SC_RGB(0x7FA8E0));
    }
}

static void cliffs(gfx *g, const mat_scene *c, int foot, int on)
{
    for (int x = -(on % 8); x < c->w; ) {
        const int h = paper_far((2 * (x + on)) % PAPER_PERIOD) - 92;
        int x1 = x + 8;
        while (x1 < c->w && paper_far((2 * (x1 + on)) % PAPER_PERIOD) - 92 == h)
            x1 += 8;
        gfx_rect(g, x, foot - h, x1 - x, h, SC_RGB(0x3A4C9C));
        gfx_rect(g, x, foot - h, x1 - x, 6, SC_RGB(0x5868B4));
        gfx_rect(g, x, foot - h + 10, x1 - x, PX, SC_RGB(0x5868B4));
        x = x1;
    }
}

/* The arches, dark where they pass behind the flower. */
static void arches(gfx *g, const mat_scene *c, int foot, int on)
{
    const int top = foot - 80;
    for (int x = -(on % ARCH) - ARCH; x < c->w; x += ARCH) {
        const float away = fabsf((float)(x + ARCH / 2) - c->cx) / c->scale;
        const int dim = away < 136.0f;
        const uint32_t face = SC_RGB(dim ? 0x8A5230 : 0xC88A4C), shade = SC_RGB(dim ? 0x5E3828 : 0x8A5230), light = SC_RGB(dim ? 0xA86C40 : 0xF0C888);
        gfx_rect(g, x, top, ARCH, 20, face);
        gfx_rect(g, x, top, ARCH, 4, light);
        gfx_rect(g, x, top + 12, ARCH, PX, shade);
        gfx_rect(g, x, top + 20, 14, 60, face);
        gfx_rect(g, x + 14, top + 20, 6, 60, shade);
        for (int i = 0; i < 5; ++i) { /* the round of the arch, in steps */
            static const int in[5] = { 14, 9, 6, 3, 1 };
            gfx_rect(g, x + 20, top + 20 + 4 * i, in[i], 4, shade);
            gfx_rect(g, x + ARCH - in[i], top + 20 + 4 * i, in[i], 4, face);
        }
        gfx_rect(g, x - 2, foot - 8, 24, 8, shade);
    }
}

static void sea(gfx *g, const mat_scene *c, int y0)
{
    const uint32_t glint = material_mix(SC_RGB(0x48B0A8), c->glow, 0.65);
    for (int i = 0; i < 14; ++i) {
        const int y = y0 + 8 * i, gap = 52 + 9 * i, wide = 10 + 3 * i;
        const int on = place_scroll(c->beats, 24 + 6 * i, PX) + (int)(6.0f * c->level.bass * sinf(0.9f * (float)i + 1.5707963f * (float)fmod(c->beats, 4.0)));
        gfx_rect(g, 0, y, c->w, 8, i & 1 ? SC_RGB(0x0A4A5C) : SC_RGB(0x0E6A70));
        const int first = (on + 31 * i) / gap;
        for (int k = 0, x = -((on + 31 * i) % gap); x < c->w && !c->degrade; x += gap, ++k)
            if (place_pick(first + k, i, 100) < 34 + (int)(50.0f * c->level.loudest))
                gfx_rect(g, x, y + 2, wide, i < 5 ? 2 : 4, glint);
    }
}

static void aqueduct(gfx *g, const mat_scene *c)
{
    const int foot = c->feet - DEEP;
    sky(g, c, foot);
    const float sway = sinf(6.2831853f * (float)fmod(c->beats / 64.0, 1.0));
    cloud(g, 0, (int)(c->cx - 246.0f + 16.0f * sway), foot - 176);
    cloud(g, 1, (int)(c->cx + 262.0f + 16.0f * sway), foot - 148);
    cliffs(g, c, foot, place_scroll(c->beats, 8, PX));
    arches(g, c, foot, place_scroll(c->beats, 24, PX));
    sea(g, c, foot);
    const double bar = fmod(c->beats, 4.0);
    if (c->beats > 0.0 && bar < 0.8 && !c->degrade) { /* a mast flashes past */
        const int x = (int)((1.0 - bar / 0.8) * (double)(c->w + 80)) - 40;
        gfx_rect(g, x, foot - 200, 14, 300, SC_RGB(0x2A1C34));
        gfx_rect(g, x, foot - 200, 4, 300, SC_RGB(0x5A3A54));
        gfx_rect(g, x - 28, foot - 180, 70, 8, SC_RGB(0x2A1C34));
    }
    const int quay = place_scroll(c->beats, 96, PX);
    gfx_rect(g, 0, c->feet - 4, c->w, c->h - c->feet + 4, SC_RGB(0x5A3A34));
    gfx_rect(g, 0, c->feet - 4, c->w, 4, SC_RGB(0xF0C888));
    gfx_rect(g, 0, c->feet, c->w, 4, SC_RGB(0xC88A4C));
    for (int x = -(quay % 96); x < c->w; x += 96)
        gfx_rect(g, x, c->feet + 4, 6, c->h - c->feet - 4, SC_RGB(0x2A1C34));
}

static uint32_t ground(int hue)
{
    (void)hue;
    return SC_RGB(0x0B1030);
}

static uint32_t wave(int hue)
{
    (void)hue;
    return SC_RGB(0xE8F0FF);
}

/* Bevelled, the right edge on a slant. */
static void plate(gfx *g, int x, int y, int w, int h, int hue)
{
    static const uint32_t tone[3] = { SC_RGB(0xF0C888), SC_RGB(0x8A5230), SC_RGB(0x0A0C1C) };
    (void)hue;
    for (int i = 0; i < 3; ++i) {
        const float a = (float)(x + 2 * i), b = (float)(y + 2 * i), r = (float)(x + w - 2 * i), l = (float)(y + h - 2 * i);
        const float q[8] = { a, b, r + 5.0f, b, r - 5.0f, l, a, l };
        gfx_poly(g, q, 4, tone[i]);
    }
}

const mat_place place_aqueduct = { "aqueduct noon", aqueduct, ground, wave, plate, SC_RGB(0x14285E), 0, 1 };
