/* START's band has chords, a key and a tempo nobody asked for: the opening progression of its style.
 * As long as they are the app's, another style brings its own opening progression, with its key and
 * its tempo. What the player has touched stays. No SDL, unit tested.
 *
 *  - Chords, key and tempo are each the app's or the player's. A style replaces only what is the app's.
 *  - A changed, added or deleted chord, another length, another mode or a progression that was picked,
 *    be it the same one: the chords are the player's, and with them the key, as another key would be
 *    other chords. Another key alone leaves the chords the app's: they come in the player's key.
 *  - Saving makes everything the player's. Undo gives nothing back to the app; taking back what a style
 *    brought counts as a change.
 *  - A song that was opened, and a new one, are the player's from the start. */
#ifndef SC_FOLLOW_H
#define SC_FOLLOW_H

#include "chord_edit.h"

enum { FOLLOW_CHORDS = 1, FOLLOW_KEY = 2, FOLLOW_TEMPO = 4, FOLLOW_ALL = 7 };

typedef struct follow {
    unsigned   app;     /* what is still the app's, a bit each */
    chord_song chords;  /* as the app gave them */
    float      tempo;
} follow;

/* START: the opening progression of a style for this feel, all of it the app's. feel, next: as in
 * sc_style_prog_tempo(). */
void follow_start(follow *f, int style, int feel, int next, chord_edit *e, float *tempo);
/* Everything is the player's: a new or an opened song, or this one is saved. */
void follow_mine(follow *f);
/* A progression was picked. */
void follow_picked(follow *f);
/* After every press: what is not as it was given is the player's from now on. */
void follow_look(follow *f, const chord_edit *e, float tempo);
/* Another style. Changes what is still the app's; one step to undo, however many styles one goes
 * through. Returns what it has changed, a bit each. */
unsigned follow_style(follow *f, int style, int feel, int next, chord_edit *e, float *tempo);

#endif /* SC_FOLLOW_H */
