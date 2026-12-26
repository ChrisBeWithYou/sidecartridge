/* Flipping through chords, on the CHORDS row of the band page and with Select and Down on the Stage: the
 * stops, their order and what undoes it. No drawing, no SDL, unit tested.
 *
 *  - The stops are the player's own chords, if there are any, and then the progressions of the band's
 *    style, round. There is no empty one, and the general progressions are only in the list.
 *  - The player's own are whatever was written, opened or picked and is none of the style's. They are kept
 *    here, so flipping never loses them. Written on from a progression of the style, they are that.
 *  - After a change of style the chords of the old one stay, as a stop of their own before the new ones.
 *  - Chords taken from another of the player's songs have that song's name for as long as they are those.
 *  - A song file keeps the stops: the player's own chords as they are, what is built in only by its id.
 *  - A run of flips is one step to undo, and one press takes it back (chord_edit.h). */
#ifndef SC_CHORD_FLIP_H
#define SC_CHORD_FLIP_H

#include "chord_edit.h"
#include "picker.h"
#include "song_file.h"
#include "sc/sc.h"

typedef struct chord_flip {
    int        has_own;
    chord_song own;
    int        guest;   /* a progression of another style that was there when the style changed; -1 = none */
    chord_song taken;                 /* the last chords taken from another song, */
    char       taken_from[SONG_NAME_MAX]; /* and its name; "" = none */
} chord_flip;

/* Another song. */
void flip_new(chord_flip *f);
/* After every change of the chords or the style: keeps what is the player's own. */
void flip_look(chord_flip *f, const chord_edit *e, int style);
/* The chords there are now have just been taken from a song of this name. */
void flip_taken(chord_flip *f, const chord_edit *e, const char *name);
/* What a file keeps of this beside the chords that play (already in `d` or in `e`), and back; _from_doc
 * begins anew, and flip_look() comes after it. */
void flip_to_doc(const chord_flip *f, const chord_edit *e, int style, song_doc *d);
void flip_from_doc(chord_flip *f, const chord_edit *e, const song_doc *d);

int  flip_stops(const chord_flip *f, int style);
/* The stop the chords are, from 0; -1 = none, there are no chords. */
int  flip_place(const chord_flip *f, const chord_edit *e, int style);
/* Their place among the style's own, from 0; -1 = they are none of those. */
int  flip_in_style(const chord_edit *e, int style);
/* To the next stop (dir 1) or the one before (-1), in the key there is. 0 = there is no other. */
int  flip_go(const chord_flip *f, chord_edit *e, int style, int dir);

/* What the chords are called: the name of a progression or of the song they were taken from, "YOUR OWN" or
 * "NO CHORDS YET". Good for as long as `f` stays as it is. */
const char *flip_name(const chord_flip *f, const chord_edit *e);
/* Which of how many of the style's: "3 OF 9"; "9 MORE" on a stop before them; nothing without a style. */
void flip_count(const chord_edit *e, int style, char *out, size_t cap);
/* What the row says of the chords, worked out once for as long as they stay: this takes a while. */
typedef struct flip_words {
    const char *name;
    char        count[32];
    int         source;  /* the progression they are, unchanged; below 0 = none */
} flip_words;
void flip_words_make(flip_words *w, const chord_flip *f, const chord_edit *e, int style);
/* The song that is heard has other chords than the one that is wanted. */
int  flip_waits(const sc_song *heard, const sc_song *want);

/* The chords as symbols on the open row, in as many lines as it takes: where each one is, in the largest
 * face they fit in. Returns 0 when some do not fit in the smallest; those have no place (x -1). */
typedef struct flip_spots {
    int   face, line_h;
    int   count;
    short x[SC_MAX_CHORDS], y[SC_MAX_CHORDS];
    char  name[SC_MAX_CHORDS][SC_SYMBOL_MAX];
} flip_spots;
int  flip_spots_make(flip_spots *s, const chord_edit *e, int w, int h);

/* The line with the name, in a row w wide with something right_w wide standing at its end: the room of what
 * slides there, and in it, beside a name name_w wide, how much there is for the style a guest is from; 0 = too
 * little to read anything in. */
#define FLIP_FROM_GAP SLIDE_GAP
slide_room flip_name_room(int w, int right_w);
int  flip_from_room(int w, int name_w, int right_w);

/* The parts of the open row, in pixels from the top of its inside, h high; note_lines: of what is said about
 * the progression. */
#define FLIP_NAME_Y     32
#define FLIP_CHORDS_Y   58
#define FLIP_NOTE_LINE  18
#define FLIP_NOTE_LINES 4
#define FLIP_FOOT       22 /* the last line, from the bottom */
int  flip_chords_h(int h, int note_lines);

#endif /* SC_CHORD_FLIP_H */
