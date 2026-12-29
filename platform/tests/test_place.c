/* The chips' places: things repeat without a seam, tones keep their distance, what passes behind notes is not too bright. */
#include "place_shape.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static int checks, failures;
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); } } while (0)

static double linear(uint32_t v)
{
    const double u = (double)(v & 255u) / 255.0;
    return u <= 0.04045 ? u / 12.92 : pow((u + 0.055) / 1.055, 2.4);
}

static double luminance(uint32_t c)
{
    return 0.2126 * linear(c >> 16) + 0.7152 * linear(c >> 8) + 0.0722 * linear(c);
}

static double contrast(uint32_t a, uint32_t b)
{
    const double x = luminance(a) + 0.05, y = luminance(b) + 0.05;
    return x > y ? x / y : y / x;
}

int main(void)
{
    CHECK(place_scroll(-1.0, 16, 2) == 0 && place_scroll(1.0, 16, 2) == 16 && place_scroll(0.99, 16, 2) == 14);
    for (int i = 0; i < 500; ++i)
        CHECK(place_pick(i, 3, 7) >= 0 && place_pick(i, 3, 7) < 7);

    /* the houses stand in order, do not overlap and fill the period */
    int end = 0;
    for (int i = 0; i < ROOF_HOUSES; ++i) {
        const roof_house h = roof_at(i);
        CHECK(h.x >= end && h.x <= end + 8 && h.w % 16 == 0 && h.high % 8 == 0);
        CHECK(h.high >= 80 && h.high <= 128); /* below the middle of the flower */
        end = h.x + h.w;
    }
    CHECK(end <= ROOF_PERIOD && end >= ROOF_PERIOD - 8);
    int quiet = 0, loud = 0, changes = 0;
    for (int b = 0; b < 64; ++b)
        for (int i = 0; i < ROOF_HOUSES; ++i)
            for (int k = 0; k < 4; ++k) {
                quiet += roof_lit(i, k, b, 0.0f);
                loud += roof_lit(i, k, b, 1.0f);
                changes += roof_lit(i, k, b, 0.5f) != roof_lit(i, k, b + 1, 0.5f);
            }
    CHECK(quiet > 64 * 32 / 8 && loud > 2 * quiet && loud < 64 * 32);
    CHECK(changes > 0 && changes < 64 * 32 / 4); /* the town does not flicker */
    CHECK(luminance(ROOF_SKY) < PLACE_BEHIND && luminance(ROOF_WALL) < PLACE_BEHIND);

    for (int h = 0; h < 4; ++h) {
        const tone_ink *k = tone_ink_of(h);
        CHECK(tone_ink_on(k->tone[TONE_LIGHT]) == k && !tone_ink_on(k->tone[TONE_DARKEST]));
        CHECK(contrast(k->tone[TONE_LIGHT], k->tone[TONE_DARK]) >= 4.5);   /* a stated note on paper */
        CHECK(contrast(k->tone[TONE_LIGHT], k->tone[TONE_DARKEST]) >= 10.0); /* a struck one, and outlines */
        CHECK(contrast(k->tone[TONE_MID], k->tone[TONE_DARKEST]) >= 4.5);  /* and on the hills */
        CHECK(contrast(k->tone[TONE_LIGHT], k->tone[TONE_MID]) >= 1.8);
    }
    CHECK(tone_ink_of(-1) == tone_ink_of(0) && tone_ink_of(9) == tone_ink_of(0));
    for (int x = 0; x < PAPER_PERIOD; ++x) {
        const int f = paper_far(x), n = paper_near(x);
        CHECK(f % PAPER_CELL == 0 && f >= 120 && f <= 200 && n % PAPER_CELL == 0 && n >= 20 && n <= 40);
        CHECK(abs(f - paper_far((x + 1) % PAPER_PERIOD)) <= PAPER_CELL && abs(n - paper_near((x + 1) % PAPER_PERIOD)) <= PAPER_CELL);
    }

    /* the map has all its kinds, more sea than land, and goes round */
    int kinds[MAP_KINDS] = { 0 };
    for (int y = 0; y < MAP_SIZE; ++y)
        for (int x = 0; x < MAP_SIZE; ++x) {
            ++kinds[map_at(x, y)];
            CHECK(map_at(x, y) == map_at(x - MAP_SIZE, y + 3 * MAP_SIZE));
        }
    for (int k = 0; k < MAP_KINDS; ++k)
        CHECK(kinds[k] > 100);
    CHECK(kinds[MAP_SEA] > MAP_SIZE * MAP_SIZE / 3);
    for (int k = 0; k < 2; ++k)
        for (int i = 0; i < CLOUD_ROWS; ++i) {
            int a[CLOUD_SPANS], b[CLOUD_SPANS];
            const int n = cloud_row(k, i, a, b);
            CHECK(n >= 1 || i < 2);
            for (int j = 0; j < n; ++j)
                CHECK(b[j] > a[j] && a[j] > -140 && b[j] < 140 && (j == 0 || a[j] > b[j - 1]));
        }
    CHECK(cloud_row(0, CLOUD_ROWS, NULL, NULL) == 0);
    CHECK(sea_sky(0.0f) == SEA_HIGH && sea_sky(1.0f) == SEA_DUSK);
    for (int i = 0; i <= 80; ++i) /* the flower ends at eight tenths of the way down */
        CHECK(luminance(sea_sky(0.01f * (float)i)) < PLACE_BEHIND);
    CHECK(luminance(ISLE_SKY) < PLACE_BEHIND && luminance(ISLE_FOG) < PLACE_BEHIND);
    for (int k = 0; k < 5; ++k)
        for (int i = 0; i < ISLE_POINTS; ++i)
            CHECK(isle_rock(k, i) >= 0.0f && isle_rock(k, i) < 1.0f);
    CHECK(isle_rock(1, 0) == 0.0f && isle_rock(1, ISLE_POINTS / 2) > 0.5f);

    /* the cavern leaves the middle to the flower and closes at the sides */
    for (int w = 640; w <= 720; w += 80)
        for (int x = 0; x < w; x += 8)
            for (int p = 0; p < 2; ++p) {
                const int off = abs(x + 4 - w / 2), down = cave_ceiling(p, x, w), up = cave_floor(p, x, w);
                CHECK(down > 0 && down % 4 == 0 && up % 4 == 0 && up >= 0 && up <= 112);
                CHECK(off > 150 || (down < 84 && up == 0));
            }
    CHECK(cave_ceiling(1, 0, 640) > cave_ceiling(1, 320, 640) + 80);
    CHECK(luminance(CAVE_FAR) < 0.05 && luminance(CAVE_MIDDLE) < 0.05);
    end = 0;
    for (int i = 0; i < CITY_BLOCKS; ++i) {
        const city_block b = city_at(i);
        CHECK(b.x >= end && b.x <= end + 8 && b.w % 8 == 0 && b.high % 8 == 0 && b.high >= 80 && b.high <= 160);
        CHECK(!(b.step && b.sign));
        end = b.x + b.w;
    }
    CHECK(end == CITY_PERIOD);
    printf("test_place: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
