/* The cell material, for the 6581-style engine: everything is built from character cells of 8
 * pixels, whole, halved or with a corner cut, in 16 muted colours and nothing between them.
 * Two colours of a ramp are woven with wide pixels, twice as wide as they are high. Behind it a
 * plain field in a coloured border, with raster bars that swing with the beats.
 *
 * A piece is one quad from the atlas, a row of whole cells of one level is one rectangle, and
 * the bars are one rectangle per line. Geometry, light and palette: cell_shape.h. See
 * material.h. */
#include "material.h"
#include "cell_shape.h"
#include "block_shape.h"
#include "theme.h"

#include <math.h>
#include <string.h>

#define PI_F     3.14159265f
#define CELL     8
#define SMALL    30.0f /* petals up to this size are made of cells half as large, */
#define SMALL_FIGURE 43.0f /* and figures up to this one, which must be told apart */
#define WEAVE_W  128   /* texels of woven pixels in one piece */
#define EDGE     (CELL_TEXELS + 2)
#define BORDER   16
#define BAR_LINE 4     /* pixels a line of a raster bar is high */

static struct {
    atlas_rect solid[CELL_PIECES], woven[CELL_PIECES], edge[CELL_PIECES], weave;
} art;
/* The night behind the world that is being drawn, and the inside of its border. */
static struct { int night, x1, y1; } field;

int material_cell_build(gfx *g)
{
    int ok = gfx_alloc(g, WEAVE_W, CELL_TEXELS, &art.weave) == 0;
    for (int y = 0; ok && y < CELL_TEXELS; ++y)
        for (int x = 0; x < WEAVE_W; ++x)
            atlas_put(&g->img, art.weave.x + x, art.weave.y + y, ((x >> 1) + y) & 1 ? 0xFFFFFFFFu : 0x00FFFFFFu);
    for (int p = 1; ok && p < CELL_PIECES; ++p) {
        ok &= gfx_alloc(g, CELL_TEXELS, CELL_TEXELS, &art.solid[p]) == 0;
        ok &= gfx_alloc(g, CELL_TEXELS, CELL_TEXELS, &art.woven[p]) == 0;
        ok &= gfx_alloc(g, EDGE, EDGE, &art.edge[p]) == 0;
        for (int y = 0; ok && y < EDGE; ++y)
            for (int x = 0; x < EDGE; ++x) {
                int near = 0; /* one texel around the piece, corners left out */
                for (int k = 0; k < 5; ++k)
                    near |= cell_piece_at(p, x - 1 + (k == 1) - (k == 2), y - 1 + (k == 3) - (k == 4));
                atlas_put(&g->img, art.edge[p].x + x, art.edge[p].y + y, near ? 0xFFFFFFFFu : 0x00FFFFFFu);
                if (x >= CELL_TEXELS || y >= CELL_TEXELS)
                    continue;
                const int in = cell_piece_at(p, x, y);
                atlas_put(&g->img, art.solid[p].x + x, art.solid[p].y + y, in ? 0xFFFFFFFFu : 0x00FFFFFFu);
                atlas_put(&g->img, art.woven[p].x + x, art.woven[p].y + y,
                          in && (((x >> 1) + y) & 1) ? 0xFFFFFFFFu : 0x00FFFFFFu);
            }
    }
    return ok ? 0 : -1;
}

/* ---- Pieces ------------------------------------------------------------------------- */

static uint32_t pal(int c)
{
    return cell_palette[c];
}

/* A palette colour with the strength of another. */
static uint32_t faded(uint32_t c, uint32_t like)
{
    return (c & 0x00FFFFFFu) | (like & 0xFF000000u);
}

static void whole(gfx *g, const atlas_rect *r, int x, int y, int px, uint32_t c)
{
    gfx_sprite_part(g, r, 0, 0, r->w, r->h, x, y, px, c);
}

/* A row of whole cells in woven pixels. */
static void weave(gfx *g, int x, int y, int cells, int px, uint32_t c)
{
    for (int left = cells * CELL_TEXELS; left > 0; left -= WEAVE_W, x += WEAVE_W * px)
        gfx_sprite_part(g, &art.weave, 0, 0, left < WEAVE_W ? left : WEAVE_W, CELL_TEXELS, x, y, px, c);
}

