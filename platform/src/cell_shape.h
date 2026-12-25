/* The cell material's geometry and colours: a convex polygon as character cells, each a full
 * block, a half, a cut corner or a small corner piece, and a fixed palette of 16 muted colours
 * with a ramp of four for every colour the Stage asks for. Pure functions, no SDL, unit
 * tested. */
#ifndef SC_CELL_SHAPE_H
#define SC_CELL_SHAPE_H

#include <stdint.h>

/* ---- Pieces ---------------------------------------------------------------------- */

/* A piece is the set of its cell's corners that lie in the shape, clockwise from the top left. */
enum { CELL_TL = 1, CELL_TR = 2, CELL_BR = 4, CELL_BL = 8, CELL_FULL = 15, CELL_PIECES = 16 };

#define CELL_TEXELS 4 /* a piece is drawn on this many fat pixels each way */

/* 1 when texel (x, y) of a piece is solid. Outside the cell it is not. */
int cell_piece_at(int piece, int x, int y);

#define CELL_MAX 32 /* cells each way */

typedef struct cell_grid {
    int     cell;               /* pixels */
    int     x, y;               /* top left of the first cell */
    int     w, h;               /* cells */
    uint8_t piece[CELL_MAX][CELL_MAX]; /* [row][column] */
} cell_grid;

/* Covers a convex polygon of n points, either winding. The shape is stretched to whole cells,
 * laid out from its own middle and foot, so a figure keeps its symmetry wherever it stands. A
 * shape too small for one cell gets w = h = 0. even: an even number of cells each way, so that a
 * figure's points, in the middle of a side, come out as points. */
void cell_cover(const float *pts, int n, int cell, int even, cell_grid *out);
/* 1 when the cell and its eight neighbours are full: nothing of its outline can be seen. */
int  cell_inside(const cell_grid *g, int col, int row);

/* ---- Light ----------------------------------------------------------------------- */

/* Seven levels: even ones are the four colours of a ramp, odd ones two of them woven. */
#define CELL_LEVELS 7

/* Of a figure, t from 0 (head) to 1 (foot); hit 0..1 lifts it. */
int cell_level(double t, double hit);
/* Of a petal, t from 0 (root) to 1 (tip). phase: 0..1 through the beat, a band of light runs
 * out along the petal with it; 1 = no beat, the band rests. */
int cell_petal_level(double t, double phase, double hit);

/* ---- Colours --------------------------------------------------------------------- */

typedef enum {
    CELL_NIGHT = 0, CELL_BLUE, CELL_WHITE, CELL_SILVER, CELL_BROWN, CELL_ORANGE, CELL_YELLOW,
    CELL_RED, CELL_ROSE, CELL_PINK, CELL_GREEN, CELL_TEAL, CELL_CYAN, CELL_LAVENDER, CELL_SKY,
    CELL_VIOLET, CELL_COLOURS
} cell_colour;

#define CELL_GROUND 0xFF281E62u /* CELL_BLUE and CELL_LAVENDER, for initializers */
#define CELL_ACCENT 0xFF7468C4u
extern const uint32_t cell_palette[CELL_COLOURS]; /* opaque 0xAARRGGBB */

/* The ramp for a colour, dark to light: that of the nearest hue this palette can show. The
 * second one is what the eye takes for the shape's colour. */
const uint8_t *cell_ramp(uint32_t argb);

/* Raster bars: the colour of line i of CELL_BAR_LINES in a bar of these four colours, the
 * first at both edges and the last in the middle. */
#define CELL_BAR_LINES 9
uint32_t cell_bar_line(const uint8_t *ramp, int i);
/* Where bar k of n stands, 0..1 of the way down, after `beats`. They swing past each other and
 * are back where they were after 16 beats. */
#define CELL_BAR_BEATS 16
double cell_bar_at(int k, int n, double beats);

#endif /* SC_CELL_SHAPE_H */
