/* The sheets that open from the SONG row and from the start screen: the saved songs, the built-in
 * progressions, the question before a song is deleted, and the name being changed. What is chosen
 * on them; no drawing, no SDL, unit tested. */
#ifndef SC_SONG_SHEET_H
#define SC_SONG_SHEET_H

#include "app.h"
#include "song_file.h"

typedef enum { SHEET_NONE = 0, SHEET_SONGS, SHEET_CHORDS, SHEET_DELETE, SHEET_NAME } sheet_kind;

#define SHEET_NAME_MAX 24 /* places one can go to with the D-pad */

typedef struct song_sheet {
    int    kind;
    double t_open;
    int    song, chords;                /* chosen line of each list */
    char   text[SONG_NAME_MAX];         /* SHEET_NAME: UTF-8. What the D-pad cannot write, and what is past
                                         * the last place, stays as it is */
    int    pen;                         /* letter it changes; one past the last adds one */
} song_sheet;

void sheet_open(song_sheet *s, int kind, double now_ms);
/* One step back: from the question to the songs, else closed. */
void sheet_back(song_sheet *s);
/* A direction in a list of `count` lines: Up and Down go round, Left and Right turn a page of `rows`
 * and stop at the ends. */
void sheet_move(int *at, int button, int count, int rows);
/* The first line shown, so that the chosen one is in the middle where that is possible. */
int  sheet_top(int at, int count, int rows);

void sheet_name_begin(song_sheet *s, const char *name, double now_ms);
/* Up and Down change the letter, Left and Right go along, West takes one out. A letter that is changed
 * stays a capital or small, as it was; of new ones the first of a word is a capital. */
void sheet_name_key(song_sheet *s, int button);
/* The letter at a place, "" past the end. Returns its bytes. */
int  sheet_name_letter(const song_sheet *s, int place, char out[5]);
/* The name without blanks at its ends; may be empty. */
void sheet_name_end(const song_sheet *s, char out[SONG_NAME_MAX]);

#endif /* SC_SONG_SHEET_H */
