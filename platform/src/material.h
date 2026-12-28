/* Materials: how the Stage and the band page are made to look for each chip.
 *
 * The stage hands over a convex polygon, its colour, how hard it was just hit and where
 * the beat is; the material decides on edges, tiers and how the hit moves. A new chip's look is
 * one material and one row in the table in material.c, the stage code does not change. Engines
 * without a row borrow the block one. */
#ifndef SC_MATERIAL_H
#define SC_MATERIAL_H

#include "fx_shape.h"
#include "gfx.h"
#include "stage_model.h"

typedef struct mat_shape {
    const float *pts;    /* convex polygon, n (x, y) pairs */
    int      n;
    uint32_t colour;     /* opaque */
    uint32_t ground;     /* what lies behind, for shades and keylines */
    double   hit;        /* 0 at rest .. 1 just struck, already through `pose` */
    double   phase;      /* 0..1 since the last beat; 1 = no beat running */
    float    trait;      /* sound detail the material may show, from its row in the table; 0 = none */
    int      axis;       /* 1: the shape grows from (bx, by) to (tx, ty), like a petal */
    float    bx, by, tx, ty;
    int      keyline;    /* 1: a ground-coloured line around it */
    uint32_t backing;    /* edge only: flat fill inside the outline, 0 = none */
    int      degrade;    /* 1: over the frame budget, draw it simpler */
    int      glint_on;   /* 1: light sweeps over; it is where x + 0.6 y = glint */
    float    glint;
} mat_shape;

/* What the scenery behind the Stage moves with. A style with a world of its own (flower_world.h) has
 * `sky` painted instead of it, and its flat pieces over that. */
typedef struct mat_scene {
    int      w, h, horizon;  /* the horizon's height in pixels from the top */
    int      feet;           /* where the players stand */
    double   bar;            /* 1 on the first beat of a bar, fading with the beat; 0 at rest */
    double   beats;          /* beats played so far, running on smoothly; still when stopped */
    uint32_t ground, glow;   /* the look's ground; the colour of the chord, blending over */
    uint32_t hue;            /* the same without the blend, for looks with a fixed palette */
    int      degrade;
    float    cx, cy, scale;  /* the flower's place, and the scale of its radii */
    float    table;          /* where the chords' sound stands in its table, 0..1 */
    stage_levels level;      /* how loud the band is now */
} mat_scene;

/* A sky and a ground in given colours, where a style's world is not the chip's own scenery. */
typedef struct mat_sky {
    int      w, h, feet;
    float    horizon;
    uint32_t night, far;     /* both dark; far: towards the horizon */
    int      lifted;         /* a look with few colours takes the second darkest for the night */
    double   beats;
} mat_sky;

/* One of the effects on the band page as a large picture (fx_shape.h says what is in it; fx_art.h
 * draws it). The ground lies there already. */
typedef struct mat_effect {
    int      which, n;       /* fx_id; its step, 0 = off */
    int      repeats, rooms; /* of SPACE (fx_shape.h) */
    int      x, y, unit;     /* top left, and pixels to a unit */
    double   light[FX_STEPS + 1], jump, lift; /* as in fx_pose, already through `pose` */
    uint32_t ground, accent; /* of the look, the accent lifted so that it reads on the ground */
} mat_effect;

/* The letters of a chip's name. */
typedef enum { LETTERS_THIN = 0, LETTERS_WIDE, LETTERS_SMOOTH } mat_letters;
/* The window and the cut corner of its label on the band page: stepped, bevelled, a tube of
 * light, or a plain border of cells. */
typedef enum { PLATE_STAIRS = 0, PLATE_BEVEL, PLATE_LIT, PLATE_CELLS } mat_plate;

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
    /* What lies behind the flower in the window on the band page. NULL: the plate itself. */
    void (*window)(gfx *g, const SDL_Rect *r, double beats);
    /* An effect's picture, large, and small in 28 x 28 pixels. NULL: the plain ones of fx_art.c. */
    void (*effect)(gfx *g, const mat_effect *e);
    void (*effect_small)(gfx *g, int which, int on, int x, int y);
    /* Clears the screen to a sky of these colours. */
    void (*sky)(gfx *g, const mat_sky *s);
    /* A convex shape in one tone, much cheaper than fill: what is not a note. Nowhere brighter than its
     * colour. land: ground or water, whose edges are not drawn; ground: what lies behind it. */
    void (*flat)(gfx *g, const float *pts, int n, uint32_t argb, uint32_t ground, int land);
    uint8_t  steps;          /* even motion goes in so many steps a beat; 0 = smoothly */
    uint8_t  letters, plate; /* mat_letters, mat_plate */
    uint32_t ground;         /* behind everything, dark: every player colour reads on it */
    uint32_t accent;         /* the chip's own colour, never used for text or for a player */
} material;

/* Dithered shading on a finer grid, for the 16-bit engines (material_ramp.c). */
extern const material material_ramp;
/* Shapes lit from inside in front of the waves of a table, for the wavetable engine
 * (material_glow.c). */
extern const material material_glow;
/* Character cells in a fixed palette, for the 6581-style engine (material_cell.c). */
extern const material material_cell;
/* Shapes cut into slices in front of a recording, for the 16-bit sampler (material_cut.c). */
extern const material material_cut;
/* Solids of flat triangles over a floor of them, for the 32-bit disc era engine (material_facet.c). */
extern const material material_facet;
/* Bands of colour that move on by their palette, for the two-operator FM engine (material_cycle.c). */
extern const material material_cycle;
/* Round shapes in the light and hills in fog, for the 64-bit cart era engine (material_mist.c). */
extern const material material_mist;
/* Four tones of one ink, for the four-channel 4-bit wave engine (material_tone.c). */
extern const material material_tone;

/* Puts the materials' sprites into the atlas. Call between gfx_init and gfx_upload; returns
 * 0 when all of them fit. */
int material_build(gfx *g);
/* Parts of it: the glow material's waves, which need no atlas, and the cell material's pieces. */
void material_glow_build(void);
int  material_cell_build(gfx *g);

/* a and b in proportion u, opaque. */
uint32_t material_mix(uint32_t a, uint32_t b, double u);

/* The material of a sound engine (sc_engine_id). Never NULL. */
const material *material_of(int engine);
/* The detail of a player's sound that its chip's look shows, for mat_shape.trait. */
float material_trait(const sc_seat *seat);

/* A chip's name in its own pixel letters at an integer scale; for smooth ones use the fonts. */
int  material_name_width(const material *m, int scale, const char *s);
void material_name(gfx *g, const material *m, int scale, int x, int y, uint32_t argb, const char *s);

#endif /* SC_MATERIAL_H */
