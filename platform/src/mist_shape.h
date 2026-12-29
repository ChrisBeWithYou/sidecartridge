/* The mist material's geometry: round shapes lit from one side, and hills in fog. Plain C, no SDL, unit tested. */
#ifndef SC_MIST_SHAPE_H
#define SC_MIST_SHAPE_H

#define MIST_POINTS 24 /* corners a shape may have */
#define MIST_HILLS  25 /* points along a line of hills */

/* A shape's outline drawn in by `u` (0 its own, 1 a point) towards a spot of light, which lies `off` of the way
 * from the middle to the upper left of the outline's box. */
void  mist_lit(const float *pts, int n, float u, float off, float *out);
/* The top of the hills at x (0..1 across the picture, beyond it too), 0..1, for one of three layers, 0 the far
 * one, after `on` pictures' widths of moving on. */
float mist_hill(int layer, float x, float on);
/* How much of the fog lies at height y, 0 at the horizon .. 1 at the top: 1 .. 0, smoothly. */
float mist_fog(float y);

#endif /* SC_MIST_SHAPE_H */
