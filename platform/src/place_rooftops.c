/* The 8-bit chip's place: the roofs of a town in the late afternoon, passing by. One layer of tiles, as that
 * machine had, so everything that moves moves together, two pixels at a time; the clouds stand still. The
 * lit windows are the chord's. See place.h. */
#include "place.h"
#include "place_shape.h"
#include "theme.h"

#define PX 2

static void cloud(gfx *g, int x, int y)
{
    gfx_rect(g, x + 16, y, 56, 16, SC_RGB(ROOF_CLOUD));
    gfx_rect(g, x, y + 16, 96, 12, SC_RGB(ROOF_CLOUD));
    gfx_rect(g, x + 4, y + 28, 88, 4, SC_RGB(ROOF_CLOUD_LOW));
}

static void tank(gfx *g, int x, int y)
{
    for (int i = 0; i < 5; ++i) /* the hat, in steps */
        gfx_rect(g, x + 24 - 5 * i, y - 66 + 4 * i, 8 + 10 * i, 4, SC_RGB(ROOF_LINE));
    gfx_rect(g, x + 6, y - 46, 44, 30, SC_RGB(ROOF_EDGE));
    gfx_rect(g, x + 6, y - 38, 44, 4, SC_RGB(ROOF_LINE));
    gfx_rect(g, x + 6, y - 26, 44, 4, SC_RGB(ROOF_LINE));
    gfx_rect(g, x + 10, y - 16, 4, 16, SC_RGB(ROOF_DARK));
    gfx_rect(g, x + 42, y - 16, 4, 16, SC_RGB(ROOF_DARK));
}

static void house(gfx *g, const mat_scene *c, int i, int x, int feet)
{
    const roof_house h = roof_at(i);
    const int y = feet - h.high, bar = (int)(c->beats / 4.0);
    if (h.top == ROOF_TANK)
        tank(g, x + 20, y);
    if (h.top == ROOF_CHIMNEY) {
        gfx_rect(g, x + h.w - 36, y - 28, 20, 28, SC_RGB(ROOF_WALL));
        gfx_rect(g, x + h.w - 40, y - 32, 28, 8, SC_RGB(ROOF_EDGE));
    }
    gfx_rect(g, x, y, h.w, h.high, SC_RGB(ROOF_WALL));
    for (int row = 1; 16 * row < h.high; ++row) { /* bricks */
        gfx_rect(g, x, y + 16 * row, h.w, PX, SC_RGB(ROOF_LINE));
        for (int s = 8 + 16 * (row & 1); !c->degrade && s < h.w - 4; s += 32)
            gfx_rect(g, x + s, y + 16 * row + PX, PX, 14, SC_RGB(ROOF_LINE));
    }
    gfx_rect(g, x + h.w - 4, y + 8, 4, h.high - 8, SC_RGB(ROOF_LINE));
    gfx_rect(g, x - 4, y, h.w + 8, 8, SC_RGB(ROOF_EDGE));
    for (int k = 0; k < 4; ++k) {
        const int wx = x + (k & 1 ? h.w - 36 : 16), wy = y + 20 + 36 * (k / 2);
        if (wy + 24 > feet)
            continue;
        gfx_rect(g, wx - 4, wy - 4, 24, 28, SC_RGB(ROOF_LINE));
        const uint32_t pane = roof_lit(i, k, bar, c->level.loudest) ? c->hue : SC_RGB(ROOF_DARK);
        gfx_rect(g, wx, wy, 7, 20, pane);
        gfx_rect(g, wx + 9, wy, 7, 20, pane);
    }
}

static void rooftops(gfx *g, const mat_scene *c)
{
    const int on = place_scroll(c->beats, 16, PX), floor_h = c->h - c->feet;
    gfx_clear(g, SC_RGB(ROOF_SKY));
    cloud(g, c->w / 2 - 296, c->feet - 304);
    cloud(g, c->w / 2 + 200, c->feet - 320);
    cloud(g, c->w / 2 + 248, c->feet - 264);
    cloud(g, c->w / 2 - 216, c->feet - 240);
    for (int from = -(on % ROOF_PERIOD); from < c->w; from += ROOF_PERIOD)
        for (int i = 0; i < ROOF_HOUSES; ++i) {
            const roof_house h = roof_at(i);
            if (from + h.x < c->w + 8 && from + h.x + h.w > -8)
                house(g, c, i, from + h.x, c->feet);
        }
    gfx_rect(g, 0, c->feet, c->w, floor_h, SC_RGB(ROOF_FLOOR));
    gfx_rect(g, 0, c->feet, c->w, 4, SC_RGB(ROOF_EDGE));
    for (int x = -(on % 32); x < c->w; x += 32)
        gfx_rect(g, x, c->feet + 4, 4, floor_h - 4, SC_RGB(ROOF_DARK));
}

static uint32_t black(int hue)
{
    (void)hue;
    return SC_RGB(0x000000);
}

static uint32_t white(int hue)
{
    (void)hue;
    return SC_RGB(0xFFFFFF);
}

static void plate(gfx *g, int x, int y, int w, int h, int hue)
{
    (void)hue;
    gfx_rect(g, x, y, w, h, SC_RGB(0x08090C));
    gfx_rect_outline(g, x + 2, y + 2, w - 4, h - 4, PX, SC_RGB(ROOF_CLOUD));
}

const mat_place place_rooftops = { "rooftops", rooftops, black, white, plate, SC_RGB(ROOF_EMPTY), 0, 1 };
