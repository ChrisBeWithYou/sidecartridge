/* The species of the chord flower and the world it stands in: what a style may change about them, and the
 * geometry and motion of the flower. No SDL, unit tested.
 *
 * It is a flower for every style, and it always says the same: a petal for each stated tone in the colour
 * of the chord, the root's 12 pixels longer; every tone that richness adds filled twice in bone; the bass
 * as a teal centre; and each of them answers when its note is played. A look says what shape these parts
 * have, where they stand, how they move, and what lies behind them (flower_world.h). How rich it all gets
 * is the business of the chip's material (material.h): no look knows an engine.
 *
 * A look is one row of flower_table.c, found by the style's id. A style without a row has flower_soul, whose
 * numbers are those of the first flower: it must stay the same picture, pixel for pixel. Rows begin with
 * FLOWER_SOUL and change what they need. All lengths are at scale 1, angles in degrees.
 *
 * Every shape is convex and has PETAL_PTS points at most; the materials need both. */
#ifndef SC_FLOWER_LOOK_H
#define SC_FLOWER_LOOK_H

#include "stage_model.h"

#include <stdint.h>

#define PETAL_STATIONS 7
#define PETAL_PTS      (2 * PETAL_STATIONS)
#define FLOWER_REACH   166.0f /* from its centre no part of a flower goes further, hits and swell included */
#define SEPALS_LEAST   6       /* a row of dark petals has a multiple of the tones, this many at least */
#define FLOWER_SHIFT   50.0f  /* a fan's centre lies this much lower, a hanging one's higher */
#define FLOWER_AFLOAT  78.0f  /* and that of a fan on the water, so that the water line crosses it */

/* Half the width at seven places from root to tip. */
typedef enum {
    PETAL_SPOON = 0, PETAL_ROUND, PETAL_SHELL, PETAL_WEDGE, PETAL_PADDLE, PETAL_STRAP, PETAL_LANCE, PETAL_DROP,
    PETAL_BLADE, PETAL_KITE, PETAL_OUTLINES
} petal_outline;
/* The end of a petal: two halves, three lobes, a needle, two needles. */
typedef enum { TIP_NONE = 0, TIP_SPLIT, TIP_FRILL, TIP_SPUR, TIP_FORK } petal_tip;
/* One dark shape on it: a rib, two crossbars, a spot near the root. */
typedef enum { MARK_NONE = 0, MARK_SPINE, MARK_BANDS, MARK_EYE } petal_mark;
/* Added tones: between the stated ones, behind them, short in front of them, or balls on threads. */
typedef enum { ADDED_BETWEEN = 0, ADDED_BEHIND, ADDED_INSIDE, ADDED_STAMEN } added_place;
/* The places no tone fills: outlines, dots, nothing. */
typedef enum { EMPTY_OUTLINE = 0, EMPTY_TIPS, EMPTY_NONE } empty_place;
typedef enum { CENTRE_DISC = 0, CENTRE_RINGED, CENTRE_CONE, CENTRE_STAR, CENTRE_SQUARE, CENTRE_HOLE } centre_kind;
typedef enum { STEM_NONE = 0, STEM_STRAIGHT, STEM_BENT, STEM_VINE } stem_kind;

typedef enum { NOTE_STRETCH = 0, NOTE_SNAP, NOTE_SWAY, NOTE_SHIVER, NOTE_BLOOM } note_motion;
/* When the flower swells. PULSE_HALF: on the third beat. */
typedef enum { PULSE_BEAT = 0, PULSE_BACKBEAT, PULSE_OFFBEAT, PULSE_HALF, PULSE_BAR, PULSE_BASS } pulse_kind;
/* TURN_COUNT is the first flower's: a jump on every beat, counted since the band began. The others start at
 * the same angle with every chord, so a loop closes. */
typedef enum { TURN_COUNT = 0, TURN_TICK, TURN_GLIDE, TURN_ROCK } turn_kind;
typedef enum { OPEN_ONE = 0, OPEN_ALL, OPEN_PAIRS, OPEN_SPIN, OPEN_RISE } open_kind;
typedef enum { FOLD_FOLD = 0, FOLD_SHUT, FOLD_FALL, FOLD_SHATTER, FOLD_LINGER } fold_kind;
typedef enum { FILL_NONE = 0, FILL_FLUTTER, FILL_STRAIN, FILL_WHIRL, FILL_SHED } fill_kind;
typedef enum { REST_BREATHE = 0, REST_STILL, REST_NOD } rest_kind;

/* PLACE_CHIP: the chip's own scenery. */
typedef enum { PLACE_CHIP = 0, PLACE_VOID, PLACE_FIELD, PLACE_WATER, PLACE_HALL } place_kind;
/* What stands there; `far` behind the flower, `near` in the wings. */
typedef enum { SIGHT_NONE = 0, SIGHT_PEAKS, SIGHT_POSTS, SIGHT_ARCHES, SIGHT_SUN, SIGHT_BEAMS, SIGHT_TILES, SIGHT_KINDS } sight_kind;
typedef enum { WEATHER_NONE = 0, WEATHER_SPARKS, WEATHER_KINDS } weather_kind;

