/* A small style of our own for the tests of what a feel can bring beside its patterns: a second chords
 * part, held basses and drones, drag, chord lengths, octaves. No style in the real tables has to have
 * any of it. parts_tables.c puts it in the place of a style that is there; the tests that use it are
 * linked with a core of their own (sc_core_parts in CMakeLists.txt). */
#ifndef SC_TEST_PARTS_TABLES_H
#define SC_TEST_PARTS_TABLES_H

#include "band_tables.h"

#define PARTS_STYLE SC_BAND_STYLE_metal

enum { FEEL_SECOND, FEEL_DRAG, FEEL_DRONE, FEEL_PLAIN, PARTS_FEELS };

/* Ids of patterns that no take has moves for, so what is written here is what is played. */
enum {
    COMP_HOLD = SC_BAND_COMP_stab_332, /* the chord on the one, held for the bar */
    COMP_LENGTHS,                      /* cut on 1, long on 5 and 9, a stab on 10, cut on 13 */
    COMP_LINE,                         /* low, low2, mid, top, pair on the 8ths, an octave up */
    COMP_BELLS,                        /* the chord on the one, the top on the offbeats */
    COMP_PLACED,                       /* shell, root5, pedal: targets with places of their own */
    COMP_DOWN,                         /* COMP_HOLD an octave down */
    COMP_UP2,                          /* and two up */
    COMP_END
};
enum {
    BASS_TIE = SC_BAND_BASS_pocket_low, /* the root, tied */
    BASS_TIE_FIFTH,                     /* two bars: the root tied, again in the second bar and its fifth */
    BASS_PEDAL,                         /* the tonic of the key, tied */
    BASS_PEDAL_BEATS,                   /* the same on every beat */
    BASS_PEDAL_FIFTH,                   /* the fifth of the key, tied */
    BASS_HELD,                          /* the root, held but struck every bar */
    BASS_TIE_GLIDE,                     /* the root, tied, each from the note before it over two 16ths */
    BASS_TIE_SCOOP,                     /* the root, tied, each from two semitones below */
    BASS_END
};

#endif
