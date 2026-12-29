/* A file of played notes and held chords, for sc_render --notes. One event a line, a time in ms first;
 * a # at the start or between blanks starts a comment ("#4" is a chord). The bytes and "gone" are what the app's replay scripts take as well.
 *
 *   1500 90 3C 64          bytes of a MIDI keyboard in hex: note on and off, the sustain pedal (B0 40 7F),
 *                          let go of everything (B0 7B 00). Keys below 3C (middle C) are chord keys and
 *                          are left out with a warning: write a hold line for them
 *   2000 gone              the keyboard is unplugged: everything is let go
 *   1000 hold 5 seventh=b7    the band holds this chord, written as in a song file
 *   3000 release           and lets it go
 *   3500 pedal down        the same as B0 40 7F; "pedal up" as B0 40 00
 *
 * The pedal keeps notes and the chord until it comes up; another chord takes the held one's place. */
#ifndef SC_NOTE_SCRIPT_H
#define SC_NOTE_SCRIPT_H

#include "sc/sc.h"

#include <stdio.h>

#define NOTE_SCRIPT_MAX 1024

typedef struct note_script {
    int    count;
    int    chord_keys;  /* left out */
    double ms[NOTE_SCRIPT_MAX];
    sc_cmd cmd[NOTE_SCRIPT_MAX]; /* frame not filled in; note seats neither */
} note_script;

typedef struct note_timing {
    unsigned rate;
    double   settle_ms; /* from a chord's first key to when it is known and posted */
    uint8_t  late_ms;   /* sc_cmd.u.hold.late_ms */
    int64_t  zero;      /* the frame of time 0 */
} note_timing;

/* False with a message in `why` if a line cannot be used. The times may not go back. */
bool note_script_read(note_script *n, FILE *f, char why[160]);

/* Fills in frames and seats, in the order to post. Chords count from the song's key. */
void note_script_time(note_script *n, const note_timing *t, const sc_song *song, uint8_t seat);

#endif /* SC_NOTE_SCRIPT_H */
