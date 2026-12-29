/* The effects of the band page as pictures: where they stand in their row, and what is in them at
 * every step, in units of a 44 x 44 square. A material draws them (mat_effect in material.h), so
 * these are the numbers all looks share. Pure functions, no SDL, unit tested. */
#ifndef SC_FX_SHAPE_H
#define SC_FX_SHAPE_H

/* The effects there are, in their order on the page. The row has room for FX_PLACES. */
typedef enum { FX_SPACE = 0, FX_TONE, FX_PUMP, FX_COUNT } fx_id;
/* After them on the row, a switch and no amount: hardware mode (sc_hardware.c). It has no pick and no
 * style's own. Its name for the screen is written here and nowhere else, in capitals. */
#define FX_HARD      FX_COUNT
#define FX_STOPS     (FX_COUNT + 1)
#define FX_HARD_NAME "RAW CHIP"
#define FX_PLACES 4
#define FX_STEPS  6  /* an amount is off, or one to six pips */
#define FX_UNITS  44 /* a picture is this many units each way */

/* ---- The row ------------------------------------------------------------------------ */

/* Places in the highlighted row, in pixels from the corner of its inside. */
typedef struct fx_places {
    int unit;                  /* pixels to a unit of the picture */
    int panel_x[FX_PLACES], panel_y, panel_w;
    int picture_x, picture_y;  /* x from the panel's edge, as for the pips */
    int name_y;
    int zero_x, pips_x, pips_y; /* the mark for off, and the first pip */
    int line_y;                /* the line about the chosen one, where the panels end */
} fx_places;
#define FX_PIP       11
#define FX_PIP_PITCH 15
#define FX_LINE_H    58
/* For a row w x h inside when it stands still, with `shown` effects in the middle of it. */
void fx_layout(int w, int h, int shown, fx_places *out);
/* Left edge of effect i in a strip on a screen this wide, from the strip's own. */
int  fx_strip_x(int screen_w, int i);

/* ---- SPACE: a thing and its repeats, going off into a room ------------------------------- */

typedef struct fx_square { int x, y, size; } fx_square;
extern const fx_square fx_space_shape[FX_STEPS + 1]; /* the thing, then its repeats 1 to 6 */
extern const fx_square fx_space_room[3];             /* outlines, the nearest first */
/* How many of them at step n, and how many repeats. hard: in hardware mode, where the echo comes back
 * once and there is no room. */
int    fx_space_rooms(int n, int hard);
int    fx_space_repeats(int n, int hard);
/* Sixteenths since shape k was last heard, 0 to 4, at a place in the bar: the thing sounds on
 * every beat, repeat k k sixteenths later. */
double fx_space_since(double step, int k);

/* ---- TONE: a hill whose slope moves in from the right ------------------------------------- */

#define FX_COLUMNS 22 /* each two units wide, standing on the foot of the picture */
#define FX_LEVEL   20 /* height of what passes untouched; the peak stands above it */
/* Column heights at step n. The peak is `lift` units higher. From the second step on the flat top
 * gets teeth: that is the dirt. Returns the first column beyond the slope's shoulder, from which
 * a dashed line shows what was taken. */
int    fx_tone_heights(int n, int lift, int out[FX_COLUMNS]);

/* ---- PUMP: the same hill, pressed down wherever a kick lands on it ------------------------- */

#define FX_KICKS 2 /* in the picture: two beats of it */
#define FX_KICK  8 /* units each way */
/* Column heights at step n: level, at once down under each kick, and up again before the next. */
void   fx_pump_heights(int n, int out[FX_COLUMNS]);
/* Where kick i is. On the beat, `jump` 1, it stands in the dip, and it hangs above it until the next. */
int    fx_kick_x(int i);
int    fx_kick_y(int n, double jump);

/* ---- The switch: three players on their floor, close together or as far apart as it goes ---- */

extern const fx_square fx_hard_shape[2][3]; /* off and on; left, centre and right */
#define FX_FLOOR 38 /* where they stand */

/* ---- Small, for the strip ------------------------------------------------------------------ */

#define FX_SMALL 14
/* What a pixel of the small picture is: 0 nothing, 1 the body, 2 the part in the chip's colour.
 * outline: as it looks when the effect is off, 1 or 0. */
int    fx_small_at(int which, int x, int y, int outline);

#endif /* SC_FX_SHAPE_H */