typedef struct flower_look {
    /* the petal: factors on the usual length and width, the tip pushed to the side, how uneven they are */
    uint8_t outline, tip, mark;
    float   length, width, lean, rough;
    /* arrangement: 360 all around, 150..300 a fan, -150..-300 a hanging one; rows of dark petals behind */
    int16_t arc;
    uint8_t added, empty, sepals;
    uint8_t centre, stem, leaves;
    float   centre_r;
    /* motion: hold is a factor on how long an answer lasts, swell a part of the size, turn per beat */
    uint8_t note, pulse, turn_how, open, fold, fill, rest;
    float   hold, swell, turn;
    /* the world */
    uint8_t place, far, far_n, near, near_n, weather;
    uint8_t night_lifted;               /* with few colours to choose from: not the darkest but the one above */
    uint32_t night, accent_a, accent_b; /* sky and ground; sepals and sights; stem, weather, small lights */
} flower_look;

#define FLOWER_SOUL                                                                                   \
    .outline = PETAL_SPOON, .tip = TIP_NONE, .mark = MARK_NONE,                                       \
    .length = 1.0f, .width = 1.0f, .lean = 0.0f, .rough = 0.0f,                                       \
    .arc = 360, .added = ADDED_BETWEEN, .empty = EMPTY_OUTLINE, .sepals = 0,                          \
    .centre = CENTRE_DISC, .stem = STEM_NONE, .leaves = 0, .centre_r = 22.0f,                         \
    .note = NOTE_STRETCH, .pulse = PULSE_BEAT, .turn_how = TURN_COUNT, .open = OPEN_ONE,              \
    .fold = FOLD_FOLD, .fill = FILL_NONE, .rest = REST_BREATHE,                                       \
    .hold = 1.0f, .swell = 0.14f, .turn = 6.0f,                                                       \
    .place = PLACE_CHIP, .far = SIGHT_NONE, .far_n = 0, .near = SIGHT_NONE, .near_n = 0,              \
    .weather = WEATHER_NONE, .night_lifted = 0, .night = 0, .accent_a = 0, .accent_b = 0

extern const flower_look flower_soul;
/* The look of a style (its number, -1 = none). Never NULL. */
const flower_look *flower_look_of(int style);
/* 1: it has a row of its own. */
int flower_has_look(int style);

/* ---- Shapes ------------------------------------------------------------------------ */

/* A petal along angle a (0 = up, clockwise, radians) from r0 to r1, half as wide as hw doubled, its tip pushed
 * aside by `lean` radians. */
void flower_petal(int outline, float cx, float cy, float a, float r0, float r1, float hw, float lean,
                  float pts[2 * PETAL_PTS]);
/* Half the width of a stated tone's petal in a flower of n, scale 1, not below what can be read. */
float flower_petal_width(const flower_look *k, int n);
/* How much lower than the usual place the centre lies, at scale 1. */
float flower_drop(const flower_look *k);
/* How long a petal may be before what a hit and the swell add, so that it stays within FLOWER_REACH. */
float flower_longest(const flower_look *k);
/* Where it stands, in radians, before the turn: stated tone i of n, `root` being the root's number (-1 = none). */
float flower_angle(const flower_look *k, int i, int n, int root);
/* Place j of the 2n for added tones: j and j + n belong to the same tone. `added`: how many tones there are. */
float flower_added_angle(const flower_look *k, int j, int n, int added);
/* Uneven petals: the angle off, in radians, and the factor on the length, of petal i. */
void  flower_rough(const flower_look *k, int i, float *angle, float *length);

/* ---- Motion ------------------------------------------------------------------------- */

/* What a petal does when its note has strength u, 1 at the hit and falling to 0. */
typedef struct petal_answer { float longer, wider, lean; } petal_answer; /* pixels, factor, radians */
void flower_answer(const flower_look *k, double u, petal_answer *out);

/* A petal on its way in or out. u: how far it is out. */
typedef struct petal_way { float u, twist, sink; } petal_way; /* twist in radians, sink in pixels downwards */
/* Petal i of n opening, t ms after the chord began. */
void   flower_open(const flower_look *k, int i, int n, int root, double t_ms, petal_way *out);
/* How far petal i stands from the root's, to either side: 0 the root, 1 its neighbours. */
int    flower_pair(const flower_look *k, int i, int n, int root);
/* How long the old flower is still seen, and how far it has gone, 0..1. */
double flower_fold_ms(const flower_look *k);

/* Everything the motion of the whole flower depends on. */
typedef struct flower_time {
    double   now, beat_ms;
    double   at;              /* beats since the loop began */
    double   since;           /* beats since the chord began */
    double   swing;           /* where the second eighth of a beat lies, 0.5..0.75 */
    int      steps;           /* even motion goes in so many steps a beat, 0 = smoothly */
    int      playing;
    const stage_model *m;
} flower_time;

/* Strength of its pulse, 1 at the moment and falling; not yet through the material's pose. */
double flower_pulse(const flower_look *k, const flower_time *t);
/* How far it has turned, in radians. pulse: the same, through the pose. The turn of a stopped flower only
 * rocks if it nods. */
float  flower_turn(const flower_look *k, const flower_time *t, double pulse);
/* What a fill does to it: a factor on its size, and more turn. */
void   flower_strain(const flower_look *k, const flower_time *t, float *size, float *turn);

/* 0..1 out of two numbers, always the same: for scattered things. */
float flower_hash(uint32_t a, uint32_t b);

#endif /* SC_FLOWER_LOOK_H */