static void cover(const mat_shape *s, cell_grid *q)
{
    float x0 = s->pts[0], x1 = x0, y0 = s->pts[1], y1 = y0;
    for (int i = 1; i < s->n; ++i) {
        const float x = s->pts[2 * i], y = s->pts[2 * i + 1];
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
    }
    const float small = s->axis ? SMALL : SMALL_FIGURE;
    cell_cover(s->pts, s->n, x1 - x0 <= small && y1 - y0 <= small ? CELL / 2 : CELL, !s->axis, q);
}

/* A line one fat pixel wide around the shape, to be covered by its body. */
static void outline(gfx *g, const cell_grid *q, uint32_t c)
{
    const int px = q->cell / CELL_TEXELS;
    for (int r = 0; r < q->h; ++r)
        for (int k = 0; k < q->w; ++k)
            if (q->piece[r][k] && !cell_inside(q, k, r))
                whole(g, &art.edge[q->piece[r][k]], q->x + k * q->cell - px, q->y + r * q->cell - px, px, c);
}

/* ---- Shapes -------------------------------------------------------------------------- */

/* Struck, halfway, rest: a figure has three drawings. */
static double cell_pose(double d)
{
    return d > 0.6 ? 1.0 : d > 0.14 ? 0.5 : 0.0;
}

static int level_at(const mat_shape *s, const cell_grid *q, int col, int row)
{
    const float x = (float)(q->x + col * q->cell) + 0.5f * (float)q->cell;
    const float y = (float)(q->y + row * q->cell) + 0.5f * (float)q->cell;
    int l;
    if (s->axis) {
        const float ax = s->tx - s->bx, ay = s->ty - s->by, len2 = ax * ax + ay * ay;
        const float t = len2 > 1.0f ? ((x - s->bx) * ax + (y - s->by) * ay) / len2 : 0.0f;
        l = cell_petal_level((double)t, s->phase, s->hit);
    } else {
        l = cell_level(((double)row + 0.5) / (double)q->h, s->hit);
    }
    if (s->glint_on && l < CELL_LEVELS - 1) { /* light sweeping over */
        const float off = x + 0.6f * y - s->glint;
        if (off > -10.0f && off < 10.0f)
            l = CELL_LEVELS - 2;
    }
    return s->degrade ? l & ~1 : l;
}

/* The sound's filter as a row of cells across the figure, lit as far as it is open. */
static void filter_row(gfx *g, const mat_shape *s, const cell_grid *q, uint32_t lit)
{
    const int row = q->h / 2;
    int a = 0, b = q->w;
    while (a < b && q->piece[row][a] != CELL_FULL) ++a;
    while (b > a && q->piece[row][b - 1] != CELL_FULL) --b;
    ++a;
    --b;
    if (b - a < 2)
        return;
    const int x = q->x + a * CELL, y = q->y + row * CELL, w = (b - a) * CELL;
    int on = (int)(s->trait * (float)(w / 4) + 0.5f) * 4;
    if (on < 4) on = 4;
    if (on > w) on = w;
    gfx_rect(g, x - 2, y - 2, w + 4, CELL + 4, pal(CELL_NIGHT));
    gfx_rect(g, x, y, on, CELL, lit);
}

static void cell_fill(gfx *g, const mat_shape *s)
{
    cell_grid q;
    cover(s, &q);
    if (q.w < 1)
        return;
    const int px = q.cell / CELL_TEXELS;
    const uint8_t *ramp = cell_ramp(s->colour);
    if (s->keyline || s->axis)
        outline(g, &q, pal(CELL_NIGHT));
    for (int r = 0; r < q.h; ++r) {
        const int y = q.y + r * q.cell;
        for (int c = 0; c < q.w;) {
            const int p = q.piece[r][c], x = q.x + c * q.cell;
            if (!p) {
                ++c;
                continue;
            }
            const int l = level_at(s, &q, c, r);
            const uint32_t low = pal(ramp[l / 2]), high = pal(ramp[l / 2 + (l & 1)]);
            int run = 1;
            if (p != CELL_FULL) {
                whole(g, &art.solid[p], x, y, px, low);
                if (high != low)
                    whole(g, &art.woven[p], x, y, px, high);
            } else {
                while (c + run < q.w && q.piece[r][c + run] == CELL_FULL && level_at(s, &q, c + run, r) == l)
                    ++run;
                gfx_rect(g, x, y, run * q.cell, q.cell, low);
                if (high != low)
                    weave(g, x, y, run, px, high);
            }
            c += run;
        }
    }
    if (s->trait > 0.0f && !s->axis && q.cell == CELL)
        filter_row(g, s, &q, pal(ramp[s->hit > 0.0 ? 3 : 2]));
}

