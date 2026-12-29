/* What a style brings along to the chip's place, as a list of flat pieces from the back to the front, and the
 * stem of its flower. No SDL, unit tested. A material draws the pieces in its own way (`flat` in material.h);
 * none of them is ever brighter there than its colour here.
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
    double hit;                  /* ms since the last loud drum hit, large without one */
    stage_levels level;
    int    degrade;              /* 1: leave the wings and the weather out */
} world_view;

/* What a style puts at the sides of the chip's place (place.h). Fills out[max] and returns how many. */
int   flower_props(const flower_look *k, const world_view *v, world_piece *out, int max);
/* The stem from the floor to the flower's centre (x, y), with its leaves. */
int   flower_stem(const flower_look *k, const world_view *v, float x, float y, world_piece *out, int max);

float    world_luminance(uint32_t argb);
/* `tint` over `ground` by u, or by less until it is no brighter than `most`. */
uint32_t world_tone(uint32_t ground, uint32_t tint, float u, float most);
/* The most a piece with these points may have. */
float    world_limit(const world_view *v, const float *pts, int n);

#endif /* SC_FLOWER_WORLD_H */
