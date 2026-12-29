/* The facet material's geometry: a shape made of a few triangles that turn in the light. Plain C, no SDL, unit
 * tested. */
#ifndef SC_FACET_SHAPE_H
#define SC_FACET_SHAPE_H

#define FACET_MAX 8 /* triangles to a shape, and corners */

typedef struct facet_fan {
    int   n;                     /* triangles: 3..FACET_MAX, 0 if there is no shape */
    float cx, cy;                /* where they meet */
    float x[FACET_MAX], y[FACET_MAX]; /* triangle k lies between corner k and the next */
    float light[FACET_MAX];      /* -1 away from the light .. 1 facing it */
} facet_fan;

/* A convex outline of n points as a fan. first: the outline's corner that must stay one (the tip of a
 * petal), or -1. turn: where the light stands, in turns. tick: the corners sit on whole pixels and one in
 * four is a pixel off, another one every tick; -1: none is. tilt 0..1: how far the shape has turned away
 * about its upright middle, 0 facing us. */
void facet_plan(const float *pts, int n, int first, double turn, int tick, float tilt, facet_fan *out);
/* The outline's corner nearest to (x, y). */
int  facet_nearest(const float *pts, int n, float x, float y);
/* Peak i of the hills behind the Stage, 0..1; they join up after FACET_HILLS. */
#define FACET_HILLS 11
float facet_hill(int i);
/* Line k of the floor, 0 at the horizon .. 1 at our feet, for `lines` lines that have come `on` 0..1 of the way
 * to the next. */
float facet_floor(int k, int lines, double on);

#endif /* SC_FACET_SHAPE_H */