/* An empty shape: a line around the dark. */
static void cell_edge(gfx *g, const mat_shape *s)
{
    cell_grid q;
    cover(s, &q);
    const int px = q.cell / CELL_TEXELS;
    outline(g, &q, pal(s->keyline || !s->backing ? cell_ramp(s->colour)[1] : CELL_LAVENDER));
    for (int r = 0; r < q.h; ++r)
        for (int c = 0; c < q.w;) {
            const int p = q.piece[r][c], x = q.x + c * q.cell, y = q.y + r * q.cell;
            int run = 1;
            if (p == CELL_FULL) {
                while (c + run < q.w && q.piece[r][c + run] == CELL_FULL)
                    ++run;
                gfx_rect(g, x, y, run * q.cell, q.cell, pal(CELL_NIGHT));
            } else if (p) {
                whole(g, &art.solid[p], x, y, px, pal(CELL_NIGHT));
            }
            c += run;
        }
}

/* ---- Light without a shape ----------------------------------------------------------- */

static int on_cell(float v)
{
    return (int)floorf(v / (float)CELL + 0.5f) * CELL;
}

/* A wave of single cells, each on the grid of the screen. */
static void cell_ring(gfx *g, float cx, float cy, float r, float thick, uint32_t argb)
{
    const int px = thick > 5.0f ? 2 : 1, half = px * CELL_TEXELS / 2;
    int n = (int)(2.0f * PI_F * r / (thick > 12.0f ? 12.0f : 20.0f)), lx = 1 << 20, ly = 0;
    if (n > 96) n = 96;
    const uint32_t c = faded(pal(cell_ramp(argb)[1]), argb);
    for (int i = 0; i < n; ++i) {
        const float a = 2.0f * PI_F * (float)i / (float)n;
        const int x = on_cell(cx + r * sinf(a)), y = on_cell(cy - r * cosf(a));
        if (x == lx && y == ly)
            continue; /* a see-through cell drawn twice would stand out */
        whole(g, &art.solid[CELL_FULL], x - half, y - half, px, c);
        lx = x;
        ly = y;
    }
}

static void cell_dot(gfx *g, float cx, float cy, float r, uint32_t argb)
{
    const int px = r >= 3.0f ? 2 : 1, half = px * CELL_TEXELS / 2;
    const int x = (int)floorf(cx + 0.5f) - half, y = (int)floorf(cy + 0.5f) - half;
    whole(g, &art.edge[CELL_FULL], x - px, y - px, px, pal(CELL_NIGHT));
    whole(g, &art.solid[CELL_FULL], x, y, px, pal(cell_ramp(argb)[1]));
}

/* Corner pieces fly off, the way their round side points. */
static void cell_burst(gfx *g, float cx, float cy, float size, float dist, uint32_t argb)
{
    static const struct { float x, y; uint8_t piece; } to[6] = {
        { -1.0f, -0.35f, CELL_TR | CELL_BR }, { -0.7f, -0.9f, CELL_TR | CELL_BR | CELL_BL },
        { -0.2f, -1.15f, CELL_BR | CELL_BL }, { 0.3f, -1.1f, CELL_BR | CELL_BL },
        { 0.75f, -0.85f, CELL_TL | CELL_BR | CELL_BL }, { 1.0f, -0.3f, CELL_TL | CELL_BL }
    };
    const uint32_t c = pal(cell_ramp(argb)[2]);
    if (dist < 1.0f)
        return;
    for (int i = 0; i < 6; ++i) {
        const float r = 0.5f * size + dist;
        whole(g, &art.solid[to[i].piece], (int)(cx + to[i].x * r) - CELL / 2, (int)(cy + to[i].y * r) - CELL / 2, 2, c);
    }
}

