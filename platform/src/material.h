/* Materials: how the Stage's shapes are made to look for each engine family.
 *
 * The stage hands over a convex polygon, its colour, how hard it was just hit and where
 * the beat is; the material decides on edges, tiers and how the hit moves. A new material
 * is one more table entry, the stage code does not change. Families without their own
 * material yet borrow the block one. */
#ifndef SC_MATERIAL_H
#define SC_MATERIAL_H

#include "gfx.h"

typedef struct mat_shape {
    const float *pts;    /* convex polygon, n (x, y) pairs */
    int      n;
    uint32_t colour;     /* opaque */
    uint32_t ground;     /* what lies behind, for shades and keylines */
    double   hit;        /* 0 at rest .. 1 just struck, already through `pose` */
    double   phase;      /* 0..1 since the last beat; 1 = no beat running */
    float    trait;      /* sound detail the material may show (block: pulse duty), 0 = none */
    int      axis;       /* 1: the shape grows from (bx, by) to (tx, ty), like a petal */
    float    bx, by, tx, ty;
    int      keyline;    /* 1: a ground-coloured line around it */
    uint32_t backing;    /* edge only: flat fill inside the outline, 0 = none */
    int      degrade;    /* 1: over the frame budget, draw it simpler */
} mat_shape;

typedef struct material {
    const char *name;
    /* How a decay moves in this material: smooth, or in steps. */
    double (*pose)(double decay);
    void (*fill)(gfx *g, const mat_shape *s);
    /* Outline only: muted players and petals nobody plays. */
    void (*edge)(gfx *g, const mat_shape *s);
    /* The wave a beat sends out, r from the centre, thick in pixels. */
    void (*ring)(gfx *g, float cx, float cy, float r, float thick, uint32_t argb);
    /* Pieces thrown off a struck drum: dist pixels away from a player of size px. */
    void (*burst)(gfx *g, float cx, float cy, float size, float dist, uint32_t argb);
} material;

/* Rippling shells, for the FM family (material_shell.c). */
extern const material material_shell;

/* a and b in proportion u, opaque. */
uint32_t material_mix(uint32_t a, uint32_t b, double u);

/* The material of an engine family (family_id in theme.h). Never NULL. */
const material *material_get(int family);

#endif /* SC_MATERIAL_H */
