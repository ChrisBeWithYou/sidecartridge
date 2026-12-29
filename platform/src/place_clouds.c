/* The 16-bit sampler's place: high over an unknown map at dusk. That machine could turn a flat map and lay it
 * down, line by line, give every line of the sky a colour of its own and mix two layers; so here the land
 * turns slowly under the flower and clouds you can see through hang at the sides. The light along the horizon
 * is the chord's. See place.h. */
#include "place.h"
#include "place_shape.h"
#include "theme.h"

#include <math.h>

#define LINE 4    /* pixels of one line of sky and map */
#define DEEP 142  /* from the horizon to the players' feet */

static void sky(gfx *g, const mat_scene *c, int hz)
{
    for (int y = 0; y < hz; y += LINE) {
        const float low = 1.0f - (float)(hz - y) / 44.0f;
        uint32_t tone = SC_RGB(sea_sky((float)y / (float)hz));
        if (low > 0.0f) /* the last of the light takes the chord's colour */
            tone = material_mix(tone, c->glow, (0.45 + 0.15 * c->bar) * (double)low);
        gfx_rect(g, 0, y, c->w, LINE, tone);
    }
}

static void map(gfx *g, const mat_scene *c, int hz)
{
    static const uint32_t kind[MAP_KINDS] = { SC_RGB(0x1E3C6A), SC_RGB(0xC8A878), SC_RGB(0x3E6A52), SC_RGB(0x284A44) };
    const double turn = 6.283185307 * fmod(c->beats / 128.0, 1.0), on = fmod(0.5 * c->beats, (double)MAP_SIZE);
    const float si = (float)sin(turn), co = (float)cos(turn);
    const float haze = 40.0f + 24.0f * c->level.bass;
    const int line = c->degrade ? 2 * LINE : LINE;
    for (int y = hz; y < c->h; y += line) {
        const float down = (float)(y - hz), far = 1900.0f / (down + 12.0f), wide = far / 400.0f;
        const double fog = 0.85 * fmax(0.0, 1.0 - (double)(down / haze));
        const int step = down < 24.0f ? 16 : down < 60.0f ? 8 : 4;
        uint32_t tone[MAP_KINDS];
        for (int k = 0; k < MAP_KINDS; ++k)
            tone[k] = material_mix(kind[k], SC_RGB(SEA_ROSE), fog);
        /* the map's place at the left end of the line, and how it goes on from step to step */
        float mx = -c->cx * wide * co - 1.3f * far * si + 9.0f - (float)(on * (double)si);
        float my = -c->cx * wide * si + 1.3f * far * co + 3.0f + (float)(on * (double)co);
        const float dx = (float)step * wide * co, dy = (float)step * wide * si;
        int from = 0, last = map_at((int)floorf(mx), (int)floorf(my));
        for (int x = step; x < c->w; x += step) {
            mx += dx;
            my += dy;
            const int now = map_at((int)floorf(mx), (int)floorf(my));
            if (now == last)
                continue;
            gfx_rect(g, from, y, x - from, line, tone[last]);
            from = x;
            last = now;
        }
        gfx_rect(g, from, y, c->w - from, line, tone[last]);
    }
}

static void cloud(gfx *g, int which, int x, int y)
{
    for (int i = 0; i < CLOUD_ROWS; ++i) {
        int a[CLOUD_SPANS], b[CLOUD_SPANS];
        const int n = cloud_row(which, i, a, b);
        for (int k = 0; k < n; ++k)
            gfx_rect(g, x + a[k], y + 4 * i, b[k] - a[k], 4, SC_ALPHA(SEA_CLOUD, i < 3 ? 140 : 112));
    }
}

static void clouds(gfx *g, const mat_scene *c)
{
    const int hz = c->feet - DEEP;
    sky(g, c, hz);
    map(g, c, hz);
    if (c->degrade)
        return;
    const float sway = sinf(6.2831853f * (float)fmod(c->beats / 32.0, 1.0)), near = 14.0f * c->level.loudest;
    cloud(g, 0, (int)(c->cx - 256.0f + 10.0f * sway), hz - 24);
    cloud(g, 1, (int)(c->cx + 268.0f - 26.0f * sway - near), hz - 46);
}

static uint32_t ground(int hue)
{
    (void)hue;
    return SC_RGB(SEA_PLATE);
}

static uint32_t wave(int hue)
{
    (void)hue;
    return SC_RGB(SEA_FRAME);
}

static void plate(gfx *g, int x, int y, int w, int h, int hue)
{
    (void)hue;
    place_round(g, x, y, w, h, 10, SC_RGB(SEA_FRAME));
    place_round(g, x + 2, y + 2, w - 4, h - 4, 8, SC_RGB(SEA_PLATE));
    place_round(g, x + 4, y + 4, w - 8, h - 8, 7, SC_RGB(SEA_FRAME_IN));
    place_round(g, x + 5, y + 5, w - 10, h - 10, 6, SC_RGB(SEA_PLATE));
}

const mat_place place_clouds = { "cloud sea", clouds, ground, wave, plate, SC_RGB(SEA_EMPTY), 0, 0 };
