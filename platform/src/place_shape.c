/* See place_shape.h. */
#include "place_shape.h"

#include <math.h>
#include <stddef.h>

int place_pick(int a, int b, int n)
{
    uint32_t h = (uint32_t)a * 0x9E3779B1u ^ ((uint32_t)b + 0x7F4A7C15u) * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 13;
    return n > 0 ? (int)(h % (uint32_t)n) : 0;
}

int place_scroll(double beats, int per_beat, int step)
{
    return beats > 0.0 && step > 0 ? (int)floor(beats * (double)per_beat / (double)step + 1e-6) * step : 0;
}

roof_house roof_at(int i)
{
    /* the widths and the gaps between them add up to ROOF_PERIOD */
    static const roof_house house[ROOF_HOUSES] = {
        { 0, 96, 104, ROOF_BARE },     { 96, 112, 128, ROOF_TANK },   { 216, 112, 88, ROOF_CHIMNEY }, { 328, 96, 96, ROOF_BARE },
        { 432, 96, 80, ROOF_TANK },    { 528, 80, 120, ROOF_CHIMNEY }, { 616, 112, 104, ROOF_BARE },  { 728, 96, 88, ROOF_CHIMNEY },
    };
    return house[i >= 0 && i < ROOF_HOUSES ? i : 0];
}

int roof_lit(int house, int window, int bar, float loud)
{
    /* a window keeps to itself: each bar only one in four of them decides anew */
    const int key = 16 * house + window, since = bar - (bar + place_pick(key, 1, 4)) % 4;
    return place_pick(key, since + 100, 100) < 25 + (int)(50.0f * (loud < 0.0f ? 0.0f : loud > 1.0f ? 1.0f : loud));
}

const tone_ink *tone_ink_of(int hue)
{
    static const tone_ink ink[4] = {
        { { 0xFFE4DCB4, 0xFFA89C78, 0xFF5C5468, 0xFF1E1A30 } }, /* home */
        { { 0xFFC8DCEC, 0xFF88A0BC, 0xFF46567E, 0xFF161C38 } }, /* away */
        { { 0xFFF0D0C4, 0xFFC08C84, 0xFF74465A, 0xFF2A1228 } }, /* tense */
        { { 0xFFDCD0F0, 0xFFA08CC4, 0xFF5C4888, 0xFF1E1238 } }, /* borrowed */
    };
    return &ink[hue >= 0 && hue < 4 ? hue : 0];
}

const tone_ink *tone_ink_on(uint32_t ground)
{
    for (int i = 0; i < 4; ++i)
        if (tone_ink_of(i)->tone[TONE_LIGHT] == ground)
            return tone_ink_of(i);
    return NULL;
}

/* Whole waves to a period, so that the hills close. */
static float waves(int x, float n, float off)
{
    return sinf(6.2831853f * (n * (float)x / (float)PAPER_PERIOD + off));
}

int paper_far(int x)
{
    return (int)(160.0f + 20.0f * waves(x, 3.0f, 0.1f) + 12.0f * waves(x, 7.0f, 0.4f)) / PAPER_CELL * PAPER_CELL;
}

int paper_near(int x)
{
    return (int)(32.0f + 8.0f * waves(x, 2.0f, 0.3f)) / PAPER_CELL * PAPER_CELL;
}

/* ---- Cloud sea ---------------------------------------------------------------------- */

/* How far apart two places are when the map goes round, in squares. */
static float round_apart(float a, float b)
{
    const float d = fabsf(a - b);
    return d > 0.5f * (float)MAP_SIZE ? (float)MAP_SIZE - d : d;
}

int map_at(int x, int y)
{
    static uint8_t map[MAP_SIZE][MAP_SIZE];
    static int drawn;
    if (!drawn) { /* islands, each a few squares wide */
        for (int j = 0; j < MAP_SIZE; ++j)
            for (int i = 0; i < MAP_SIZE; ++i) {
                float most = 0.0f;
                for (int k = 0; k < 20; ++k) {
                    const float dx = round_apart((float)i, (float)place_pick(k, 1, MAP_SIZE)), dy = round_apart((float)j, (float)place_pick(k, 2, MAP_SIZE));
                    const float in = 1.0f - sqrtf(dx * dx + dy * dy) / (5.0f + 0.07f * (float)place_pick(k, 3, 100));
                    most = in > most ? in : most;
                }
                map[j][i] = (uint8_t)(most < 0.12f ? MAP_SEA : most < 0.24f ? MAP_SHORE : most < 0.55f ? MAP_LAND : MAP_WOOD);
            }
        drawn = 1;
    }
    return map[y & (MAP_SIZE - 1)][x & (MAP_SIZE - 1)];
}

