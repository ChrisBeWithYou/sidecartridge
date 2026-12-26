/* How wide button pictures and hints are, and how many hints a bar has room for. keys.c draws them. No
 * SDL, unit tested: a hint that matters must not fall off the end. */
#ifndef SC_KEYS_SHAPE_H
#define SC_KEYS_SHAPE_H

#include "bindings.h"

#define KEYS_S    16 /* in a line of text */
#define KEYS_L    24 /* on the help page and in the picker */
#define PIECE_GAP 3
#define WORD_GAP  5  /* between a picture and its word */

const char *keys_cap(int button);           /* what is on a cap: "L1", "Select" */
int  keys_measure(uint32_t buttons, int size); /* the buttons of one press side by side */
uint32_t keys_held(const ui_binding *b);    /* the buttons held with it */

/* One hint. With Select held it shows the whole press, "Select + R1 chords": holding Select alone tells
 * nothing. Any other held button is shown on its own, "hold L1 mute": it opens a layer. */
int  hint_measure(const ui_binding *b, const char *label);
int  hint_pressed_with(const ui_binding *b); /* it is of the first kind */
/* Two uses of one button share its picture: "L1 band hold mute". */
int  hint_joined(const ui_binding *was, const ui_binding *b);
int  hint_gap(const ui_binding *was, const ui_binding *b);
/* How many hints of a context fit in a bar w wide, and how wide they are together. */
int  hint_count(int ctx, int w, int playing, int band, int *width);

#endif /* SC_KEYS_SHAPE_H */
