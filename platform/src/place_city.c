/* The 6581's place: a city at night, going by a cell at a time. Sixteen dusty colours, everything in cells of
 * eight pixels, a coloured border and one raster bar for the last light. A few of the windows are the chord's.
 * See place.h. */
#include "place.h"
#include "cell_shape.h"
#include "place_shape.h"
#include "theme.h"

#define CELL   8
#define BORDER 16

static void block(gfx *g, const mat_scene *c, int i, int x, int street)
{
    const city_block b = city_at(i);
    const int y = street - b.high, bar = (int)(c->beats / 4.0);
    /* only what is inside the border */
    const int x0 = x < BORDER ? BORDER : x, x1 = x + b.w > c->w - BORDER ? c->w - BORDER : x + b.w;
    if (x1 <= x0)
        return;
    gfx_rect(g, x0, y, x1 - x0, b.high, cell_palette[CELL_NIGHT]);
    if (b.step && x + CELL >= BORDER && x + b.w - CELL <= c->w - BORDER)
        gfx_rect(g, x + CELL, y - 2 * CELL, b.w - 2 * CELL, 2 * CELL, cell_palette[CELL_NIGHT]);
    if (b.sign && x >= BORDER && x + b.w <= c->w - BORDER) { /* another colour every bar */
        static const uint8_t neon[4] = { CELL_ROSE, CELL_CYAN, CELL_ORANGE, CELL_GREEN };
        gfx_rect(g, x + b.w / 2 - 20, y - 5 * CELL, 40, 3 * CELL, cell_palette[CELL_NIGHT]);
        gfx_rect(g, x + b.w / 2 - 16, y - 5 * CELL + 4, 32, 2 * CELL, cell_palette[neon[bar & 3]]);
        gfx_rect(g, x + b.w / 2 - 12, y - 5 * CELL + 8, 24, CELL, cell_palette[CELL_NIGHT]);
    }
    const uint32_t light = i % 4 == 1 ? cell_palette[cell_ramp(c->hue)[2]] : cell_palette[CELL_YELLOW];
    for (int r = 0; 2 * CELL * r + 2 * CELL < b.high - CELL; ++r)
        for (int k = 0; 2 * CELL * k + 2 * CELL < b.w; ++k) {
            const int wx = x + CELL + 2 * CELL * k, wy = y + CELL + 2 * CELL * r;
            if (wx >= BORDER && wx + CELL <= c->w - BORDER && roof_lit(20 + i, 8 * r + k, bar, 0.7f * c->level.loudest))
                gfx_rect(g, wx, wy, 4, CELL, light);
        }
}

static void city(gfx *g, const mat_scene *c)
{
    static const uint8_t dusk[8] = { CELL_LAVENDER, CELL_BLUE, CELL_LAVENDER, CELL_VIOLET, CELL_VIOLET, CELL_ROSE, CELL_VIOLET, CELL_ROSE };
    const int on = place_scroll(c->beats, 16, CELL), street = c->feet - CELL;
    const mat_sky sky = { c->w, c->h, c->feet, (float)c->horizon, cell_palette[CELL_BLUE], cell_palette[CELL_BLUE], 1, c->beats };
    material_cell.sky(g, &sky); /* the border and the field; the pieces of a style are drawn on it, too */
    gfx_rect(g, BORDER, BORDER, c->w - 2 * BORDER, c->h - BORDER - (c->h - street > 40 ? 24 : BORDER), cell_palette[CELL_BLUE]);
    for (int i = 0; i < 8; ++i)
        gfx_rect(g, BORDER, c->feet - 200 + 4 * i, c->w - 2 * BORDER, 4, cell_palette[dusk[i]]);
    for (int i = 0; i < 8; ++i)
        gfx_rect(g, BORDER, c->feet - 168 + 4 * i, c->w - 2 * BORDER, 4, cell_palette[dusk[7 - i]]);
    for (int from = -(on % CITY_PERIOD); from < c->w; from += CITY_PERIOD)
        for (int i = 0; i < CITY_BLOCKS; ++i)
            block(g, c, i, from + city_at(i).x, street);
    gfx_rect(g, BORDER, street, c->w - 2 * BORDER, c->h - street, cell_palette[CELL_NIGHT]);
    for (int x = BORDER - on % 32; x < c->w - BORDER; x += 32) {
        const int a = x < BORDER ? BORDER : x, b = x + 16 > c->w - BORDER ? c->w - BORDER : x + 16;
        if (b > a)
            gfx_rect(g, a, street + 10, b - a, 4, cell_palette[CELL_SILVER]);
    }
    gfx_rect(g, 0, 0, BORDER, c->h, cell_palette[CELL_LAVENDER]);
    gfx_rect(g, c->w - BORDER, 0, BORDER, c->h, cell_palette[CELL_LAVENDER]);
}

static uint32_t ground(int hue)
{
    (void)hue;
    return cell_palette[CELL_NIGHT];
}

static uint32_t wave(int hue)
{
    (void)hue;
    return cell_palette[CELL_LAVENDER];
}

static void plate(gfx *g, int x, int y, int w, int h, int hue)
{
    (void)hue;
    gfx_rect(g, x, y, w, h, cell_palette[CELL_NIGHT]);
}

const mat_place place_city = { "cell city", city, ground, wave, plate, 0, 0, 1 };
