/* The place behind the flower: each chip has one of its own, in the colours and with the camera of the games of
 * its time, and never like one of them. The chip owns the place, the chord owns its one light, and a style adds
 * a few things at the sides (flower_props in flower_world.h). The words stand on plates, so a place may be
 * bright. A chip without a row in the table keeps its material's own scenery (`back` in material.h). */
#ifndef SC_PLACE_H
#define SC_PLACE_H

#include "material.h"

typedef struct mat_place {
    const char *name;
    /* Clears the screen and paints what lies behind everything. c->ground is what `ground` gave. */
    void (*back)(gfx *g, const mat_scene *c);
    /* What the notes and players take for the line around them and for their shades, by flower_hue. */
    uint32_t (*ground)(int hue);
    /* The colour of the waves a beat sends out. */
    uint32_t (*wave)(int hue);
    /* A plate for words, dark inside. */
    void (*plate)(gfx *g, int x, int y, int w, int h, int hue);
    uint32_t backing;  /* inside a petal nobody plays; 0 = made from the ground */
    int      one_ink;  /* 1: flashes are drawn in the wave's colour too */
    int      still;    /* 1: that machine could not turn things: the flower only moves in poses */
} mat_place;

extern const mat_place place_rooftops; /* place_rooftops.c */
extern const mat_place place_paper;    /* material_tone.c */

extern const mat_place place_clouds;   /* place_clouds.c: 16-bit sampler */
extern const mat_place place_islands;  /* place_islands.c: 64-bit cart era */
extern const mat_place place_falls;    /* place_falls.c: two-operator FM */
extern const mat_place place_aqueduct; /* place_aqueduct.c: 16-bit FM */
extern const mat_place place_city;     /* place_city.c: 6581 */
extern const mat_place place_dock;     /* place_dock.c: 32-bit disc era */
extern const mat_place place_ridge;    /* place_ridge.c: wavetable */

/* For the plates: a filled rectangle with corners of radius r. */
void place_round(gfx *g, int x, int y, int w, int h, int r, uint32_t argb);

/* The place of a sound engine's chip, or NULL. */
const mat_place *place_of(int engine);

#endif /* SC_PLACE_H */