int cloud_row(int cloud, int i, int a[CLOUD_SPANS], int b[CLOUD_SPANS])
{
    /* each cloud is the outline of five balls on one line: where they stand, and how large they are */
    static const int8_t ball[2][5][2] = { { { -78, 18 }, { -40, 30 }, { 0, 44 }, { 42, 32 }, { 80, 20 } },
                                          { { -84, 22 }, { -48, 38 }, { -4, 30 }, { 34, 42 }, { 76, 24 } } };
    int n = 0;
    const int up = 4 * (CLOUD_ROWS - 1 - i) + 2; /* above the line they stand on */
    if (i < 0 || i >= CLOUD_ROWS)
        return 0;
    for (int k = 0; k < 5; ++k) {
        const int x = ball[cloud & 1][k][0], r = ball[cloud & 1][k][1];
        if (up >= r)
            continue;
        const int half = (int)(1.25f * sqrtf((float)(r * r - up * up))) / 4 * 4 + 4;
        if (n > 0 && x - half <= b[n - 1]) {
            if (x + half > b[n - 1])
                b[n - 1] = x + half;
        } else if (n < CLOUD_SPANS) {
            a[n] = x - half;
            b[n++] = x + half;
        }
    }
    return n;
}

static uint32_t blend(uint32_t a, uint32_t b, float u)
{
    uint32_t out = 0;
    for (int sh = 0; sh <= 16; sh += 8) {
        const float x = (float)((a >> sh) & 255u), y = (float)((b >> sh) & 255u);
        out |= (uint32_t)(x + (y - x) * u + 0.5f) << sh;
    }
    return out;
}

uint32_t sea_sky(float u)
{
    static const struct { float at; uint32_t c; } stop[6] = { { 0.0f, SEA_HIGH }, { 0.38f, SEA_NIGHT }, { 0.67f, SEA_VIOLET }, { 0.91f, SEA_ROSE },
                                                              { 0.97f, SEA_DUSK }, { 1.0f, SEA_DUSK } };
    for (int i = 1; i < 6; ++i)
        if (u < stop[i].at)
            return blend(stop[i - 1].c, stop[i].c, u <= stop[i - 1].at ? 0.0f : (u - stop[i - 1].at) / (stop[i].at - stop[i - 1].at));
    return SEA_DUSK;
}

float isle_rock(int isle, int i)
{
    const float u = (float)i / (float)(ISLE_POINTS - 1), round = sinf(3.1415927f * u);
    return round <= 0.001f ? 0.0f : 0.95f * sqrtf(round) * (0.6f + 0.4f * round) * (0.8f + 0.2f * sinf(2.3f * (float)(i * 2 + 3 * isle)));
}

/* ---- The falls room ----------------------------------------------------------------- */

/* -1 at the left edge, 1 at the right one; the picture's middle 640 pixels are what counts. */
static float across(int x, int w)
{
    const float u = ((float)x - 0.5f * (float)w) / 320.0f;
    return u < -1.0f ? -1.0f : u > 1.0f ? 1.0f : u;
}

int cave_ceiling(int plane, int x, int w)
{
    const float u = fabsf(across(x, w)), rough = (float)place_pick(x / 24, 30 + plane, 5) * (plane ? 6.0f : 9.0f);
    const float down = plane ? 14.0f + 150.0f * u * u * u * u * u * u * u * u + rough : 34.0f + 130.0f * u * u * u * u + rough;
    return (int)down / 4 * 4;
}

int cave_floor(int plane, int x, int w)
{
    const float u = fabsf(across(x, w)), rough = (float)place_pick(x / 16, 40 + plane, 4) * 4.0f;
    const float up = plane ? 96.0f * (u - 0.72f) / 0.28f + rough : 0.0f;
    return u < 0.72f || up < 4.0f ? 0 : (int)up / 4 * 4;
}

/* ---- Cell city ---------------------------------------------------------------------- */

city_block city_at(int i)
{
    static const city_block block[CITY_BLOCKS] = {
        { 0, 88, 136, 1, 0 },   { 88, 72, 96, 0, 0 },  { 168, 104, 120, 0, 1 }, { 272, 72, 160, 1, 0 }, { 344, 96, 88, 0, 0 },
        { 448, 80, 144, 1, 0 }, { 528, 88, 104, 0, 1 }, { 616, 64, 128, 0, 0 }, { 688, 80, 112, 1, 0 },
    };
    return block[i >= 0 && i < CITY_BLOCKS ? i : 0];
}
