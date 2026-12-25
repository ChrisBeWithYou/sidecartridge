/* Materials: how the Stage's shapes are made to look for each engine family.
 *
 * The stage hands over a convex polygon, its colour, how hard it was just hit and where
 * the beat is; the material decides on edges, tiers and how the hit moves. A new material
 * is one more table entry, the stage code does not change. Families without their own
 * material yet borrow the block one. */
#ifndef SC_MATERIAL_H
#define SC_MATERIAL_H

#include "gfx.h"
#include "stage_model.h"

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
    int      glint_on;   /* 1: light sweeps over; it is where x + 0.6 y = glint */
    float    glint;
} mat_shape;

/* What the scenery behind the Stage moves with. A scene picked by the style can later draw
 * over it, between this and the flower. */
typedef struct mat_scene {
    int      w, h, horizon;  /* the horizon's height in pixels from the top */
    double   beats;          /* beats played so far, running on smoothly; still when stopped */
    uint32_t ground, glow;   /* the family's ground; the colour of the chord */
    int      degrade;
    float    cx, cy, scale;  /* the flower's place, and the scale of its radii */
    float    table;          /* where the chords' sound stands in its table, 0..1 */
    stage_levels level;      /* how loud the band is now */
} mat_scene;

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
    /* Clears the screen and paints what lies behind everything. NULL: the plain ground. */
    void (*back)(gfx *g, const mat_scene *c);
    /* The shadow of something size wide standing on (cx, feet), lift pixels up. NULL: none. */
    void (*shadow)(gfx *g, float cx, float feet, float size, float lift);
    /* Three more the Stage draws plainly when they are NULL: the ring around the player you
     * play, one ray of a fill (root, tip, root), and small dots. */
    void (*chosen)(gfx *g, float cx, float cy, float r, uint32_t argb);
    void (*ray)(gfx *g, const float *pts, uint32_t argb);
    void (*dot)(gfx *g, float cx, float cy, float r, uint32_t argb);
    int smooth; /* 1: no pixel lettering on the Stage either */
} material;

/* Dithered shading on a finer grid, for the 16-bit engines (material_ramp.c). */
extern const material material_ramp;
/* Shapes lit from inside in front of the waves of a table, for the wavetable engine
 * (material_glow.c). */
extern const material material_glow;

/* Puts the materials' sprites into the atlas. Call between gfx_init and gfx_upload; returns
 * 0 when all of them fit. */
int material_build(gfx *g);
/* The part of it that needs no atlas: the glow material's waves. */
void material_glow_build(void);

/* a and b in proportion u, opaque. */
uint32_t material_mix(uint32_t a, uint32_t b, double u);

/* The material of a look (family_id in theme.h). Never NULL. */
const material *material_get(int family);

#endif /* SC_MATERIAL_H */
