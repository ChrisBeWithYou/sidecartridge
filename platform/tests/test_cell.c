/* The cell material's geometry, light and colours. Plain C, no SDL. */
#include "cell_shape.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int checks, failures;

#define CHECK(c)                                                                  \
    do {                                                                          \
        ++checks;                                                                 \
        if (!(c)) {                                                               \
            ++failures;                                                           \
            printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);          \
        }                                                                         \
    } while (0)

static int solid(int piece)
{
    int n = 0;
    for (int y = 0; y < CELL_TEXELS; ++y)
        for (int x = 0; x < CELL_TEXELS; ++x)
            n += cell_piece_at(piece, x, y);
    return n;
}

static void test_pieces(void)
{
    CHECK(solid(0) == 0 && solid(CELL_FULL) == 16);
    CHECK(solid(CELL_TL) == 3 && solid(CELL_TL | CELL_TR) == 8 && solid(CELL_FULL & ~CELL_BR) == 15);
    CHECK(!cell_piece_at(CELL_FULL, -1, 0) && !cell_piece_at(CELL_FULL, 0, CELL_TEXELS));
    int mirrored = 1;
    for (int p = 0; p < CELL_PIECES; ++p) {
        const int m = (p & CELL_TL ? CELL_TR : 0) | (p & CELL_TR ? CELL_TL : 0) |
                      (p & CELL_BL ? CELL_BR : 0) | (p & CELL_BR ? CELL_BL : 0);
        for (int y = 0; y < CELL_TEXELS; ++y)
            for (int x = 0; x < CELL_TEXELS; ++x)
                mirrored &= cell_piece_at(p, x, y) == cell_piece_at(m, CELL_TEXELS - 1 - x, y);
    }
    CHECK(mirrored);
}

static int wide(const cell_grid *g, int row)
{
    int n = 0;
    for (int c = 0; c < g->w; ++c)
        n += g->piece[row][c] != 0;
    return n;
}

static int symmetric(const cell_grid *g)
{
    for (int r = 0; r < g->h; ++r)
        for (int c = 0; c < g->w; ++c) {
            const int p = g->piece[r][c], q = g->piece[r][g->w - 1 - c];
            const int m = (p & CELL_TL ? CELL_TR : 0) | (p & CELL_TR ? CELL_TL : 0) |
                          (p & CELL_BL ? CELL_BR : 0) | (p & CELL_BR ? CELL_BL : 0);
            if (m != q)
                return 0;
        }
    return 1;
}

static void test_cover(void)
{
    const float square[8] = { 100, 50, 164, 50, 164, 114, 100, 114 };
    const float back[8] = { 100, 114, 164, 114, 164, 50, 100, 50 };
    const float diamond[8] = { 200, 100, 232, 132, 200, 164, 168, 132 };
    const float up[6] = { 50, 0, 85, 64, 15, 64 };
    const float hexagon[12] = { 33, 10, 67, 10, 85, 42, 67, 74, 33, 74, 15, 42 };
    static cell_grid g, h;
    cell_cover(square, 4, 8, 1, &g);
    CHECK(g.x == 100 && g.y == 50 && g.w == 8 && g.h == 8);
    int full = 1;
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c)
            full &= g.piece[r][c] == CELL_FULL;
    CHECK(full);
    CHECK(cell_inside(&g, 1, 1) && !cell_inside(&g, 0, 3) && !cell_inside(&g, 7, 7));
    cell_cover(back, 4, 8, 1, &h); /* the other way round */
    CHECK(memcmp(&g, &h, sizeof g) == 0);

    cell_cover(diamond, 4, 8, 1, &g);
    CHECK(g.w == 8 && g.h == 8 && symmetric(&g));
    CHECK(wide(&g, 0) == 4 && wide(&g, 3) == 8 && wide(&g, 7) == 4);
    cell_cover(up, 3, 8, 1, &g);
    CHECK(symmetric(&g) && wide(&g, 0) < 5 && wide(&g, g.h - 1) == g.w && g.y + g.h * 8 == 64);
    cell_cover(hexagon, 6, 8, 1, &g); /* wider than high at every size, or it is a barrel */
    CHECK(symmetric(&g) && g.w > g.h && wide(&g, 0) < g.w && wide(&g, g.h / 2) == g.w);

    int fits = 1, even = 1; /* growing with a hit it stays near its place and size */
    for (float s = 40.0f; s <= 100.0f; s += 1.5f) {
        float p[12];
        for (int i = 0; i < 6; ++i) {
            p[2 * i] = 300.0f + (hexagon[2 * i] - 50.0f) * s / 64.0f;
            p[2 * i + 1] = 440.0f + (hexagon[2 * i + 1] - 74.0f) * s / 64.0f;
        }
        cell_cover(p, 6, 8, 1, &g);
        even &= !(g.w & 1) && !(g.h & 1) && symmetric(&g);
        fits &= g.y + g.h * 8 == 440 && fabsf((float)(g.h * 8) - s) <= 16.0f && g.x + g.w * 4 == 300;
    }
    CHECK(fits && even);

    const float dot[6] = { 0, 0, 2, 0, 1, 2 }, line[4] = { 0, 0, 50, 50 };
    cell_cover(dot, 3, 8, 0, &g);
    CHECK(g.w == 0 && g.h == 0);
    cell_cover(line, 2, 8, 0, &g);
    CHECK(g.w == 0);
    const float vast[8] = { 0, 0, 2000, 0, 2000, 2000, 0, 2000 }; /* never past the grid */
    cell_cover(vast, 4, 8, 0, &g);
    CHECK(g.w == CELL_MAX && g.h == CELL_MAX);
}

