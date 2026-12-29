/* Pictures of the effects, as numbers. See fx_shape.h. No SDL. */
#include "fx_shape.h"

#include <math.h>

/* ---- The row ------------------------------------------------------------------------ */

#define PANEL_GAP 8
#define PANEL_TOP 30  /* the row's name stands above */
#define ABOVE     3   /* from a panel's edge to its picture */
#define BELOW     59  /* from the picture to the line: name, pips and the style's mark */
#define FOOT      4   /* below the line */

void fx_layout(int w, int h, int shown, fx_places *o)
{
    const int rest = h - PANEL_TOP - ABOVE - BELOW - FX_LINE_H - FOOT; /* for the picture */
    const int across = (w - (FX_PLACES - 1) * PANEL_GAP) / FX_PLACES / 2 * 2;
    int unit = across < rest ? across / FX_UNITS : rest / FX_UNITS;
    if (unit < 1)
        unit = 1;
    const int side = unit * FX_UNITS, air = rest > side ? (rest - side) / 2 : 0;
    const int marks = 10 + (FX_STEPS - 1) * FX_PIP_PITCH + FX_PIP; /* the mark for off, then pips */
    int x = (w - shown * across - (shown - 1) * PANEL_GAP) / 2;
    for (int i = 0; i < FX_PLACES; ++i, x += across + PANEL_GAP)
        o->panel_x[i] = x;
    o->unit = unit;
    o->panel_w = across;
    o->panel_y = PANEL_TOP + air;
    o->picture_x = (across - side) / 2;
    o->picture_y = o->panel_y + ABOVE;
    o->name_y = o->picture_y + side + 4;
    o->zero_x = (across - marks) / 2;
    o->pips_x = o->zero_x + 10;
    o->pips_y = o->picture_y + side + 25;
    o->line_y = o->picture_y + side + BELOW;
}

int fx_strip_x(int screen_w, int i)
{
    return 108 + i * (122 + (screen_w > 640 ? (screen_w - 640) / FX_PLACES : 0));
}

/* ---- SPACE -------------------------------------------------------------------------- */

const fx_square fx_space_shape[FX_STEPS + 1] = {
    { 2, 28, 14 }, { 14, 24, 10 }, { 22, 20, 8 }, { 28, 16, 6 }, { 34, 14, 4 }, { 38, 10, 2 }, { 40, 6, 2 }
};
const fx_square fx_space_room[3] = { { 0, 0, 44 }, { 14, 2, 28 }, { 26, 4, 16 } };

int fx_space_rooms(int n, int hard)
{
    return hard ? 0 : n > 0 ? 3 : 1;
}

int fx_space_repeats(int n, int hard)
{
    return hard && n > 1 ? 1 : n;
}

double fx_space_since(double step, int k)
{
    const double t = step - (double)k;
    return t - 4.0 * floor(t / 4.0);
}

/* ---- TONE --------------------------------------------------------------------------- */

int fx_tone_heights(int n, int lift, int out[FX_COLUMNS])
{
    static const int cut[FX_STEPS + 1] = { 21, 18, 15, 13, 11, 9, 7 };
    static const int peak[FX_STEPS + 1] = { 0, 4, 6, 8, 10, 12, 14 };
    static const int slope[5] = { 16, 12, 8, 4, 2 };
    if (n < 0) n = 0;
    if (n > FX_STEPS) n = FX_STEPS;
    const int c = cut[n], p = n ? peak[n] + lift : 0, teeth = n < 2 ? 0 : n < 4 ? 2 : 4;
    for (int i = 0; i < FX_COLUMNS; ++i) {
        const int past = i - c - 2; /* columns down the slope */
        if (past >= 0)
            out[i] = slope[past > 4 ? 4 : past];
        else if (i <= c - 3)
            out[i] = FX_LEVEL - (i & 1 ? teeth : 0);
        else
            out[i] = FX_LEVEL + (i == c - 1 || i == c ? p : p / 2);
    }
    return c + 2;
}

/* ---- PUMP ---------------------------------------------------------------------------- */

#define KICK_AT    2  /* the column a kick begins on, */
#define KICK_WIDE  (FX_KICK / 2)
#define KICK_EVERY (FX_COLUMNS / FX_KICKS)

static int pump_depth(int n)
{
    static const int depth[FX_STEPS + 1] = { 0, 3, 6, 8, 11, 14, 16 };
    return depth[n < 0 ? 0 : n > FX_STEPS ? FX_STEPS : n];
}

void fx_pump_heights(int n, int out[FX_COLUMNS])
{
    static const int left[KICK_EVERY - KICK_WIDE] = { 78, 58, 40, 24, 11, 3, 0 }; /* percent of the dip */
    const int depth = pump_depth(n);
    for (int i = 0; i < FX_COLUMNS; ++i) {
        const int past = (i + KICK_EVERY - KICK_AT) % KICK_EVERY - KICK_WIDE;
        out[i] = FX_LEVEL - (past < 0 ? depth : (depth * left[past] + 50) / 100);
    }
}

int fx_kick_x(int i)
{
    return 2 * (KICK_AT + i * KICK_EVERY);
}

int fx_kick_y(int n, double jump)
{
    const int up = 2 * (int)(3.0 * (1.0 - (jump < 0.0 ? 0.0 : jump > 1.0 ? 1.0 : jump)) + 0.5);
    /* on the coarse grid, as the hill is drawn there */
    return FX_UNITS - (FX_LEVEL - pump_depth(n) + 1) / 2 * 2 - FX_KICK - up;
}

/* ---- The switch ----------------------------------------------------------------------- */

const fx_square fx_hard_shape[2][3] = {
    { { 8, 28, 8 }, { 18, 26, 8 }, { 28, 28, 8 } }, { { 0, 28, 8 }, { 18, 26, 8 }, { 36, 28, 8 } }
};

/* ---- Small -------------------------------------------------------------------------- */

static const char *const small_picture[FX_STOPS][FX_SMALL] = {
    [FX_SPACE] = { "..............", "...........++.", "...........++.", "..............",
                   "......++++....", "......++++....", "......++++....", "......++++....",
                   "######........", "######........", "######........", "######........",
                   "######........", "######........" },
    [FX_TONE] = { "..............", "..............", "..............", "......++......",
                  "......++......", ".....++++.....", ".....++++.....", "#########.....",
                  "##########....", "##########....", "###########...", "############..",
                  "############..", "##############" },
    [FX_PUMP] = { "..............", "..............", "..............", "..............",
                  "...++++.......", "...++++.......", "##.++++.....##", "##.++++....###",
                  "##........####", "###......#####", "##############", "##############",
                  "##############", "##############" },
    [FX_HARD] = { "..............", "..............", "..............", ".....####.....",
                  ".....####.....", "++++.####.++++", "++++.####.++++", "++++.####.++++",
                  "++++......++++", "..............", "##############", "##############",
                  "..............", ".............." }
};

static int small_part(int which, int x, int y)
{
    if (which < 0 || which >= FX_STOPS || x < 0 || y < 0 || x >= FX_SMALL || y >= FX_SMALL)
        return 0;
    const char c = small_picture[which][y][x];
    return c == '#' ? 1 : c == '+' ? 2 : 0;
}

int fx_small_at(int which, int x, int y, int outline)
{
    const int part = small_part(which, x, y);
    if (!outline)
        return part;
    if (part != 1) /* the repeats and the peak are what is missing */
        return 0;
    return small_part(which, x - 1, y) != 1 || small_part(which, x + 1, y) != 1 ||
           small_part(which, x, y - 1) != 1 || small_part(which, x, y + 1) != 1;
}
