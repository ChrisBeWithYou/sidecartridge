/* The Chords screen: the slots, the chord under the cursor, and what each button would do to it
 * now; and its detail view. Drawing only: the state is chord_edit.h, the presses chord_keys.h. */
#ifndef SC_CHORDS_VIEW_H
#define SC_CHORDS_VIEW_H

#include "chord_edit.h"
#include "gfx.h"

typedef struct chords_view {
    int    w, h;
    const chord_edit *edit;
    const sc_song *song;     /* the band built from it, compiled */
    int    engine;           /* whose look it has */
    int    playing, sounding; /* the slot being heard, -1 = none */
    double pulse;            /* 1 on the beat, fading; 0 at rest */
    int    direction;        /* held on the D-pad, -1 = none */
    int    moves;            /* letting go of it would still move the cursor */
    int    modifier;         /* BTN_L2 or BTN_SELECT held, else -1 */
    int    tempo_waits;      /* the song's tempo is not heard yet: it comes at the bar line */
    const char *title;       /* of the built-in progression this is, NULL = it is none, or changed */
} chords_view;

/* Clears the screen and draws it, all but the hint bar. */
void chords_draw(gfx *g, const chords_view *v);

#endif /* SC_CHORDS_VIEW_H */
