/* The table of places. See place.h. */
#include "place.h"

#include <math.h>
#include <stddef.h>

void place_round(gfx *g, int x, int y, int w, int h, int r, uint32_t argb)
{
    enum { STEPS = 5 };
    float pts[8 * STEPS];
    for (int q = 0; q < 4; ++q) /* clockwise from the upper left corner */
        for (int i = 0; i < STEPS; ++i) {
            const float a = 1.5707963f * ((float)(q + 2) + (float)i / (float)(STEPS - 1));
            const float cx = (float)(q == 1 || q == 2 ? x + w - r : x + r), cy = (float)(q >= 2 ? y + h - r : y + r);
            pts[2 * (q * STEPS + i)] = cx + (float)r * cosf(a);
            pts[2 * (q * STEPS + i) + 1] = cy + (float)r * sinf(a);
        }
    gfx_poly(g, pts, 4 * STEPS, argb);
}

const mat_place *place_of(int engine)
{
    static const mat_place *const place[SC_ENGINE_COUNT] = {
        [SC_ENGINE_CHIP] = &place_rooftops,
        [SC_ENGINE_QUAD] = &place_paper,
        [SC_ENGINE_SAMPLER] = &place_clouds,
        [SC_ENGINE_CART] = &place_islands,
        [SC_ENGINE_OPL] = &place_falls,
        [SC_ENGINE_FM] = &place_aqueduct,
        [SC_ENGINE_SID] = &place_city,
        [SC_ENGINE_DISC] = &place_dock,
        [SC_ENGINE_WAVE] = &place_ridge,
    };
    return engine >= 0 && engine < SC_ENGINE_COUNT ? place[engine] : NULL;
}