static void test_light(void)
{
    int in = 1, falls = 1;
    for (int i = 0; i <= 20; ++i) {
        const double t = i / 20.0;
        for (int k = 0; k <= 4; ++k) {
            const int a = cell_level(t, 0.25 * k), b = cell_petal_level(t, 0.25 * k, 1.0);
            in &= a >= 0 && a < CELL_LEVELS && b >= 0 && b < CELL_LEVELS;
        }
        if (i) falls &= cell_level(t, 0.0) <= cell_level((i - 1) / 20.0, 0.0);
    }
    CHECK(in && falls);
    CHECK(cell_level(0.5, 1.0) > cell_level(0.5, 0.0));
    CHECK(cell_level(0.5, 0.0) == 2); /* most of a figure has its own colour */
    /* the band of light starts at the root and leaves over the tip */
    CHECK(cell_petal_level(0.14, 0.0, 0.0) == 4 && cell_petal_level(0.9, 0.0, 0.0) == 1);
    CHECK(cell_petal_level(0.14, 0.99, 0.0) == 2 && cell_petal_level(0.95, 0.99, 0.0) == 4);
    CHECK(cell_petal_level(0.36, 1.0, 0.0) == 4);
}

static double lin(double c)
{
    return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
}

static double luminance(uint32_t c)
{
    return 0.2126 * lin((double)((c >> 16) & 255u) / 255.0) + 0.7152 * lin((double)((c >> 8) & 255u) / 255.0) +
           0.0722 * lin((double)(c & 255u) / 255.0);
}

static void test_colours(void)
{
    /* the Stage's players, then white, ink and grey */
    static const uint32_t ask[10] = { 0xF4B43C, 0xEF6F5E, 0xFFC2CF, 0xB8D94A, 0x3FBFAE,
                                      0x8CC8FF, 0xA66BFF, 0xD7DBE0, 0xFFFFFF, 0xECE8DF };
    int opaque = 1, rises = 1, reads = 1, apart = 1;
    const double ground = luminance(cell_palette[CELL_BLUE]);
    for (int i = 0; i < CELL_COLOURS; ++i)
        opaque &= (cell_palette[i] >> 24) == 255u;
    for (int i = 0; i < 10; ++i) {
        const uint8_t *r = cell_ramp(0xFF000000u | ask[i]);
        for (int k = 0; k < 4; ++k) {
            opaque &= r[k] < CELL_COLOURS;
            if (k) rises &= luminance(cell_palette[r[k]]) >= luminance(cell_palette[r[k - 1]]);
        }
        reads &= (luminance(cell_palette[r[1]]) + 0.05) / (ground + 0.05) >= 3.5;
        for (int j = 0; j < i && i < 8; ++j)
            apart &= cell_ramp(ask[j])[1] != r[1];
    }
    CHECK(opaque && rises && reads && apart);
    CHECK(cell_palette[CELL_BLUE] == CELL_GROUND && cell_palette[CELL_LAVENDER] == CELL_ACCENT);
}

static void test_bars(void)
{
    static const uint8_t ramp[4] = { CELL_NIGHT, CELL_BROWN, CELL_RED, CELL_ROSE };
    int mirrored = 1, in = 1, again = 1;
    for (int i = 0; i < CELL_BAR_LINES; ++i)
        mirrored &= cell_bar_line(ramp, i) == cell_bar_line(ramp, CELL_BAR_LINES - 1 - i);
    CHECK(mirrored && cell_bar_line(ramp, 0) == cell_palette[CELL_NIGHT] &&
          cell_bar_line(ramp, CELL_BAR_LINES / 2) == cell_palette[CELL_ROSE]);
    for (int i = 0; i < 64; ++i)
        for (int k = 0; k < 3; ++k) {
            const double at = cell_bar_at(k, 3, 0.25 * i);
            in &= at >= 0.0 && at <= 1.0;
            again &= fabs(at - cell_bar_at(k, 3, 0.25 * i + CELL_BAR_BEATS)) < 1e-9;
        }
    CHECK(in && again);
    CHECK(fabs(cell_bar_at(0, 3, 3.0) - cell_bar_at(1, 3, 3.0)) > 0.05);
}

int main(void)
{
    test_pieces();
    test_cover();
    test_light();
    test_colours();
    test_bars();
    printf("test_cell: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
