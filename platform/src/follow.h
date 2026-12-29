/* START's band plays something nobody asked for: the opening progression of its style, in its key and at
 * its tempo. Until the player touches the song, another style brings its own. No SDL, unit tested.
 *
 *  - One state for the whole song. It ends with the first change of a chord, a length, the mode, the key
 *    or the tempo, with the first progression that is picked, be it the one that is there, and with SAVE
 *    and COPY. From then on another style is another band and nothing else: chords, key and tempo stay.
 *  - It never comes back, whatever is undone. Taking back what a style brought is a change as well: the
 *    chords and the key from before, at the tempo that is playing.
 *  - Who plays, how much, on what and which take is no part of it.
 *  - A song that was opened, and a new one, are the player's from the start. */
#ifndef SC_FOLLOW_H
#define SC_FOLLOW_H

#include "chord_edit.h"

typedef struct follow {
    int        on;      /* the song is still the app's */
    chord_song chords;  /* as the app gave them, with the key */
    float      tempo;
} follow;

/* START: the opening progression of a style for this feel. feel, next: as in sc_style_prog_tempo(). */
void follow_start(follow *f, int style, int feel, int next, chord_edit *e, float *tempo);
/* The same with a progression that is in already: START goes on with what the start screen plays. */
void follow_given(follow *f, const chord_edit *e, float tempo);
/* The song is the player's: it is new, opened or saved, or a progression was picked. */
void follow_mine(follow *f);
/* After every press: if anything is not as it was given, the song is the player's. */
void follow_look(follow *f, const chord_edit *e, float tempo);
/* The tempo went along with another feel of the style (feel_tempo.h), not by the player's hand: whose song
 * it is stays as it was. */
void follow_tempo(follow *f, float tempo);
/* Another style. While the song is the app's, puts the style's opening progression in; one step to undo,
 * however many styles one goes through. Returns 1 when it did. */
int  follow_style(follow *f, int style, int feel, int next, chord_edit *e, float *tempo);

#endif /* SC_FOLLOW_H */