/* A ray of a fill: four cells on the way out, the last two half as large. */
static void cell_ray(gfx *g, const float *pts, uint32_t argb)
{
    const float x = 0.5f * (pts[0] + pts[4]), y = 0.5f * (pts[1] + pts[5]);
    for (int i = 0; i < 4; ++i) {
        const float u = 0.12f + 0.27f * (float)i;
        const int half = i < 2 ? 4 : 2;
        gfx_rect(g, (int)(x + (pts[2] - x) * u) - half, (int)(y + (pts[3] - y) * u) - half, 2 * half, 2 * half, argb);
    }
}

/* Four corners of cells around the player you play. */
static void cell_chosen(gfx *g, float cx, float cy, float r, uint32_t argb)
{
    const int half = (int)(r / (float)CELL + 0.5f) * CELL, len = half - CELL;
    const int x = (int)cx, y = (int)cy;
    for (int k = 0; k < 4; ++k) {
        const int sx = k & 1 ? 1 : -1, sy = k & 2 ? 1 : -1;
        /* from the corner, two arms and the cut between them */
        gfx_rect(g, sx < 0 ? x - half + CELL : x + half - CELL - len / 2, sy < 0 ? y - half : y + half - 4, len / 2, 4, argb);
        gfx_rect(g, sx < 0 ? x - half : x + half - 4, sy < 0 ? y - half + CELL : y + half - CELL - len / 2, 4, len / 2, argb);
        gfx_rect(g, sx < 0 ? x - half + 4 : x + half - 8, sy < 0 ? y - half + 4 : y + half - 8, 4, 4, argb);
    }
}

/* ---- Scenery ------------------------------------------------------------------------- */

/* Bars that swing past each other in the strip from y0 to y1, the last one in front. */
static void raster_bars(gfx *g, int x, int w, int y0, int y1, int line, const uint8_t *const *ramp, int n, double beats)
{
    const int high = CELL_BAR_LINES * line;
    for (int k = 0; k < n; ++k) {
        const int top = y0 + (int)(cell_bar_at(k, n, beats) * (double)(y1 - y0 - high) / (double)line + 0.5) * line;
        for (int i = 0; i < CELL_BAR_LINES; ++i)
            gfx_rect(g, x, top + i * line, w, line, cell_bar_line(ramp[k], i));
    }
}

static const uint8_t bar_dusk[4] = { CELL_NIGHT, CELL_LAVENDER, CELL_LAVENDER, CELL_VIOLET };
static const uint8_t bar_earth[4] = { CELL_NIGHT, CELL_BROWN, CELL_RED, CELL_ROSE };

static void cell_back(gfx *g, const mat_scene *c)
{
    /* the chord's own bar: its darkest colour and a thread of its light, so that the flower
     * stands out in front of it */
    const uint8_t *hue = cell_ramp(c->hue);
    const uint8_t chord[4] = { CELL_NIGHT, hue[0], hue[0], hue[1] };
    const uint8_t *const bars[3] = { bar_dusk, bar_earth, chord };
    const int floor_y = c->feet + 6;
    gfx_clear(g, c->ground);
    raster_bars(g, BORDER, c->w - 2 * BORDER, 116, c->feet - 98, BAR_LINE, c->degrade ? bars + 2 : bars, c->degrade ? 1 : 3, c->beats);
    const uint32_t line = pal(CELL_LAVENDER);
    gfx_rect(g, 0, 0, c->w, BORDER, line);
    gfx_rect(g, 0, BORDER, BORDER, floor_y - BORDER, line);
    gfx_rect(g, c->w - BORDER, BORDER, BORDER, floor_y - BORDER, line);
    if (c->bar > 0.5) { /* its inner edge lights up on the first beat of a bar */
        const uint32_t lit = pal(CELL_SKY);
        gfx_rect(g, BORDER - 4, BORDER - 4, c->w - 2 * BORDER + 8, 4, lit);
        gfx_rect(g, BORDER - 4, BORDER, 4, floor_y - BORDER, lit);
        gfx_rect(g, c->w - BORDER, BORDER, 4, floor_y - BORDER, lit);
    }
    /* the floor */
    gfx_rect(g, 0, floor_y, c->w, c->h - floor_y, pal(CELL_NIGHT));
}

