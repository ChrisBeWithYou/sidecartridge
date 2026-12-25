/* Cells, light and colours of the cell material. See cell_shape.h. No SDL. */
#include "cell_shape.h"

#include <math.h>
#include <string.h>

#define PI_D  3.14159265358979
#define SLACK 1.0f /* pixels a corner may lie outside and still count: figures have flat feet */

/* ---- Pieces ---------------------------------------------------------------------- */

int cell_piece_at(int piece, int x, int y)
{
    const int last = CELL_TEXELS - 1, half = CELL_TEXELS / 2;
    if (x < 0 || y < 0 || x > last || y > last)
        return 0;
    const int left = x < half, top = y < half;
    /* the corner this quarter of the cell belongs to, and its neighbours along both sides */
    const int own = top ? (left ? CELL_TL : CELL_TR) : (left ? CELL_BL : CELL_BR);
    const int side = top ? (left ? CELL_TR : CELL_TL) : (left ? CELL_BR : CELL_BL);
    const int pile = top ? (left ? CELL_BL : CELL_BR) : (left ? CELL_TL : CELL_TR);
    const int from_x = left ? x : last - x, from_y = top ? y : last - y; /* 0 at the corner */
    if (piece & own) /* alone, it is a small round corner */
        return (piece & (side | pile)) || from_x + from_y < half;
    /* a missing corner between two that are there is only cut off */
    return (piece & side) && (piece & pile) && from_x + from_y > 0;
}

void cell_cover(const float *pts, int n, int cell, int even, cell_grid *out)
{
    memset(out, 0, sizeof *out);
    out->cell = cell;
    if (n < 3 || cell < 1)
        return;
    float x0 = pts[0], x1 = x0, y0 = pts[1], y1 = y0, turn = 0.0f;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        const float x = pts[2 * i], y = pts[2 * i + 1];
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
        turn += pts[2 * j] * y - x * pts[2 * j + 1];
    }
    const int step = even ? 2 : 1;
    int w = (int)((x1 - x0) / (float)(step * cell) + 0.5f) * step;
    int h = (int)((y1 - y0) / (float)(step * cell) + 0.5f) * step;
    if (even && w == h && x1 - x0 > 1.04f * (y1 - y0)) { /* wider than high, and it should show */
        if ((float)(h * cell) <= y1 - y0)
            w += step;
        else if (y1 - y0 - (float)((h - step) * cell) <= 1.25f * (float)cell)
            h -= step; /* unless that would press it flat */
    }
    if (w < 1 || h < 1)
        return;
    if (w > CELL_MAX) w = CELL_MAX;
    if (h > CELL_MAX) h = CELL_MAX;
    out->w = w;
    out->h = h;
    out->x = (int)floorf(0.5f * (x0 + x1 - (float)(w * cell)) + 0.5f);
    out->y = (int)floorf(y1 + 0.5f) - h * cell;
    /* from the shape's box to that of its cells */
    const float kx = (float)(w * cell) / (x1 - x0), ky = (float)(h * cell) / (y1 - y0);
    const float ox = (float)out->x - x0 * kx, oy = (float)out->y - y0 * ky;

    uint8_t in[CELL_MAX + 1][CELL_MAX + 1];
    memset(in, 1, sizeof in);
    for (int i = 0, j = n - 1; i < n; j = i++) {
        const float ax = ox + pts[2 * j] * kx, ay = oy + pts[2 * j + 1] * ky;
        float dx = ox + pts[2 * i] * kx - ax, dy = oy + pts[2 * i + 1] * ky - ay;
        const float len = sqrtf(dx * dx + dy * dy);
        if (len < 1e-3f)
            continue;
        const float s = turn < 0.0f ? -1.0f / len : 1.0f / len;
        dx *= s;
        dy *= s;
        for (int r = 0; r <= h; ++r)
            for (int c = 0; c <= w; ++c)
                if (dx * ((float)(out->y + r * cell) - ay) - dy * ((float)(out->x + c * cell) - ax) < -SLACK)
                    in[r][c] = 0;
    }
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c)
            out->piece[r][c] = (uint8_t)((in[r][c] ? CELL_TL : 0) | (in[r][c + 1] ? CELL_TR : 0) |
                                         (in[r + 1][c + 1] ? CELL_BR : 0) | (in[r + 1][c] ? CELL_BL : 0));
}

int cell_inside(const cell_grid *g, int col, int row)
{
    if (col < 1 || row < 1 || col + 1 >= g->w || row + 1 >= g->h)
        return 0;
    for (int r = row - 1; r <= row + 1; ++r)
        for (int c = col - 1; c <= col + 1; ++c)
            if (g->piece[r][c] != CELL_FULL)
                return 0;
    return 1;
}

