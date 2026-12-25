/* The list behind CHORDS on the SONG row: everything whose chords can be put into the song that is
 * open. First "empty", then the player's own songs, newest first, then the built-in progressions in
 * groups. A song is a progression too, so there is no other kind of file for them. Which line is
 * which, what it is called and how one gets about; no drawing, no SDL, unit tested. */
#ifndef SC_CHORD_LIST_H
#define SC_CHORD_LIST_H

#include "chord_edit.h"
#include "song_session.h"

typedef enum {
    GROUP_EMPTY = 0, GROUP_YOURS, GROUP_FOUR, GROUP_BLUES, GROUP_JAZZ, GROUP_MINOR, GROUP_MODAL, GROUP_OTHER,
    GROUP_SCALE, GROUP_COUNT
} chord_group;

typedef struct chord_line {
    uint8_t group;
    int16_t source; /* a progression or a CHORD_SOURCE (chord_edit.h); not used in GROUP_YOURS */
    int16_t song;   /* its place in the session's list; -1 outside GROUP_YOURS */
} chord_line;

#define CHORD_LINES_MAX (SONGS_MAX + 96)

/* The lines in order. The song that is open is left out, and so are those that cannot be read or have
 * no chords. Returns how many. */
int  chord_lines(const song_session *s, chord_line out[CHORD_LINES_MAX]);
/* Up and Down go a line, round at the ends; Left and Right to the first line of a group: Left first
 * to that of its own. */
void chord_lines_move(const chord_line *l, int count, int *at, int button);
/* The line a line of the screen has when every group but the first has a heading above it. at = count
 * gives how many there are in all. */
int  chord_lines_row(const chord_line *l, int count, int at);

const char *chord_group_name(int group);    /* "" for the first: it needs no heading */
/* What a built-in progression is called and where it belongs. An id nobody named keeps it. */
const char *chord_source_title(int source);
int  chord_source_group(int source);
/* Entries of the table that name no progression, or one that another entry has: for the test. */
int  chord_names_faults(void);

/* "4 bars", "1 bar", "1.5 bars" */
void bars_text(int sixteenths, char *out, size_t cap);

#endif /* SC_CHORD_LIST_H */