static void cell_window(gfx *g, const SDL_Rect *r, double beats)
{
    const uint8_t *const bars[2] = { bar_dusk, bar_earth };
    gfx_rect(g, r->x, r->y, r->w, r->h, CELL_GROUND);
    raster_bars(g, r->x, r->w, r->y + 8, r->y + r->h - 8, 2, bars, 2, beats);
}

static void cell_shadow(gfx *g, float cx, float feet, float size, float lift)
{
    const int cells = (int)(size / (float)CELL) + (lift > 2.0f ? -1 : 1);
    if (size > 120.0f || cells < 1)
        return;
    weave(g, (int)cx - cells * CELL / 2, (int)feet - CELL + 2, cells, 2, pal(CELL_NIGHT));
}

/* The palette's nearest to a dark colour that is not much brighter. */
static int dark_like(uint32_t argb)
{
    static const uint8_t from[] = { CELL_NIGHT, CELL_BLUE, CELL_BROWN, CELL_RED, CELL_TEAL, CELL_LAVENDER };
    const int most = (int)(((argb >> 16) & 255u) * 2u + ((argb >> 8) & 255u) * 5u + (argb & 255u));
    int at = CELL_NIGHT;
    long best = -1;
    for (int i = 0; i < (int)sizeof from; ++i) {
        const uint32_t c = pal(from[i]);
        long d = 0;
        if ((int)(((c >> 16) & 255u) * 2u + ((c >> 8) & 255u) * 5u + (c & 255u)) > most + most / 8)
            continue;
        for (int sh = 0; sh <= 16; sh += 8) {
            const long x = (long)((argb >> sh) & 255u) - (long)((c >> sh) & 255u);
            d += x * x;
        }
        if (best < 0 || d < best) {
            best = d;
            at = from[i];
        }
    }
    return at;
}

/* The night in the same border as ever, and one slow bar in the colour of the land. */
static void cell_sky(gfx *g, const mat_sky *s)
{
    static const uint8_t low[4] = { CELL_NIGHT, CELL_NIGHT, CELL_BLUE, CELL_BLUE }, high[4] = { CELL_BLUE, CELL_BLUE, CELL_NIGHT, CELL_NIGHT };
    const uint8_t *const bars[1] = { s->lifted ? high : low };
    const uint32_t line = pal(CELL_LAVENDER);
    const int floor_y = s->feet + 6;
    field.night = s->lifted ? CELL_BLUE : CELL_NIGHT;
    field.x1 = s->w - BORDER;
    field.y1 = s->h;
    gfx_clear(g, pal(field.night));
    raster_bars(g, BORDER, s->w - 2 * BORDER, 116, (int)s->horizon, BAR_LINE, bars, 1, 0.5 * s->beats);
    gfx_rect(g, 0, 0, s->w, BORDER, line);
    gfx_rect(g, 0, BORDER, BORDER, floor_y - BORDER, line);
    gfx_rect(g, s->w - BORDER, BORDER, BORDER, floor_y - BORDER, line);
}

/* A rectangle as far as it lies inside the border. */
static void inside(gfx *g, int x, int y, int w, int h, uint32_t c)
{
    const int x1 = x + w < field.x1 ? x + w : field.x1, y1 = y + h < field.y1 ? y + h : field.y1;
    if (x < BORDER) x = BORDER;
    if (y < BORDER) y = BORDER;
    if (x1 > x && y1 > y)
        gfx_rect(g, x, y, x1 - x, y1 - y, c);
}

