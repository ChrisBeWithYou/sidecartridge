/* The cut material's geometry: a shape sliced like a recording. Plain C, no SDL, unit tested. */
#ifndef SC_CUT_SHAPE_H
#define SC_CUT_SHAPE_H

#define CUT_SLICES 5
#define CUT_PTS    40 /* the most corners a slice can have: two more than its shape */

typedef struct cut_line {
    float ax, ay;        /* one unit along the shape: the cuts lie across this */
    float from, length;  /* where the shape begins and how long it is, along that way */
} cut_line;

/* Which way a convex shape of n points is cut: across the way from (bx, by) to (tx, ty) if axis, or
 * level. */
void  cut_plan(const float *pts, int n, int axis, float bx, float by, float tx, float ty, cut_line *out);
/* Slice k, with `gap` pixels between two slices and `move` pixels sideways. Returns its corners, 0 if
 * nothing is left of it. n is at most CUT_PTS - 2. */
int   cut_slice(const float *pts, int n, const cut_line *c, int k, float gap, float move, float *out);
/* How far slice k jumps when it is struck, -1..1. */
float cut_jump(int k);
/* Column i of the recording behind the Stage, 0..1. It joins up with itself after CUT_COLUMNS. */
#define CUT_COLUMNS 64
float cut_wave(int i);

#endif /* SC_CUT_SHAPE_H */
