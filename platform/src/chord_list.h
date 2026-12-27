/* The list of all chords, South on the band page's CHORDS row: everything whose chords can be put into the song that is
 * open. First "empty", then the player's own songs, newest first, then the progressions of the band's
 * style, then the general ones in groups. A song is a progression too, so there is no other kind of file for them. Which line is
 * which, what it is called and how one gets about; no drawing, no SDL, unit tested. */
#ifndef SC_CHORD_LIST_H
#define SC_CHORD_LIST_H

#include "chord_edit.h"
#include "song_session.h"

typedef enum {
    GROUP_EMPTY = 0, GROUP_YOURS, GROUP_STYLE, GROUP_FOUR, GROUP_BLUES, GROUP_JAZZ, GROUP_MINOR, GROUP_MODAL, GROUP_OTHER,
    GROUP_SCALE, GROUP_COUNT
} chord_group;

typedef struct chord_line {
    uint8_t group;
    int16_t source; /* a progression or a CHORD_SOURCE (chord_edit.h); not used in GROUP_YOURS */
    int16_t song;   /* its place in the session's list; -1 outside GROUP_YOURS */
} chord_line;

#define CHORD_LINES_MAX (SONGS_MAX + 160)

/* The columns of a line of the list, in pixels from its left: the name; then the chords, or the key and the
 * tempo of a style's progression; and at the right how long it is. A test holds every text against them. */
#define CHORD_NAME_X   20
#define CHORD_NAME_W   236
#define CHORD_SIDE_X   (CHORD_NAME_X + CHORD_NAME_W + 8)
#define CHORD_BARS_W   76  /* "32 bars", "AABA 32"; what is longer pushes the chords */
#define CHORD_GAP      10
#define CHORD_END      10  /* from the right */
/* Below the list: the chords of the chosen line, and why it suits its style. */
#define CHORD_ABOUT_LINES 4
#define CHORD_NOTE_LINES  3

/* The lines in order. "empty" is not a stop when flipping (chord_flip.h), only here: it leads to the Chords screen. The song that is open is left out, and so are those that cannot be read or have
 * no chords. style: whose progressions, -1 = none. Returns how many. */
int  chord_lines(const song_session *s, int style, chord_line out[CHORD_LINES_MAX]);
/* The line the chords there are came from, changed since or not; 0 when none of them. */
int  chord_lines_at(const chord_line *l, int count, const chord_edit *e);
/* Up and Down go a line, round at the ends; Left and Right to the first line of a group: Left first
 * to that of its own. */
void chord_lines_move(const chord_line *l, int count, int *at, int button);
/* The line a line of the screen has when every group but the first has a heading above it. at = count
 * gives how many there are in all. */
int  chord_lines_row(const chord_line *l, int count, int at);

const char *chord_group_name(int group, int style); /* "" for the first: it needs no heading */
/* What a built-in progression is called and where it belongs. An id nobody named keeps it. */
const char *chord_source_title(int source);
int  chord_source_group(int source);
/* What a line says of a built-in progression: its chords in this key, "C Am F G", and how long it is. Kept
 * for the last few asked for, so that it can be asked for in every frame; good until some thirty others
 * have been. */
typedef struct chord_look {
    int       source;
    chord_key key;
    int       sixteenths;
    char      chords[320];
    char      length[32]; /* "8 bars", "AABA 32" */
} chord_look;
const chord_look *chord_source_look(chord_key key, int source);
/* The key a style's progression was written in and its tempo: "G MINOR", "184 BPM". 0 = it is a general one,
 * which has neither. */
int  chord_source_home(int source, char key[32], char tempo[16]);
/* Entries of the table that name no progression, or one that another entry has: for the test. */
int  chord_names_faults(void);

#endif /* SC_CHORD_LIST_H */
