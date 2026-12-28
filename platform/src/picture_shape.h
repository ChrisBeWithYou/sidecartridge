/* Where things stand in the two other pictures of the chord: GATE, a gate for every chord that we fly through on
 * the change, and LEDGES, the notes as ledges at their height that slide in from the right. No SDL, unit tested. */
#ifndef SC_PICTURE_SHAPE_H
#define SC_PICTURE_SHAPE_H

#include "stage_model.h"

/* The chords from the one that sounds on, in ticks from now: from <= 0 for the first. */
typedef struct picture_chord {
    int    slot;
    double from, to;
} picture_chord;
/* As many as begin within `ticks`, up to max. The loop goes round. */
int picture_ahead(const sc_song *song, const stage_position *pos, double ticks, picture_chord *out, int max);

/* ---- GATE ---- */
#define GATE_R     116.0f /* the gate we stand in */
#define GATE_FRAME 10.0f
#define GATE_LAMP  20.0f
#define GATE_ROOT  26.0f
/* The radius of the gate whose chord begins in `left` of the lengths of the chord before it: GATE_R at 0. */
float gate_radius(double left);
/* Corner i of n (clockwise, the first on top) of a gate of radius r; two notes are two posts, left and right. */
void  gate_corner(int i, int n, float r, float *x, float *y);

/* ---- LEDGES ---- */
#define LEDGE_STEP 12.0f  /* a semitone is this much higher */
#define LEDGE_LOW  88.0f  /* the key's own note is this far below the middle */
#define LEDGE_NOW  -144.0f /* where "now" is, from the middle */
#define LEDGE_BAR  256.0f /* a bar is this long; at more than LEDGE_FAST beats a minute three quarters of it */
#define LEDGE_FAST 180.0f
/* Height below the middle of a pitch class in a key: a note two chords share stays where it is. */
float ledge_y(int pc, int key);
/* From the middle, for something `ticks` from now, on whole steps of 2 pixels. */
float ledge_x(double ticks, float bpm);

#endif /* SC_PICTURE_SHAPE_H */
