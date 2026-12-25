/* Geometry of the glow material: rounded outlines, outlines moved in and out, and the waves of
 * the landscape. Pure functions, no SDL, unit tested. Points are (x, y) pairs. */
#ifndef SC_GLOW_SHAPE_H
#define SC_GLOW_SHAPE_H

#define GLOW_PTS     40   /* the most points glow_round makes */
#define GLOW_WAVES   7    /* lines of the landscape, from a sine to a square */
#define GLOW_SAMPLES 64   /* one cycle */

/* A smooth outline of a convex polygon: up to 8 corners get a curve of 5 points each, and the
 * long sides of a triangle or a square 2 more, so that light spreads evenly over them; more
 * corners are cut once. Returns the number of points, at most GLOW_PTS; 0 when it cannot. */
int   glow_round(const float *pts, int n, float *out);
/* The outline moved d pixels outward (inward when negative), along the mean of the normals of
 * the two edges at each point. Works for either winding. */
void  glow_offset(const float *pts, int n, float d, float *out);
/* The same for an open line that runs to the right: d pixels upward. */
void  glow_beside(const float *pts, int n, float d, float *out);
/* The outline drawn together around (cx, cy) to `keep` of its size, and the smaller the rounder:
 * a circle of radius r at `keep` 0. */
void  glow_melt(const float *pts, int n, float cx, float cy, float keep, float r, float *out);
void  glow_centre(const float *pts, int n, float *cx, float *cy);
/* How deep a line may run inside the outline without crossing itself; at most `most`. */
float glow_inset(const float *pts, int n, float most);

/* One cycle of every wave, -1 to 1: sine, triangle, saw and square with the steps between. */
void  glow_waves(float wave[GLOW_WAVES][GLOW_SAMPLES]);
/* The wave between two neighbours (k from 0 to GLOW_WAVES - 1) at `cycles`, any number. */
float glow_wave_at(float wave[GLOW_WAVES][GLOW_SAMPLES], float k, float cycles);

#endif /* SC_GLOW_SHAPE_H */
