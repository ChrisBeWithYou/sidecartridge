/* The block material's geometry: a convex polygon as rows of square cells on a fixed
 * pixel grid, shaded in flat steps. No SDL, unit tested.
 *
 * Row spans come from the polygon's edges, one intersection per row, so the cost follows
 * the height of a shape and not its area. Neighbouring cells of one shade leave as one
 * rectangle, and equal rows are joined, so a square costs a handful of rectangles. */
#ifndef SC_BLOCK_SHAPE_H
#define SC_BLOCK_SHAPE_H

#include <stdint.h>

#define BLOCK_MAX_ROWS  96
#define BLOCK_MAX_RECTS 512

typedef enum { SHADE_DARK = 0, SHADE_MID, SHADE_LIGHT, SHADE_COUNT } block_shade;

typedef struct block_rect {
    int16_t x, y, w, h;
    uint8_t shade;      /* block_shade */
} block_rect;

typedef struct block_rows {
    int cell;           /* cell size in pixels */
    int y0;             /* top of the first row */
    int n;
    int a[BLOCK_MAX_ROWS], b[BLOCK_MAX_ROWS]; /* covered x range [a, b) per row, on the grid */
} block_rows;

typedef struct block_style {
    int   tiers;        /* 1 flat, 2 a lit edge, 3 with a raised plate inside */
    int   step;         /* a hit: every shade this many steps lighter */
    float notch;        /* width of the notch as a part of the shape's width, 0 = none */
    /* Axis from (bx, by) to (tx, ty): with one, a light core grows inside the shape from
     * the root towards the tip instead of a raised plate. */
    int   axis;
    float bx, by, tx, ty;
    float reach;        /* how far along the axis the core goes, 0..1 */
} block_style;

/* Covers a convex polygon of n points with rows of cells. Rows that would be empty are
 * left out at the ends. */
void block_cover(const float *pts, int n, int cell, block_rows *out);
/* Shaded rectangles of a covered shape. Never overlapping. Returns the count. */
int  block_fill(const block_rows *r, const block_style *st, block_rect *out, int max);
/* The outline alone, one cell wide and closed, as mid-shade rectangles. */
int  block_edge(const block_rows *r, block_rect *out, int max);
/* The rows grown by px on every side, for a keyline behind the shape. */
int  block_grow(const block_rows *r, int px, block_rect *out, int max);

#endif /* SC_BLOCK_SHAPE_H */