/* One colour and the night woven into it; the largest go in rows of cells instead of a grid. */
static void cell_flat(gfx *g, const float *pts, int n, uint32_t argb, uint32_t ground, int land)
{
    float x0 = pts[0], x1 = x0, y0 = pts[1], y1 = y0;
    for (int i = 1; i < n; ++i) {
        const float x = pts[2 * i], y = pts[2 * i + 1];
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
    }
    int c = dark_like(argb);
    (void)ground;
    if (c == field.night && !land) /* it still has to be seen */
        c = c == CELL_NIGHT ? CELL_BLUE : CELL_NIGHT;
    const uint32_t body = pal(c);
    if (y1 - y0 < (float)CELL || x1 - x0 < (float)CELL) { /* a line: too thin for a cell */
        if (n == 4 && pts[1] == pts[3] && pts[0] == pts[6])
            inside(g, (int)x0, (int)y0, (int)(x1 - x0 + 0.5f), (int)(y1 - y0 + 0.5f), body);
        else
            gfx_poly(g, pts, n, body);
        return;
    }
    if (land || x1 - x0 > (float)(CELL * CELL_MAX) || y1 - y0 > (float)(CELL * CELL_MAX)) {
        block_rows rows;
        block_rect q[BLOCK_MAX_RECTS];
        block_style st;
        memset(&st, 0, sizeof st);
        st.tiers = 1;
        block_cover(pts, n, CELL, &rows);
        const int count = block_fill(&rows, &st, q, BLOCK_MAX_RECTS);
        for (int i = 0; i < count; ++i)
            inside(g, q[i].x, q[i].y, q[i].w, q[i].h, body);
        return;
    }
    cell_grid q;
    cell_cover(pts, n, x1 - x0 <= SMALL && y1 - y0 <= SMALL ? CELL / 2 : CELL, 0, &q);
    const int px = q.cell / CELL_TEXELS;
    for (int r = 0; r < q.h; ++r)
        for (int k = 0; k < q.w;) {
            const int p = q.piece[r][k], x = q.x + k * q.cell, y = q.y + r * q.cell;
            int run = 1;
            if (p == CELL_FULL) {
                while (k + run < q.w && q.piece[r][k + run] == CELL_FULL)
                    ++run;
                inside(g, x, y, run * q.cell, q.cell, body);
                if (c != CELL_NIGHT && (r & 1) && x >= BORDER && x + run * q.cell <= field.x1)
                    weave(g, x, y, run, px, pal(CELL_NIGHT));
            } else if (p && x >= BORDER && x + q.cell <= field.x1) {
                whole(g, &art.solid[p], x, y, px, body);
            }
            k += run;
        }
}

/* ---- Effects ------------------------------------------------------------------------- */

/* A block of fat pixels with its corners off, s units each way, light at its head: whole colours
 * of a ramp and two of them woven, like the figures. */
static void cell_block(gfx *g, int x, int y, int s, int u, const uint8_t *ramp, double hit, int dim)
{
    const int px = u, bands = (s + CELL_TEXELS - 1) / CELL_TEXELS;
    gfx_rect(g, x - px, y, (s + 2) * px, s * px, pal(CELL_NIGHT));
    gfx_rect(g, x, y - px, s * px, (s + 2) * px, pal(CELL_NIGHT));
    for (int b = 0; b < bands; ++b) {
        const int top = b * CELL_TEXELS, rows = s - top < CELL_TEXELS ? s - top : CELL_TEXELS;
        int l = cell_level(((double)b + 0.5) / (double)bands, hit) - dim;
        if (l < 0) l = 0;
        gfx_rect(g, x, y + top * px, s * px, rows * px, pal(ramp[l / 2]));
        if (l & 1)
            gfx_sprite_part(g, &art.weave, 0, 0, s, rows, x, y + top * px, px, pal(ramp[l / 2 + 1]));
    }
    for (int k = 0; s >= 6 && k < 4; ++k)
        gfx_rect(g, k & 1 ? x + (s - 1) * px : x, k & 2 ? y + (s - 1) * px : y, px, px, pal(CELL_NIGHT));
}

/* Rooms as fields inside a border, the further the darker. */
static void cell_space(gfx *g, const mat_effect *e)
{
    const int u = e->unit, rooms = e->rooms;
    for (int i = 0; i < rooms; ++i) {
        const fx_square *q = &fx_space_room[i];
        const int x = e->x + q->x * u, y = e->y + q->y * u, s = q->size * u;
        if (i == 1)
            for (int r = 0; r < q->size; r += CELL_TEXELS)
                gfx_sprite_part(g, &art.weave, 0, 0, q->size, CELL_TEXELS, x, y + r * u, u, pal(CELL_NIGHT));
        else if (i == 2)
            gfx_rect(g, x, y, s, s, pal(CELL_NIGHT));
        gfx_rect_outline(g, x, y, s, s, i ? u : 2 * u, pal(CELL_LAVENDER));
    }
    for (int k = e->repeats; k >= 0; --k) {
        const fx_square *q = &fx_space_shape[k];
        const int up = k ? 0 : (int)(2.0 * e->jump + 0.5) * 2 * u;
        const uint8_t *ramp = cell_ramp(k ? cell_palette[CELL_SKY] : theme_dark.ink);
        /* one that sounds is lit; between the beats the far ones sink back */
        cell_block(g, e->x + q->x * u, e->y + q->y * u - up, q->size, u, ramp, e->light[k] > 0.6 ? 1.0 : 0.0, k > 3);
    }
}

