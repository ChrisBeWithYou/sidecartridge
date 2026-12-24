/* The Stage: the chord as a flower, the band along the floor.
 *
 * The flower has one petal per stated chord tone, an outer row that fills in as richness
 * adds tones, and the bass as its centre. The next chord waits as a bud in the corner,
 * flies in just before the change and opens on it. Each player jumps on the notes its own
 * seat really plays. Everything is drawn through a material (material.h), so the look
 * changes with the engine family while this file stays the same. */
#ifndef SC_STAGE_H
#define SC_STAGE_H

#include "gfx.h"
#include "stage_model.h"

typedef struct stage_view {
    int    w, h;             /* output size */
    const sc_song *song;     /* the song being heard, never NULL */
    int    playing;
    double beat_ms;
    stage_position pos;
    double next_ms;          /* until the next chord */
    const char *chord;       /* symbols; empty when there are none */
    const char *next;
    const char *style;       /* ASCII, may be empty */
    int    density;          /* 0..2 */
    int    family, band;     /* family_id for the material, band_id for ground and name */
    int    selected;         /* chair drawn as selected, -1 = none */
    int    motion;           /* motion_level */
    int    degrade;          /* over the frame budget */
} stage_view;

void stage_draw(const stage_model *m, gfx *g, const stage_view *v, double now_ms);

#endif /* SC_STAGE_H */
