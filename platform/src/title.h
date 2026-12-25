/* Drawing the start screen: the cartridge that lies over the Stage, in the look of the chip it
 * holds. The Stage is drawn first, whole; opaque pieces around the window then hide the rest of
 * it. title_shape.h has the places and the timeline, material.h the looks. */
#ifndef SC_TITLE_H
#define SC_TITLE_H

#include "gfx.h"
#include "title_shape.h"
#include "sc/sc_events.h"

/* Puts the shaded letters' strips into the atlas. Call between gfx_init and gfx_upload; returns
 * 0 when they fit. */
int  title_build(gfx *g);
/* The engines whose looks lead up to this one's, itself last. Returns how many. */
int  title_looks(int engine, int out[TITLE_LOOKS]);
/* look: the engine whose material the cartridge has now; chip: the name of the loaded one.
 * plain: over the frame budget, flat letters. */
void title_draw(gfx *g, const title_layout *l, const title_pose *p, int look, const char *chip, int plain);
/* The line of choices, over title_draw; about: a few words on the one pointed at, above the plate. */
void title_draw_menu(gfx *g, const title_state *s, const title_layout *l, const title_pose *p, const char *about);
/* A heard event: the first beat opens the window. Logs how long after the press the band was
 * heard. */
void title_event(title_state *s, const sc_ui_event *e, double at);

#endif /* SC_TITLE_H */
