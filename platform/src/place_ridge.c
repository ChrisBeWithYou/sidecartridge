/* The wavetable engine's place: its own table as a landscape at dusk, which its material draws already
 * (material_glow.c). It belongs to no era, so it is the one place that needs nothing else. See place.h. */
#include "place.h"
#include "theme.h"

static void ridge(gfx *g, const mat_scene *c)
{
    material_glow.back(g, c);
}

static uint32_t ground(int hue)
{
    (void)hue;
    return material_glow.ground;
}

static uint32_t wave(int hue)
{
    return flower_colour[hue >= 0 && hue < THEME_HUES ? hue : 0];
}

static void plate(gfx *g, int x, int y, int w, int h, int hue)
{
    (void)hue;
    place_round(g, x, y, w, h, 12, SC_RGB(0x2A5666));
    place_round(g, x + 1, y + 1, w - 2, h - 2, 11, SC_RGB(0x0A0D12));
}

const mat_place place_ridge = { "table ridge", ridge, ground, wave, plate, 0, 0, 0 };
