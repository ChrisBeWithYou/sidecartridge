/* The two-operator FM chip's place: a painted cavern in which nothing moves and everything lives. The machine it
 * sat in could not scroll, but it could change its palette in no time, so water and fire run by their colours
 * alone. The players stand on a panel like pieces on a shelf; the light in the pool is the chord's. See place.h. */
#include "place.h"
#include "place_shape.h"
#include "theme.h"

#include <math.h>

#define COL 8 /* pixels a step of rock is wide */

/* One plane of rock hanging from the ceiling and standing on the floor, with a line of light along its edge. */
static void rock(gfx *g, const mat_scene *c, int plane, uint32_t body, uint32_t edge)
{
    for (int x = 0; x < c->w;) {
        const int down = cave_ceiling(plane, x, c->w), up = cave_floor(plane, x, c->w);
        int x1 = x + COL;
        while (x1 < c->w && cave_ceiling(plane, x1, c->w) == down && cave_floor(plane, x1, c->w) == up)
            x1 += COL;
        gfx_rect(g, x, 0, x1 - x, down, body);
        gfx_rect(g, x, down, x1 - x, 4, edge);
        if (up > 0) {
            gfx_rect(g, x, c->feet - up, x1 - x, up, body);
            gfx_rect(g, x, c->feet - up, x1 - x, 4, edge);
        }
        x = x1;
    }
}

static const uint32_t water[FALLS_COLOURS] = { SC_RGB(0x0E2A40), SC_RGB(0x14405A), SC_RGB(0x1E5C78), SC_RGB(0x2E7C94), SC_RGB(0x4CA0B0), SC_RGB(0x8CD0D8), SC_RGB(0x4CA0B0), SC_RGB(0x1E5C78) };

static int clock_of(double beats, int steps, int round)
{
    return (int)fmod(floor((beats > 0.0 ? beats : 0.0) * (double)steps + 1e-6), (double)round);
}

static void torch(gfx *g, int x, int y, int on, int tall)
{
    static const uint32_t fire[5] = { SC_RGB(0xF8E090), SC_RGB(0xF0A030), SC_RGB(0xD85C18), SC_RGB(0x8C2410), SC_RGB(0x401008) };
    gfx_disc(g, (float)x, (float)y - 16.0f, 52.0f, 20, SC_ALPHA(0xD85C18, 26));
    gfx_disc(g, (float)x, (float)y - 16.0f, 30.0f, 16, SC_ALPHA(0xF0A030, 34));
    gfx_rect(g, x - 4, y, 8, 40, SC_RGB(0x2A1A14));
    gfx_rect(g, x - 10, y, 20, 8, SC_RGB(0x8C8C94));
    for (int i = 0; i < tall; ++i) { /* the flame keeps its shape, the fire climbs in it */
        const int half = i == 0 ? 6 : 8 - 8 * i / (tall + 1);
        gfx_rect(g, x - half + ((i & 1) ? 2 : 0), y - 6 * (i + 1), 2 * half, 6, fire[(i + 5 - on) % 5 < 3 ? (i + 5 - on) % 5 : i > tall / 2 ? 3 : 1]);
    }
}

static void falls(gfx *g, const mat_scene *c)
{
    const int run = clock_of(c->beats, 4, FALLS_COLOURS), still = clock_of(c->beats, 2, FALLS_COLOURS), cx = c->w / 2;
    const int pool = c->feet - 104, bright = c->level.loudest > 0.5f ? 1 : 0;
    gfx_clear(g, SC_RGB(CAVE_FAR));
    rock(g, c, 0, SC_RGB(CAVE_MIDDLE), SC_RGB(CAVE_NEAR));
    /* the pool: level streaks, every other one running back; the brightest have the chord's colour */
    for (int row = 0; row < 12; ++row) {
        const int y = pool + 8 * row, wide = 24 + 3 * row;
        for (int i = 0, x = -place_pick(row, 5, wide); x < c->w; x += wide, ++i) {
            const int k = (place_pick(row, i, FALLS_COLOURS) + (row & 1 ? still : FALLS_COLOURS - still)) % FALLS_COLOURS;
            const uint32_t tone = k >= 4 && k <= 6 ? material_mix(water[k], c->glow, 0.6) : water[k];
            gfx_rect(g, x, y, wide, 8, material_mix(water[0], tone, 0.35 + 0.05 * (double)row));
        }
    }
    /* the falls */
    for (int s = 0; s < 13; ++s) {
        const int x = cx - 284 + 8 * s, from = place_pick(s, 9, FALLS_COLOURS), y1 = pool + 16 + 4 * place_pick(s, 7, 4);
        for (int i = 0, y = 40; y < y1; y += 20, ++i) {
            int k = (from + i + FALLS_COLOURS - run) % FALLS_COLOURS;
            if (bright && k < 2)
                k += 2;
            gfx_rect(g, x, y, 8, y1 - y < 20 ? y1 - y : 20, water[k]);
        }
    }
    rock(g, c, 1, SC_RGB(CAVE_NEAR), SC_RGB(CAVE_EDGE));
    const int tall = 5 + (int)(4.0f * c->level.drums) + (c->bar > 0.5 ? 1 : 0), burn = clock_of(c->beats, 4, 5);
    torch(g, cx + 204, c->feet - 150, burn, tall);
    torch(g, cx + 276, c->feet - 176, (burn + 2) % 5, tall);
    /* the panel */
    gfx_rect(g, 0, c->feet, c->w, c->h - c->feet, SC_RGB(0x8C8C94));
    gfx_rect(g, 0, c->feet, c->w, 4, SC_RGB(0xD0D0D8));
    gfx_rect(g, 0, c->feet + 20, c->w, 4, SC_RGB(0x404048));
}

static uint32_t ground(int hue)
{
    (void)hue;
    return SC_RGB(0x0E0A10);
}

static uint32_t wave(int hue)
{
    (void)hue;
    return SC_RGB(0xD0D0D8);
}

static void plate(gfx *g, int x, int y, int w, int h, int hue)
{
    (void)hue;
    gfx_rect(g, x, y, w, h, SC_RGB(0x8C8C94));
    gfx_rect(g, x, y, w, 2, SC_RGB(0xD0D0D8));
    gfx_rect(g, x, y, 2, h, SC_RGB(0xD0D0D8));
    gfx_rect(g, x, y + h - 2, w, 2, SC_RGB(0x404048));
    gfx_rect(g, x + w - 2, y, 2, h, SC_RGB(0x404048));
    gfx_rect(g, x + 5, y + 5, w - 10, h - 10, SC_RGB(0x08090C));
}

const mat_place place_falls = { "the falls room", falls, ground, wave, plate, SC_RGB(0x1A141C), 0, 1 };