/* The hill in cells of four units, banded like a raster bar from its top line down. */
static void cell_hill(gfx *g, const mat_effect *e, const int high[FX_COLUMNS])
{
    static const uint8_t body[6][2] = { /* a colour and what is woven into it, from the level down */
        { CELL_SILVER, CELL_WHITE }, { CELL_SILVER, CELL_SILVER }, { CELL_LAVENDER, CELL_SILVER },
        { CELL_LAVENDER, CELL_LAVENDER }, { CELL_LAVENDER, CELL_NIGHT }, { CELL_NIGHT, CELL_NIGHT }
    };
    const int u = e->unit, foot = e->y + FX_UNITS * u;
    for (int i = 0; i < FX_COLUMNS;) {
        const int h = (high[i] + 1) / 2 * 2, x = e->x + 2 * i * u;
        int run = 1;
        while (i + run < FX_COLUMNS && (high[i + run] + 1) / 2 * 2 == h)
            ++run;
        for (int b = 0; b < FX_LEVEL / CELL_TEXELS; ++b) { /* bands lie at fixed heights */
            const int top = FX_LEVEL - b * CELL_TEXELS, from = h < top ? h : top, rows = from - (top - CELL_TEXELS);
            if (rows <= 0)
                continue;
            gfx_rect(g, x, foot - from * u, 2 * run * u, rows * u, pal(body[b][0]));
            if (body[b][1] != body[b][0])
                gfx_sprite_part(g, &art.weave, 2 * i, 0, 2 * run, rows, x, foot - from * u, u, pal(body[b][1]));
        }
        if (h > FX_LEVEL) { /* the peak: orange coming through */
            gfx_rect(g, x, foot - h * u, 2 * run * u, (h - FX_LEVEL) * u, pal(CELL_ORANGE));
            for (int r = FX_LEVEL; r < h; r += CELL_TEXELS)
                gfx_sprite_part(g, &art.weave, 2 * i, 0, 2 * run, h - r < CELL_TEXELS ? h - r : CELL_TEXELS, x,
                                foot - (h - r + FX_LEVEL) * u, u, pal(CELL_YELLOW));
        }
        gfx_rect(g, x, foot - h * u, 2 * run * u, u, pal(CELL_WHITE));
        i += run;
    }
}

static void cell_tone(gfx *g, const mat_effect *e)
{
    int high[FX_COLUMNS];
    const int u = e->unit, foot = e->y + FX_UNITS * u;
    const int gone = fx_tone_heights(e->n, (int)(e->lift + 0.5) * 2, high);
    cell_hill(g, e, high);
    for (int i = gone; i < FX_COLUMNS; i += 2)
        gfx_rect(g, e->x + 2 * i * u, foot - FX_LEVEL * u, 2 * u, u, pal(CELL_LAVENDER));
}

static void cell_pump(gfx *g, const mat_effect *e)
{
    int high[FX_COLUMNS];
    fx_pump_heights(e->n, high);
    cell_hill(g, e, high);
    for (int i = 0; i < FX_KICKS; ++i)
        cell_block(g, e->x + fx_kick_x(i) * e->unit, e->y + fx_kick_y(e->n, e->jump) * e->unit, FX_KICK, e->unit,
                   cell_ramp(cell_palette[CELL_SKY]), e->light[0] > 0.6 ? 1.0 : 0.0, 0);
}

static void cell_effect(gfx *g, const mat_effect *e)
{
    if (e->which == FX_SPACE)
        cell_space(g, e);
    else if (e->which == FX_PUMP)
        cell_pump(g, e);
    else
        cell_tone(g, e);
}

const material material_cell = {
    "cell", cell_pose, cell_fill, cell_edge, cell_ring, cell_burst, cell_back, cell_shadow,
    cell_chosen, cell_ray, cell_dot, cell_window, cell_effect, NULL, cell_sky, cell_flat, 4, LETTERS_WIDE, PLATE_CELLS, CELL_GROUND, CELL_ACCENT
};