/* ---- Light ----------------------------------------------------------------------- */

static int clamp_level(int l)
{
    return l < 0 ? 0 : l >= CELL_LEVELS ? CELL_LEVELS - 1 : l;
}

int cell_level(double t, double hit)
{
    const int rest = t < 0.14 ? 4 : t < 0.30 ? 3 : t < 0.68 ? 2 : t < 0.86 ? 1 : 0;
    return clamp_level(rest + (int)(2.0 * hit + 0.5));
}

int cell_petal_level(double t, double phase, double hit)
{
    /* in eighths of a beat, like colours moved along by a counter */
    const double at = phase >= 1.0 ? 0.36 : 0.14 + 0.125 * floor(8.0 * phase);
    const double off = fabs(t - at);
    const int rest = off < 0.12 ? 4 : off < 0.24 ? 3 : t < 0.80 ? 2 : 1;
    return clamp_level(rest + (int)(hit + 0.5));
}

/* ---- Colours --------------------------------------------------------------------- */

const uint32_t cell_palette[CELL_COLOURS] = {
    [CELL_NIGHT] = 0xFF120C30u,  [CELL_BLUE] = CELL_GROUND,   [CELL_WHITE] = 0xFFF1EEDFu,
    [CELL_SILVER] = 0xFFB9B6BAu, [CELL_BROWN] = 0xFF7A5424u,  [CELL_ORANGE] = 0xFFE0AC50u,
    [CELL_YELLOW] = 0xFFECE4A0u, [CELL_RED] = 0xFF843430u,    [CELL_ROSE] = 0xFFCE6454u,
    [CELL_PINK] = 0xFFE6B8ACu,   [CELL_GREEN] = 0xFF98CC80u,  [CELL_TEAL] = 0xFF3F7F80u,
    [CELL_CYAN] = 0xFF62BCA8u,   [CELL_LAVENDER] = CELL_ACCENT, [CELL_SKY] = 0xFFA8D0ECu,
    [CELL_VIOLET] = 0xFFA862DCu,
};

const uint8_t *cell_ramp(uint32_t argb)
{
    static const struct { uint32_t like; uint8_t ramp[4]; } hue[] = {
        { 0xF4B43Cu, { CELL_BROWN, CELL_ORANGE, CELL_YELLOW, CELL_WHITE } },
        { 0xEF6F5Eu, { CELL_RED, CELL_ROSE, CELL_PINK, CELL_WHITE } },
        { 0xFFC2CFu, { CELL_ROSE, CELL_PINK, CELL_WHITE, CELL_WHITE } },
        { 0xB8D94Au, { CELL_TEAL, CELL_GREEN, CELL_YELLOW, CELL_WHITE } },
        { 0x3FBFAEu, { CELL_TEAL, CELL_CYAN, CELL_CYAN, CELL_WHITE } },
        { 0x8CC8FFu, { CELL_LAVENDER, CELL_SKY, CELL_WHITE, CELL_WHITE } },
        { 0xA66BFFu, { CELL_LAVENDER, CELL_VIOLET, CELL_PINK, CELL_WHITE } },
        { 0xDEDEDEu, { CELL_LAVENDER, CELL_SILVER, CELL_WHITE, CELL_WHITE } },
    };
    long best = -1;
    int at = 0;
    for (int i = 0; i < (int)(sizeof hue / sizeof hue[0]); ++i) {
        long d = 0;
        for (int sh = 0; sh <= 16; sh += 8) {
            const long x = (long)((argb >> sh) & 255u) - (long)((hue[i].like >> sh) & 255u);
            d += x * x;
        }
        if (best < 0 || d < best) {
            best = d;
            at = i;
        }
    }
    return hue[at].ramp;
}

uint32_t cell_bar_line(const uint8_t *ramp, int i)
{
    static const uint8_t tone[CELL_BAR_LINES] = { 0, 1, 1, 2, 3, 2, 1, 1, 0 };
    return cell_palette[ramp[tone[i < 0 ? 0 : i >= CELL_BAR_LINES ? CELL_BAR_LINES - 1 : i]]];
}

double cell_bar_at(int k, int n, double beats)
{
    const double turn = beats / (double)CELL_BAR_BEATS;
    const double own = n > 0 ? (double)k / (double)n : 0.0;
    return 0.5 + 0.5 * sin(2.0 * PI_D * (turn - floor(turn) + own));
}
