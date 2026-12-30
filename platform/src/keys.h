/* Buttons as pictures, and the two things written with them: the hint bar and the help
 * page. Both are made from the binding table (bindings.h) and hold no words of their own
 * about what a button does. */
#ifndef SC_KEYS_H
#define SC_KEYS_H

#include "gfx.h"
#include "keys_shape.h"

#include <stdint.h>

/* Buttons of one press side by side, a bit per app_button: one cross for the directions and
 * one diamond for the face buttons, the meant ones lit, and a cap with a name for each of
 * the others. Returns the width, which keys_measure tells without drawing. */
int  keys_draw(gfx *g, uint32_t buttons, int x, int y, int size, uint32_t on, uint32_t off);
void keys_draw_center(gfx *g, uint32_t buttons, int cx, int cy, int size, uint32_t on,
                      uint32_t off);

/* One hint, hint_measure() wide. */
void hint_draw(gfx *g, const ui_binding *b, const char *label, int x, int y);
/* One row along the bottom edge: the context's hints in order, as many as fit. */
void hint_bar_draw(gfx *g, int w, int h, int ctx, int playing, int band);
/* The same for what holds while the button `with` is held. */
void hint_layer_draw(gfx *g, int w, int h, int ctx, int with, int playing, int band);

/* A line in the bar's place for a moment: where a page leaves no room for a plate. */
void note_bar_draw(gfx *g, int w, int h, const char *text);
/* One line on a plate centred at cx: what to press while L1 is held, or why a button did
 * nothing. */
void note_draw(gfx *g, int cx, int y, const char *text);

/* The melody strip while R1 is held: which button plays which note. names: the notes of the
 * eight slots of melody.h; those in `tones`, a bit each, carry the chord's colour, held ones light up.
 * hidden: no lead sits on the Stage. about: whose notes they are, about_short where that has no room.
 * frozen: they stay the same over every chord, and the strip says so. */
#define MELODY_STRIP_H 92
void melody_strip_draw(gfx *g, int cx, int y, const char names[][4], unsigned held, unsigned tones, uint32_t colour,
                       const char *sound, int hidden, int octave, int frozen, const char *about, const char *about_short);

/* The whole screen: every button of the context, in two columns. */
void help_draw(gfx *g, int w, int h, int ctx);

#endif /* SC_KEYS_H */
