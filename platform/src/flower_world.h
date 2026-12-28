/* The world a style's flower stands in, as a list of flat pieces from the back to the front, and the stem.
 * No SDL, unit tested. A material draws the pieces in its own way (mat_flat in material.h), after it has
 * painted the sky; none of them is ever brighter there than its colour here.
 *
 * What is behind the flower and the words must not compete with them: world_tone holds every piece below
 * WORLD_DIM within FLOWER_REACH of the flower, below WORLD_WORDS in the corners with the words, and below
 * WORLD_WING elsewhere. The violet of a borrowed chord then still has 3:1 on it. */
#ifndef SC_FLOWER_WORLD_H
#define SC_FLOWER_WORLD_H

#include "flower_look.h"

#define WORLD_PTS    16
#define WORLD_PIECES 80
#define WORLD_DIM    0.05f  /* relative luminance */
#define WORLD_WING   0.12f
#define WORLD_WORDS  0.03f

typedef struct world_piece {
    float    pts[2 * WORLD_PTS]; /* convex */
    int      n;
    int      land;               /* 1: ground or water, without an edge of its own */
    uint32_t colour;
} world_piece;

typedef struct world_view {
    int    w, h, feet;
    float  cx, cy, scale;        /* the usual centre of the flower, and the scale of its lengths */
    double now;
    double at;                   /* beats since the loop began; stands still when stopped */
    double bar, pulse;           /* 0..1, through the pose */
    double hit;                  /* ms since the last loud drum hit, large without one */
    double turned;               /* ms since the chord changed */
    uint32_t hue, hue_old;       /* the colours of the chord and of the one before */
    stage_levels level;
    int    ripple;               /* 1: a fill is stirring the water */
    int    degrade;              /* 1: leave the wings and the weather out */
} world_view;

/* How high the horizon lies in the picture. */
float world_horizon(const flower_look *k, const world_view *v);
/* Fills out[max] and returns how many. */
int   flower_world(const flower_look *k, const world_view *v, world_piece *out, int max);
/* Only what stands at the sides, for a chip that has a place of its own (place.h). */
int   flower_props(const flower_look *k, const world_view *v, world_piece *out, int max);
/* The stem from the floor to the flower's centre (x, y), with its leaves. */
int   flower_stem(const flower_look *k, const world_view *v, float x, float y, world_piece *out, int max);
/* The line of water in front of the flower's centre; 0 when there is none. */
int   flower_waterline(const flower_look *k, const world_view *v, world_piece *out);

float    world_luminance(uint32_t argb);
/* `tint` over `ground` by u, or by less until it is no brighter than `most`. */
uint32_t world_tone(uint32_t ground, uint32_t tint, float u, float most);
/* The most a piece with these points may have. */
float    world_limit(const world_view *v, const float *pts, int n);

#endif /* SC_FLOWER_WORLD_H */
