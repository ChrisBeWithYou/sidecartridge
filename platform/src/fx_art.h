/* Drawing the effects of the band page in a chip's look: large in the highlighted row, small in
 * its strip. The numbers come from fx_shape.h, the manner from the material (mat_effect in
 * material.h); a look without a manner of its own gets the plain one here, flat squares on a grid
 * of two units. */
#ifndef SC_FX_ART_H
#define SC_FX_ART_H

#include "fx_shape.h"
#include "gfx.h"

/* How a picture moves. At rest: light 0.5 everywhere, the others 0. */
typedef struct fx_pose {
    double light[FX_STEPS + 1]; /* SPACE: how lit the thing and its repeats are, 0..1 */
    double jump;                /* SPACE: the thing on the beat, 0..1 */
    double lift;                /* TONE: the peak on a chord, 0..1 */
} fx_pose;
void fx_pose_rest(fx_pose *p);
/* At a place in the bar in 16ths; hit: the chords' last note, 1 fading to 0. calm: jump half as
 * high. */
void fx_pose_at(fx_pose *p, double step, double beat_ms, double hit, int calm);

/* The small pictures' sprites. Call between gfx_init and gfx_upload; returns 0 when they fit. */
int  fx_art_build(gfx *g);
/* An effect at step n (0 = off; the switch: 0 or 1; hard: hardware mode is on for everybody) in the look of an engine, FX_UNITS * unit pixels each way.
 * plain: in that look's colours but the plain manner, which is the cheapest. */
void fx_art_draw(gfx *g, int engine, int which, int n, int hard, int x, int y, int unit, const fx_pose *p,
                 int plain);
/* 28 x 28 pixels. on 0: an outline. */
void fx_art_small(gfx *g, int engine, int which, int on, int x, int y);

#endif /* SC_FX_ART_H */
