/* Whether the song that is posted next starts from its first chord. The engine takes a changed song in at
 * a bar line and goes on at the bar the loop had reached; new chords are to be heard from their beginning
 * (sc_cmd.from_top). No SDL, unit tested.
 *
 *  - A progression that takes the place of the one there is asks for it: brought by a style, picked,
 *    stepped to, or with a song that is opened. Writing never does: the loop keeps its place.
 *  - Everything changed during a bar goes out as one song, so the wish stays until that song is posted,
 *    whatever is changed after it. The next one stands on its own.
 *  - Undo and redo ask for it when they swap the whole progression, but not on the Chords screen. When they
 *    lead back to the chords the engine has, there is nothing new to begin with, and the wish goes. */
#ifndef SC_FROM_TOP_H
#define SC_FROM_TOP_H

#include "chord_edit.h"

typedef struct from_top {
    int        on;      /* the next song starts from the top */
    int        posted;  /* there was a song, with these chords: */
    chord_song last;
} from_top;

/* Another progression as a whole. */
void from_top_new(from_top *t);
/* After an undo or a redo. whole: it swapped the progression (chord_step_whole() before it); writing: on the
 * Chords screen. */
void from_top_back(from_top *t, const chord_edit *e, int whole, int writing);
/* The engine has taken the song: it knows the wish from now on. */
void from_top_posted(from_top *t, const chord_edit *e);

#endif /* SC_FROM_TOP_H */
