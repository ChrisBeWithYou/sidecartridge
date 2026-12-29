/* The cycle material's geometry: colours that move on while what they are painted on stands still. Plain C, no
 * SDL, unit tested. */
#ifndef SC_CYCLE_SHAPE_H
#define SC_CYCLE_SHAPE_H

#define CYCLE_COLOURS 12 /* round the palette of the scenery */
#define CYCLE_BANDS   5  /* inside a shape, and round its palette */
#define CYCLE_POINTS  16 /* corners a shape may have */

/* Which colour cell (cx, cy) of the plasma has, 0..CYCLE_COLOURS - 1, for cells `across` to the picture's
 * width. The pattern itself never changes: add what the palette has moved on by. */
int   cycle_plasma(int cx, int cy, int across);
/* The colour i of a palette that has moved on by `on`, as a tone 0 dark .. 1 light: up and down again. */
float cycle_tone(int i, int on, int colours);
/* Outline b of a shape, 0 its own .. CYCLE_BANDS - 1 the innermost, drawn in towards (cx, cy). */
void  cycle_inset(const float *pts, int n, float cx, float cy, int b, float *out);
/* How far down row k of the ground starts, 0 at the horizon .. 1 at our feet, for `rows` of them. */
float cycle_row(int k, int rows);

#endif /* SC_CYCLE_SHAPE_H */
