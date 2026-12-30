/* Drawing the chord flower and its world for the Stage, through a material. Only stage.c uses this. */
#ifndef SC_STAGE_FLOWER_H
#define SC_STAGE_FLOWER_H

#include "flower_world.h"
#include "material.h"
#include "stage.h"
#include "theme.h"

#include <string.h>

typedef struct painter {
    gfx *g;
    const stage_view *v;
    const material *mat;
    const theme *th;
    uint32_t ground;
    uint32_t backing; /* inside the petals nobody plays */
    double now;
    double phase;     /* 0..1 through the current beat, 1 when none is running */
    int glint_on;     /* light sweeping over the flower, see mat_shape */
    float glint;
} painter;

static inline mat_shape shape_of(const painter *p, const float *pts, int n, uint32_t colour)
{
    mat_shape s;
    memset(&s, 0, sizeof s);
    s.pts = pts;
    s.n = n;
    s.colour = colour;
    s.ground = p->ground;
    s.phase = 1.0;
    s.degrade = p->v->degrade;
    return s;
}

/* Where the flower stands and how it is turned at this moment. */
typedef struct flower_stand {
    float cx, cy, scale, turn;
    float floor;       /* where a falling petal lands */
    double since;      /* ms since the chord changed, large without motion */
    const flower_time *time;
} flower_stand;

/* The flower whose chord sounds. */
void stage_flower_draw(const painter *p, const stage_model *m, const flower_look *k, const flower_stand *at);
/* The one before it, on its way out. */
void stage_flower_leave(const painter *p, const stage_model *m, const flower_look *k, const flower_stand *at);
/* The centre with the bass, `hit` through the pose. */
void stage_flower_centre(const painter *p, const flower_look *k, const flower_stand *at, double hit);
/* Loose petals of a fill. */
void stage_flower_shed(const painter *p, const stage_model *m, const flower_look *k, const flower_stand *at);
/* The next chord's flower in miniature. */
void stage_flower_bud(const painter *p, const flower_look *k, const flower_spec *f, float cx, float cy, float r, float turn);

#endif /* SC_STAGE_FLOWER_H */
