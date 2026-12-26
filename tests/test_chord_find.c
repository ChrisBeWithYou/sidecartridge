/* The chord a set of held notes makes (sc_chord_find): the design's table of hands, then rules that
 * must hold for every set of notes in every key and mode. */
#include "sc_chord_model.h"
#include "test_util.h"

/* ---- The table --------------------------------------------------------------------------------- */

typedef struct hand_row {
    int         n, key, mode, count;
    uint8_t     notes[8];
    uint8_t     h[4];
    int         status;
    const char *symbol;
    int         cost;      /* -1 = not stated */
    int         filled;    /* pitch class mask, -1 = not stated */
    int         rootless;
} hand_row;

enum { MAJ = SC_MODE_MAJOR, MIN = SC_MODE_MINOR, DOR = SC_MODE_DORIAN, MIX = SC_MODE_MIXOLYDIAN,
       LYD = SC_MODE_LYDIAN, HMIN = SC_MODE_HARMONIC_MINOR, MMIN = SC_MODE_MELODIC_MINOR,
       LOC = SC_MODE_LOCRIAN };
#define NONE  SC_FIND_NONE
#define ONE   SC_FIND_ONE
#define TWO   SC_FIND_TWO
#define CHORD SC_FIND_CHORD

/* row, key, mode, notes held, slot, status, symbol, cost, filled, rootless */
static const hand_row ROWS[] = {
    /* Triads, one octave */
    { 1, 0, MAJ, 3, { 48, 52, 55 }, { 0x00, 0x00, 0x00, 0x00 }, CHORD, "C", 0, -1, 0 },
    { 2, 0, MAJ, 3, { 50, 53, 57 }, { 0x01, 0x00, 0x00, 0x00 }, CHORD, "Dm", 0, -1, 0 },
    { 3, 0, MAJ, 3, { 52, 55, 59 }, { 0x02, 0x00, 0x00, 0x00 }, CHORD, "Em", 0, -1, 0 },
    { 4, 0, MAJ, 3, { 48, 53, 57 }, { 0x03, 0x00, 0x00, 0x00 }, CHORD, "F", 0, -1, 0 },
    { 5, 0, MAJ, 3, { 50, 55, 59 }, { 0x04, 0x00, 0x00, 0x00 }, CHORD, "G", 0, -1, 0 },
    { 6, 0, MAJ, 3, { 48, 52, 57 }, { 0x05, 0x00, 0x00, 0x00 }, CHORD, "Am", 0, -1, 0 },
    { 7, 0, MAJ, 3, { 50, 53, 59 }, { 0x06, 0x00, 0x00, 0x00 }, CHORD, "Bdim", 0, -1, 0 },
    { 8, 9, MIN, 3, { 52, 56, 59 }, { 0x24, 0x00, 0x00, 0x00 }, CHORD, "E", 0, -1, 0 },
    { 9, 9, MIN, 3, { 52, 55, 59 }, { 0x04, 0x00, 0x00, 0x00 }, CHORD, "Em", 0, -1, 0 },
    { 10, 9, MIN, 3, { 50, 55, 59 }, { 0x06, 0x00, 0x00, 0x00 }, CHORD, "G", 0, -1, 0 },
    { 11, 0, MAJ, 3, { 48, 52, 56 }, { 0x20, 0x03, 0x00, 0x00 }, CHORD, "Caug", 1, -1, 0 },
    { 12, 0, MAJ, 3, { 50, 54, 58 }, { 0x21, 0x03, 0x00, 0x00 }, CHORD, "Daug", 1, -1, 0 },
    { 13, 9, HMIN, 3, { 48, 52, 56 }, { 0x02, 0x00, 0x00, 0x00 }, CHORD, "Caug", 1, -1, 0 },
    { 14, 0, MAJ, 4, { 40, 43, 48, 52 }, { 0x00, 0x00, 0x00, 0x00 }, CHORD, "C", 0, -1, 0 },
    { 15, 0, MAJ, 4, { 36, 48, 52, 55 }, { 0x00, 0x00, 0x00, 0x00 }, CHORD, "C", 0, -1, 0 },
    /* Outside the key, and other modes */
    { 16, 0, MAJ, 3, { 48, 53, 56 }, { 0x23, 0x01, 0x00, 0x00 }, CHORD, "Fm", 0, -1, 0 },
    { 17, 0, MAJ, 3, { 48, 51, 56 }, { 0x0D, 0x00, 0x00, 0x00 }, CHORD, "Ab", 0, -1, 0 },
    { 18, 0, MAJ, 3, { 50, 53, 58 }, { 0x0E, 0x00, 0x00, 0x00 }, CHORD, "Bb", 0, -1, 0 },
    { 19, 0, MAJ, 3, { 49, 53, 56 }, { 0x09, 0x00, 0x00, 0x00 }, CHORD, "Db", 0, -1, 0 },
    { 20, 0, MAJ, 3, { 49, 52, 55 }, { 0x30, 0x02, 0x00, 0x00 }, CHORD, "C#dim", 0, -1, 0 },
    { 21, 0, MAJ, 3, { 48, 54, 57 }, { 0x13, 0x00, 0x00, 0x00 }, CHORD, "F#dim", 0, -1, 0 },
    { 22, 0, MAJ, 3, { 49, 54, 58 }, { 0x0C, 0x00, 0x00, 0x00 }, CHORD, "Gb", 0, -1, 0 },
    { 23, 0, MAJ, 3, { 51, 55, 58 }, { 0x0A, 0x00, 0x00, 0x00 }, CHORD, "Eb", 0, -1, 0 },
    { 24, 0, MAJ, 3, { 51, 54, 58 }, { 0x2A, 0x01, 0x00, 0x00 }, CHORD, "Ebm", 0, -1, 0 },
    { 25, 9, MIN, 3, { 50, 53, 58 }, { 0x09, 0x00, 0x00, 0x00 }, CHORD, "Bb", 0, -1, 0 },
    { 26, 9, MIN, 3, { 49, 52, 57 }, { 0x20, 0x00, 0x00, 0x00 }, CHORD, "A", 0, -1, 0 },
    { 27, 3, MAJ, 3, { 51, 54, 59 }, { 0x0D, 0x00, 0x00, 0x00 }, CHORD, "Cb", 0, -1, 0 },
    { 28, 4, MAJ, 3, { 48, 52, 57 }, { 0x23, 0x01, 0x00, 0x00 }, CHORD, "Am", 0, -1, 0 },
    { 29, 7, MIX, 3, { 48, 53, 57 }, { 0x06, 0x00, 0x00, 0x00 }, CHORD, "F", 0, -1, 0 },
    { 30, 11, LOC, 3, { 50, 53, 59 }, { 0x00, 0x00, 0x00, 0x00 }, CHORD, "Bdim", 0, -1, 0 },
    { 31, 9, HMIN, 3, { 48, 52, 55 }, { 0x22, 0x00, 0x00, 0x00 }, CHORD, "C", 0, -1, 0 },
    { 32, 9, HMIN, 3, { 50, 55, 59 }, { 0x0E, 0x00, 0x00, 0x00 }, CHORD, "G", 0, -1, 0 },
    { 33, 9, HMIN, 4, { 48, 52, 54, 57 }, { 0x35, 0x0A, 0x00, 0x00 }, CHORD, "F#m7b5", 0, -1, 0 },
    { 34, 9, MMIN, 4, { 48, 52, 54, 57 }, { 0x45, 0x00, 0x00, 0x00 }, CHORD, "F#m7b5", 0, -1, 0 },
    /* Sevenths, one octave */
    { 35, 0, MAJ, 4, { 48, 52, 55, 59 }, { 0x40, 0x00, 0x00, 0x00 }, CHORD, "Cmaj7", 0, -1, 0 },
    { 36, 0, MAJ, 4, { 48, 50, 53, 57 }, { 0x41, 0x00, 0x00, 0x00 }, CHORD, "Dm7", 0, -1, 0 },
    { 37, 0, MAJ, 4, { 48, 52, 53, 57 }, { 0x43, 0x00, 0x00, 0x00 }, CHORD, "Fmaj7", 0, -1, 0 },
    { 38, 0, MAJ, 4, { 50, 53, 55, 59 }, { 0x44, 0x00, 0x00, 0x00 }, CHORD, "G7", 0, -1, 0 },
    { 39, 0, MAJ, 4, { 48, 52, 55, 57 }, { 0x45, 0x00, 0x00, 0x00 }, CHORD, "Am7", 0, -1, 0 },
    { 40, 9, MIN, 4, { 48, 52, 55, 57 }, { 0x40, 0x00, 0x00, 0x00 }, CHORD, "Am7", 0, -1, 0 },
    { 41, 0, MAJ, 4, { 50, 53, 57, 59 }, { 0x46, 0x00, 0x00, 0x00 }, CHORD, "Bm7b5", 0, -1, 0 },
    { 42, 0, MAJ, 4, { 48, 52, 55, 58 }, { 0x00, 0x08, 0x00, 0x00 }, CHORD, "C7", 0, -1, 0 },
    { 43, 0, MAJ, 4, { 48, 50, 54, 57 }, { 0x21, 0x08, 0x00, 0x00 }, CHORD, "D7", 0, -1, 0 },
    { 44, 9, MIN, 4, { 50, 52, 56, 59 }, { 0x44, 0x00, 0x00, 0x00 }, CHORD, "E7", 0, -1, 0 },
    { 45, 9, MIN, 4, { 50, 52, 55, 59 }, { 0x04, 0x08, 0x00, 0x00 }, CHORD, "Em7", 0, -1, 0 },
    { 46, 0, MAJ, 4, { 49, 53, 56, 59 }, { 0x09, 0x08, 0x00, 0x00 }, CHORD, "Db7", 0, -1, 0 },
    { 47, 0, MAJ, 4, { 48, 51, 55, 56 }, { 0x4D, 0x00, 0x00, 0x00 }, CHORD, "Abmaj7", 0, -1, 0 },
    { 48, 0, MAJ, 4, { 50, 53, 56, 58 }, { 0x4E, 0x00, 0x00, 0x00 }, CHORD, "Bb7", 0, -1, 0 },
    { 49, 0, MAJ, 4, { 48, 50, 53, 56 }, { 0x21, 0x0A, 0x00, 0x00 }, CHORD, "Dm7b5", 0, -1, 0 },
    { 50, 2, DOR, 4, { 50, 53, 57, 59 }, { 0x45, 0x00, 0x00, 0x00 }, CHORD, "Bm7b5", 0, -1, 0 },
    { 51, 2, DOR, 4, { 50, 53, 55, 59 }, { 0x43, 0x00, 0x00, 0x00 }, CHORD, "G7", 0, -1, 0 },
    { 52, 9, HMIN, 4, { 48, 52, 56, 57 }, { 0x40, 0x00, 0x00, 0x00 }, CHORD, "Am(maj7)", 1, -1, 0 },
    { 53, 0, MAJ, 4, { 48, 52, 56, 57 }, { 0x05, 0x10, 0x00, 0x00 }, CHORD, "Am(maj7)", 1, -1, 0 },
    { 54, 0, MAJ, 4, { 48, 52, 56, 59 }, { 0x20, 0x13, 0x00, 0x00 }, CHORD, "Cmaj7#5", 1, -1, 0 },
    { 55, 0, MAJ, 4, { 48, 52, 56, 58 }, { 0x20, 0x0B, 0x00, 0x00 }, CHORD, "C7#5", 1, -1, 0 },
    /* Diminished sevenths */
    { 56, 9, HMIN, 4, { 50, 53, 56, 59 }, { 0x46, 0x00, 0x00, 0x00 }, CHORD, "G#dim7", 0, -1, 0 },
    { 57, 9, MIN, 4, { 50, 53, 56, 59 }, { 0x16, 0x20, 0x00, 0x00 }, CHORD, "G#dim7", 0, -1, 0 },
    { 58, 0, MAJ, 4, { 50, 53, 56, 59 }, { 0x06, 0x20, 0x00, 0x00 }, CHORD, "Bdim7", 0, -1, 0 },
    { 59, 0, MAJ, 4, { 48, 51, 54, 57 }, { 0x20, 0x22, 0x00, 0x00 }, CHORD, "Cdim7", 0, -1, 0 },
    /* Suspensions and fourths */
    { 60, 0, MAJ, 3, { 48, 50, 55 }, { 0x20, 0x04, 0x00, 0x00 }, CHORD, "Csus2", 1, -1, 0 },
    { 61, 0, MAJ, 3, { 43, 48, 50 }, { 0x24, 0x05, 0x00, 0x00 }, CHORD, "Gsus4", 1, -1, 0 },
    { 62, 0, MAJ, 3, { 38, 43, 48 }, { 0x24, 0x05, 0x00, 0x00 }, CHORD, "Gsus4", 1, -1, 0 },
    { 63, 0, MAJ, 3, { 48, 53, 55 }, { 0x20, 0x05, 0x00, 0x00 }, CHORD, "Csus4", 1, -1, 0 },
    { 64, 0, MAJ, 4, { 48, 50, 53, 55 }, { 0x24, 0x0D, 0x00, 0x00 }, CHORD, "G7sus4", 1, -1, 0 },
    { 65, 0, MAJ, 3, { 47, 52, 57 }, { 0x22, 0x05, 0x00, 0x00 }, CHORD, "Esus4", 1, -1, 0 },
    { 66, 0, MAJ, 4, { 38, 43, 48, 53 }, { 0x41, 0x00, 0x08, 0x00 }, CHORD, "Dm11", 2, -1, 0 },
    { 67, 0, MAJ, 4, { 40, 45, 50, 55 }, { 0x42, 0x00, 0x08, 0x00 }, CHORD, "Em11", 2, -1, 0 },
    /* Added notes and tensions */
    { 68, 0, MAJ, 4, { 48, 50, 52, 55 }, { 0x00, 0x00, 0x01, 0x00 }, CHORD, "Cadd9", 1, -1, 0 },
    { 69, 0, MAJ, 4, { 48, 53, 55, 57 }, { 0x03, 0x00, 0x01, 0x00 }, CHORD, "Fadd9", 1, -1, 0 },
    { 70, 0, MAJ, 4, { 48, 52, 57, 59 }, { 0x05, 0x00, 0x01, 0x00 }, CHORD, "Amadd9", 1, -1, 0 },
    { 71, 0, MAJ, 5, { 48, 50, 52, 55, 59 }, { 0x40, 0x00, 0x01, 0x00 }, CHORD, "Cmaj9", 1, -1, 0 },
    { 72, 0, MAJ, 5, { 50, 53, 55, 57, 59 }, { 0x44, 0x00, 0x01, 0x00 }, CHORD, "G9", 1, -1, 0 },
    { 73, 0, MAJ, 5, { 48, 50, 52, 55, 57 }, { 0x00, 0x18, 0x01, 0x00 }, CHORD, "C6/9", 1, -1, 0 },
    { 74, 0, MAJ, 5, { 48, 50, 53, 55, 57 }, { 0x41, 0x00, 0x08, 0x00 }, CHORD, "Dm11", 1, -1, 0 },
    { 75, 9, MIN, 5, { 50, 52, 53, 56, 59 }, { 0x44, 0x00, 0x02, 0x00 }, CHORD, "E7(b9)", 1, -1, 0 },
    { 76, 0, MAJ, 4, { 48, 51, 52, 58 }, { 0x00, 0x08, 0x04, 0x00 }, CHORD, "C7(#9)", 2, -1, 0 },
    { 77, 0, MAJ, 5, { 48, 50, 52, 57, 58 }, { 0x00, 0x08, 0x21, 0x00 }, CHORD, "C13", 3, -1, 0 },
    { 78, 0, MAJ, 5, { 48, 52, 54, 55, 59 }, { 0x40, 0x00, 0x10, 0x00 }, CHORD, "Cmaj7(#11)", 1, -1, 0 },
    { 79, 0, MAJ, 4, { 48, 52, 54, 58 }, { 0x00, 0x08, 0x90, 0x00 }, CHORD, "C7(#11)(no5)", 2, -1, 0 },
    { 80, 5, MIN, 5, { 48, 52, 55, 56, 58 }, { 0x44, 0x00, 0x40, 0x00 }, CHORD, "C7(b13)", 1, -1, 0 },
    { 81, 0, MAJ, 4, { 48, 52, 53, 55 }, { 0x00, 0x00, 0x08, 0x00 }, CHORD, "Cadd11", 3, -1, 0 },
    /* Open hands: the low note is meant */
    { 82, 0, MAJ, 3, { 40, 48, 55 }, { 0x00, 0x00, 0x00, 0x04 }, CHORD, "C/E", 3, -1, 0 },
    { 83, 0, MAJ, 3, { 31, 48, 52 }, { 0x00, 0x00, 0x00, 0x07 }, CHORD, "C/G", 3, -1, 0 },
    { 84, 0, MAJ, 4, { 31, 45, 48, 52 }, { 0x45, 0x00, 0x00, 0x0A }, CHORD, "Am7/G", 3, -1, 0 },
    { 85, 0, MAJ, 4, { 36, 50, 54, 57 }, { 0x21, 0x08, 0x00, 0x0A }, CHORD, "D7/C", 3, -1, 0 },
    { 86, 0, MAJ, 4, { 34, 48, 52, 55 }, { 0x00, 0x08, 0x00, 0x0A }, CHORD, "C7/Bb", 3, -1, 0 },
    { 87, 0, MAJ, 4, { 36, 52, 55, 57 }, { 0x00, 0x18, 0x00, 0x00 }, CHORD, "C6", 1, -1, 0 },
    { 88, 0, MAJ, 4, { 29, 44, 48, 50 }, { 0x23, 0x19, 0x00, 0x00 }, CHORD, "Fm6", 1, -1, 0 },
    { 89, 2, DOR, 4, { 38, 53, 57, 59 }, { 0x00, 0x18, 0x00, 0x00 }, CHORD, "Dm6", 1, -1, 0 },
    { 90, 0, MAJ, 3, { 36, 50, 55 }, { 0x20, 0x04, 0x00, 0x00 }, CHORD, "Csus2", 1, -1, 0 },
    { 91, 0, MAJ, 4, { 31, 41, 45, 48 }, { 0x24, 0x0D, 0x01, 0x00 }, CHORD, "G9sus4", 3, -1, 0 },
    { 92, 0, MAJ, 4, { 36, 46, 50, 53 }, { 0x20, 0x0D, 0x01, 0x00 }, CHORD, "C9sus4", 3, -1, 0 },
    { 93, 0, MAJ, 4, { 36, 43, 47, 50 }, { 0x20, 0x14, 0x00, 0x00 }, CHORD, "Cmaj7sus2", 3, -1, 0 },
    { 94, 0, MAJ, 4, { 36, 52, 57, 59 }, { 0x40, 0x00, 0x20, 0x00 }, CHORD, "Cmaj13", 2, -1, 0 },
    { 95, 0, MAJ, 4, { 42, 48, 52, 55 }, { 0x00, 0x00, 0x00, 0x06 }, CHORD, "C/F#", 4, -1, 0 },
    { 96, 0, MAJ, 4, { 35, 45, 48, 52 }, { 0x05, 0x00, 0x00, 0x02 }, CHORD, "Am/B", 4, -1, 0 },
    { 97, 0, MAJ, 5, { 35, 45, 48, 52, 59 }, { 0x05, 0x00, 0x01, 0x02 }, CHORD, "Amadd9/B", 4, -1, 0 },
    { 98, 0, MAJ, 4, { 41, 52, 56, 59 }, { 0x22, 0x00, 0x00, 0x01 }, CHORD, "E/F", 4, -1, 0 },
    { 99, 0, MAJ, 4, { 31, 41, 44, 48 }, { 0x23, 0x01, 0x00, 0x02 }, CHORD, "Fm/G", 4, -1, 0 },
    /* Shells and missing notes */
    { 100, 0, MAJ, 3, { 48, 52, 59 }, { 0x40, 0x00, 0x00, 0x00 }, CHORD, "Cmaj7", 1, 128, 0 },
    { 101, 0, MAJ, 3, { 48, 51, 58 }, { 0x20, 0x09, 0x00, 0x00 }, CHORD, "Cm7", 1, 128, 0 },
    { 102, 0, MAJ, 3, { 53, 55, 59 }, { 0x44, 0x00, 0x00, 0x00 }, CHORD, "G7", 1, 4, 0 },
    { 103, 0, MAJ, 3, { 48, 50, 53 }, { 0x41, 0x00, 0x00, 0x00 }, CHORD, "Dm7", 1, 512, 0 },
    { 104, 0, MAJ, 3, { 48, 55, 57 }, { 0x45, 0x00, 0x00, 0x00 }, CHORD, "Am7", 1, 16, 0 },
    { 105, 0, MAJ, 3, { 50, 57, 59 }, { 0x46, 0x00, 0x00, 0x00 }, CHORD, "Bm7b5", 1, 32, 0 },
    { 106, 0, MAJ, 3, { 53, 57, 59 }, { 0x46, 0x00, 0x00, 0x00 }, CHORD, "Bm7b5", 2, 4, 0 },
    { 107, 0, MAJ, 3, { 50, 53, 55 }, { 0x44, 0x00, 0x00, 0x00 }, CHORD, "G7", 2, 2048, 0 },
    { 108, 0, MAJ, 3, { 48, 55, 58 }, { 0x00, 0x08, 0x00, 0x00 }, CHORD, "C7", 2, 16, 0 },
    { 109, 0, MIN, 3, { 48, 55, 58 }, { 0x40, 0x00, 0x00, 0x00 }, CHORD, "Cm7", 2, 8, 0 },
    /* Without a root */
    { 110, 0, MAJ, 4, { 52, 53, 57, 59 }, { 0x44, 0x00, 0x21, 0x00 }, CHORD, "G13", 5, -1, 1 },
    { 111, 0, MAJ, 3, { 52, 53, 59 }, { 0x44, 0x00, 0x20, 0x00 }, CHORD, "G13", 6, -1, 1 },
    { 112, 7, MAJ, 3, { 48, 54, 59 }, { 0x44, 0x00, 0x20, 0x00 }, CHORD, "D13", 6, -1, 1 },
    { 113, 0, MIN, 4, { 51, 53, 58, 59 }, { 0x24, 0x0B, 0x04, 0x00 }, CHORD, "G7#5(#9)", 5, -1, 1 },
    { 114, 0, MAJ, 4, { 52, 53, 56, 59 }, { 0x44, 0x00, 0x22, 0x00 }, CHORD, "G13(b9)", 5, -1, 1 },
    { 115, 5, LYD, 4, { 52, 53, 57, 59 }, { 0x40, 0x00, 0x90, 0x00 }, CHORD, "Fmaj7(#11)(no5)", 5, -1, 0 },
    /* One pc (status ONE) */
    { 116, 0, MAJ, 1, { 48 }, { 0x00, 0x00, 0x00, 0x00 }, ONE, "C", -1, -1, 0 },
    { 117, 0, MAJ, 1, { 50 }, { 0x01, 0x00, 0x00, 0x00 }, ONE, "Dm", -1, -1, 0 },
    { 118, 0, MAJ, 1, { 59 }, { 0x06, 0x00, 0x00, 0x00 }, ONE, "Bdim", -1, -1, 0 },
    { 119, 0, MAJ, 2, { 40, 52 }, { 0x02, 0x00, 0x00, 0x00 }, ONE, "Em", -1, -1, 0 },
    { 120, 0, MAJ, 1, { 49 }, { 0x09, 0x00, 0x00, 0x00 }, ONE, "Db", -1, -1, 0 },
    { 121, 0, MAJ, 1, { 54 }, { 0x13, 0x00, 0x00, 0x00 }, ONE, "F#dim", -1, -1, 0 },
    { 122, 0, MAJ, 1, { 58 }, { 0x0E, 0x00, 0x00, 0x00 }, ONE, "Bb", -1, -1, 0 },
    { 123, 9, MIN, 1, { 52 }, { 0x04, 0x00, 0x00, 0x00 }, ONE, "Em", -1, -1, 0 },
    { 124, 9, MIN, 1, { 49 }, { 0x12, 0x00, 0x00, 0x00 }, ONE, "C#m", -1, -1, 0 },
    { 125, 9, MIN, 1, { 54 }, { 0x15, 0x00, 0x00, 0x00 }, ONE, "F#m", -1, -1, 0 },
    { 126, 9, MIN, 1, { 56 }, { 0x16, 0x00, 0x00, 0x00 }, ONE, "G#dim", -1, -1, 0 },
    { 127, 9, HMIN, 1, { 55 }, { 0x0E, 0x00, 0x00, 0x00 }, ONE, "G", -1, -1, 0 },
    /* Two pcs (status TWO) */
    { 128, 0, MAJ, 2, { 48, 55 }, { 0x20, 0x06, 0x00, 0x00 }, TWO, "C5", -1, -1, 0 },
    { 129, 0, MAJ, 3, { 36, 43, 48 }, { 0x20, 0x06, 0x00, 0x00 }, TWO, "C5", -1, -1, 0 },
    { 130, 0, MAJ, 2, { 48, 53 }, { 0x23, 0x06, 0x00, 0x00 }, TWO, "F5", -1, -1, 0 },
    { 131, 0, MAJ, 2, { 48, 52 }, { 0x00, 0x00, 0x00, 0x00 }, TWO, "C", -1, -1, 0 },
    { 132, 0, MAJ, 2, { 50, 53 }, { 0x01, 0x00, 0x00, 0x00 }, TWO, "Dm", -1, -1, 0 },
    { 133, 0, MAJ, 2, { 48, 57 }, { 0x05, 0x00, 0x00, 0x00 }, TWO, "Am", -1, -1, 0 },
    { 134, 0, MAJ, 2, { 48, 56 }, { 0x0D, 0x00, 0x80, 0x00 }, TWO, "Ab(no5)", -1, -1, 0 },
    { 135, 0, MAJ, 2, { 50, 59 }, { 0x06, 0x00, 0x00, 0x00 }, TWO, "Bdim", -1, -1, 0 },
    { 136, 0, MAJ, 2, { 53, 59 }, { 0x06, 0x00, 0x00, 0x00 }, TWO, "Bdim", -1, -1, 0 },
    { 137, 0, MAJ, 2, { 48, 58 }, { 0x00, 0x08, 0x00, 0x00 }, TWO, "C7", -1, -1, 0 },
    { 138, 0, MAJ, 2, { 48, 59 }, { 0x40, 0x00, 0x00, 0x00 }, TWO, "Cmaj7", -1, -1, 0 },
    /* Dropped notes and NONE */
    { 139, 0, MAJ, 5, { 48, 52, 55, 58, 59 }, { 0x40, 0x00, 0x00, 0x00 }, CHORD, "Cmaj7", 5, -1, 0 },
    { 140, 0, MAJ, 0, { 0 }, { 0x00, 0x00, 0x00, 0x00 }, NONE, "", -1, -1, 0 },
    { 141, 0, MAJ, 2, { 48, 50 }, { 0x00, 0x00, 0x00, 0x00 }, NONE, "", -1, -1, 0 },
    { 142, 0, MAJ, 3, { 48, 49, 50 }, { 0x00, 0x00, 0x00, 0x00 }, NONE, "", -1, -1, 0 },
    { 143, 0, MAJ, 3, { 48, 50, 52 }, { 0x00, 0x00, 0x00, 0x00 }, NONE, "", -1, -1, 0 },
    { 144, 0, MAJ, 7, { 48, 50, 52, 53, 55, 57, 59 }, { 0x00, 0x00, 0x00, 0x00 }, NONE, "", -1, -1, 0 },
    { 145, 0, MAJ, 3, { 48, 49, 54 }, { 0x00, 0x00, 0x00, 0x00 }, NONE, "", 6, -1, 0 },
};

_Static_assert(sizeof ROWS / sizeof *ROWS == 145, "a row is missing");

static sc_find_status find(int key, int mode, const uint8_t *notes, int count, sc_found_chord *f)
{
    return sc_chord_find((uint8_t)key, (uint8_t)mode, notes, count, 1, f);
}

static void name_of(const uint8_t h[4], int key, int mode, char out[SC_SYMBOL_MAX])
{
    sc_chord c;
    char second[SC_SYMBOL_MAX];
    memset(&c, 0, sizeof c);
    memcpy(c.h, h, 4);
    c.top_tone = -1;
    sc_chord_symbol(&c, (uint8_t)key, (uint8_t)mode, SC_SYMBOL_FULL, out, second);
}

static void test_table(void)
{
    for (size_t i = 0; i < sizeof ROWS / sizeof *ROWS; ++i) {
        const hand_row *r = &ROWS[i];
        sc_found_chord f;
        char symbol[SC_SYMBOL_MAX] = "";
        const int st = find(r->key, r->mode, r->notes, r->count, &f);
        if (st != NONE)
            name_of(f.h, r->key, r->mode, symbol);
        CHECK_MSG(st == r->status && f.status == r->status, "row %d: status %d", r->n, st);
        CHECK_MSG(!memcmp(f.h, r->h, 4), "row %d: %02X %02X %02X %02X", r->n, f.h[0], f.h[1], f.h[2],
                  f.h[3]);
        CHECK_MSG(!strcmp(symbol, r->symbol), "row %d: %s", r->n, symbol);
        CHECK_MSG(r->cost < 0 || f.cost == r->cost, "row %d: cost %d", r->n, f.cost);
        CHECK_MSG(r->filled < 0 || f.filled == r->filled, "row %d: filled %X", r->n, f.filled);
        CHECK_MSG(f.rootless == r->rootless, "row %d: rootless %d", r->n, f.rootless);
        CHECK_MSG(r->n == 139 ? f.dropped == 1u << 10 : f.dropped == 0, "row %d: dropped %X", r->n,
                  f.dropped);
    }
}

/* The sets that make different chords in a closed and in an open hand (C major). */
static void test_two_hands(void)
{
    static const struct { uint8_t notes[6]; int count; const char *symbol; } T[] = {
        { { 48, 52, 55, 57 }, 4, "Am7" },      { { 36, 52, 55, 57 }, 4, "C6" },
        { { 31, 48, 52, 57 }, 4, "Am7/G" },    { { 48, 50, 53, 56 }, 4, "Dm7b5" },
        { { 41, 48, 50, 56 }, 4, "Fm6" },      { { 48, 50, 52, 55, 57 }, 5, "C6/9" },
        { { 45, 48, 50, 52, 55 }, 5, "Am11" }, { { 48, 55, 57 }, 3, "Am7" },
        { { 36, 55, 57 }, 3, "C6" },           { { 53, 55, 57, 60 }, 4, "Fadd9" },
        { { 43, 53, 57, 60 }, 4, "G9sus4" },   { { 52, 53, 57, 59 }, 4, "G13" },
        { { 41, 52, 57, 59 }, 4, "G13" },      { { 52, 55, 60, 64 }, 4, "C" }, /* gap 3: closed */
        { { 48, 51, 54, 57 }, 4, "Cdim7" },    { { 36, 51, 54, 57 }, 4, "Cdim7" },
    };
    for (size_t i = 0; i < sizeof T / sizeof *T; ++i) {
        sc_found_chord f;
        char symbol[SC_SYMBOL_MAX];
        CHECK(find(0, MAJ, T[i].notes, T[i].count, &f) == CHORD);
        name_of(f.h, 0, MAJ, symbol);
        CHECK_MSG(!strcmp(symbol, T[i].symbol), "hand %d: %s, not %s", (int)i, symbol, T[i].symbol);
    }
}

static void test_arguments(void)
{
    static const uint8_t one[] = { 50, 50 }, octave[] = { 38, 50 }, two[] = { 50, 53 };
    static const uint8_t three[] = { 57, 50, 53 }, doubled[] = { 38, 50, 53 };
    static const uint8_t high[] = { 200, 50, 128, 53, 255, 57 };
    sc_found_chord f, g;
    for (int min_keys = 0; min_keys <= 1; ++min_keys)
        CHECK(sc_chord_find(0, MAJ, one, 2, min_keys, &f) == ONE && f.h[0] == 1);
    CHECK(sc_chord_find(0, MAJ, one, 2, 2, &f) == NONE); /* the same key twice is one key */
    CHECK(sc_chord_find(0, MAJ, octave, 2, 2, &f) == ONE);
    CHECK(sc_chord_find(0, MAJ, one, 1, 3, &f) == NONE && f.status == NONE);
    CHECK(sc_chord_find(0, MAJ, two, 2, 3, &f) == NONE);
    CHECK(sc_chord_find(0, MAJ, three, 3, 3, &f) == CHORD && f.h[0] == 1 && f.root_pc == 2);
    CHECK(sc_chord_find(0, MAJ, doubled, 3, 3, &f) == TWO && f.h[0] == 1); /* three keys, two notes */
    CHECK(sc_chord_find(0, MAJ, NULL, 0, 1, &f) == NONE);
    CHECK(sc_chord_find(0, MAJ, high, 6, 1, &f) == CHORD); /* what is no MIDI note is not there */
    CHECK(sc_chord_find(0, MAJ, three, 3, 1, &g) == CHORD && !memcmp(&f, &g, sizeof f));
    CHECK(sc_chord_find(12, SC_MODE_COUNT, three, 3, 1, &g) == CHORD && !memcmp(&f, &g, sizeof f));
}

/* Every root, in every key and mode, from one key and from a whole chord of each kind. */
static void test_every_root(void)
{
    static const uint8_t TRIAD[4][3] = { { 0, 4, 7 }, { 0, 3, 7 }, { 0, 3, 6 }, { 0, 4, 8 } };
    for (int mode = 0; mode < SC_MODE_COUNT; ++mode)
        for (int key = 0; key < 12; ++key)
            for (int root = 0; root < 12; ++root) {
                uint8_t n[3] = { (uint8_t)(48 + root), 0, 0 };
                sc_found_chord f;
                sc_resolved r;
                CHECK(find(key, mode, n, 1, &f) == ONE);
                sc__chord_resolve((uint8_t)key, (uint8_t)mode, f.h, &r);
                CHECK(r.root_pc == root && f.root_pc == root && !r.invalid && !f.dropped);
                for (int t = 0; t < 4; ++t) {
                    for (int i = 0; i < 3; ++i)
                        n[i] = (uint8_t)(48 + root + TRIAD[t][i]);
                    CHECK(find(key, mode, n, 3, &f) == CHORD && f.root_pc == root);
                    sc__chord_resolve((uint8_t)key, (uint8_t)mode, f.h, &r);
                    CHECK(r.root_pc == root && r.triad == t && !r.seventh && !r.tensions);
                    CHECK(!f.filled && !f.dropped);
                }
            }
}

/* A chord outside the key is named as the mode it is borrowed from has it: like its root alone, and
 * with the bytes of the borrow action. */
static void test_borrowed_names(void)
{
    static const struct { uint8_t notes[3]; int count; const char *symbol; } A_MINOR[] = {
        { { 49 }, 1, "C#m" }, { { 49, 52, 56 }, 3, "C#m" },
        { { 54 }, 1, "F#m" }, { { 49, 54, 57 }, 3, "F#m" },
    };
    for (size_t i = 0; i < sizeof A_MINOR / sizeof *A_MINOR; ++i) {
        sc_found_chord f;
        char symbol[SC_SYMBOL_MAX];
        find(9, MIN, A_MINOR[i].notes, A_MINOR[i].count, &f);
        name_of(f.h, 9, MIN, symbol);
        CHECK_MSG(!strcmp(symbol, A_MINOR[i].symbol), "%s, not %s", symbol, A_MINOR[i].symbol);
    }
    /* and where no mode has the chord, by the simpler triad: no Gbm in C major */
    static const struct { int root, triad; const char *symbol; } C_MAJOR[] = {
        { 1, SC_TRIAD_MIN, "C#m" },   { 3, SC_TRIAD_MIN, "Ebm" },   { 6, SC_TRIAD_MIN, "F#m" },
        { 8, SC_TRIAD_MIN, "G#m" },   { 10, SC_TRIAD_MIN, "Bbm" },  { 1, SC_TRIAD_MAJ, "Db" },
        { 3, SC_TRIAD_MAJ, "Eb" },    { 6, SC_TRIAD_MAJ, "Gb" },    { 8, SC_TRIAD_MAJ, "Ab" },
        { 10, SC_TRIAD_MAJ, "Bb" },   { 1, SC_TRIAD_DIM, "C#dim" }, { 3, SC_TRIAD_DIM, "D#dim" },
        { 6, SC_TRIAD_DIM, "F#dim" }, { 8, SC_TRIAD_DIM, "G#dim" }, { 10, SC_TRIAD_DIM, "A#dim" },
    };
    for (size_t i = 0; i < sizeof C_MAJOR / sizeof *C_MAJOR; ++i) {
        const int n = 36 + C_MAJOR[i].root, t = C_MAJOR[i].triad;
        const uint8_t notes[3] = { (uint8_t)n, (uint8_t)(n + sc__triad_third[t]),
                                   (uint8_t)(n + sc__triad_fifth[t]) };
        sc_found_chord f;
        char symbol[SC_SYMBOL_MAX];
        find(0, MAJ, notes, 3, &f);
        name_of(f.h, 0, MAJ, symbol);
        CHECK_MSG(!strcmp(symbol, C_MAJOR[i].symbol), "%s, not %s", symbol, C_MAJOR[i].symbol);
    }
    int moved = 0;
    for (int mode = 0; mode < SC_MODE_COUNT; ++mode)
        for (int key = 0; key < 12; ++key) {
            for (int root = 0; root < 12; ++root) {
                sc_found_chord one, whole;
                sc_resolved r;
                uint8_t n[3] = { (uint8_t)(36 + root), 0, 0 };
                find(key, mode, n, 1, &one);
                sc__chord_resolve((uint8_t)key, (uint8_t)mode, one.h, &r);
                n[1] = (uint8_t)(n[0] + sc__triad_third[r.triad]);
                n[2] = (uint8_t)(n[0] + sc__triad_fifth[r.triad]);
                find(key, mode, n, 3, &whole);
                CHECK_MSG(!memcmp(one.h, whole.h, 4), "key %d mode %d root %d: %02X %02X, whole %02X %02X",
                          key, mode, root, one.h[0], one.h[1], whole.h[0], whole.h[1]);
            }
            for (int d = 0; d < 7; ++d) {
                uint8_t h[4] = { (uint8_t)d, 0, 0, 0 };
                sc_found_chord f;
                sc_resolved r;
                if (!sc_slot_borrow(h, (uint8_t)mode) || !sc_slot_accidental(h))
                    continue;
                sc__chord_resolve((uint8_t)key, (uint8_t)mode, h, &r);
                const int root = 36 + r.root_pc;
                const uint8_t n[3] = { (uint8_t)root, (uint8_t)(root + sc__triad_third[r.triad]),
                                       (uint8_t)(root + sc__triad_fifth[r.triad]) };
                find(key, mode, n, 3, &f);
                CHECK_MSG(!memcmp(f.h, h, 4), "key %d mode %d degree %d: %02X %02X, borrowed %02X %02X",
                          key, mode, d + 1, f.h[0], f.h[1], h[0], h[1]);
                ++moved;
            }
        }
    CHECK(moved > 0);
    printf("%d borrowed chords with a root outside the key\n", moved);
}

/* ---- Every set of notes ------------------------------------------------------------------------- */

#define SPAN     24               /* two octaves */
#define LOWEST   24
#define MAX_SETS 12950            /* of one to four notes out of SPAN */

typedef struct note_set {
    uint8_t n[5];
    uint8_t count;
} note_set;

static note_set g_sets[MAX_SETS];
static sc_found_chord g_in_c[MAX_SETS]; /* the answers in the key of C */
static long g_status[4], g_rootless, g_slash, g_slots, g_respelled;

static void make_sets(void)
{
    int n = 0;
    for (int a = 0; a < SPAN; ++a)
        for (int b = a; b < SPAN; ++b)
            for (int c = b; c < SPAN; ++c)
                for (int d = c; d < SPAN; ++d) {
                    if ((b == a && c > b) || (c == b && d > c))
                        continue; /* each set once: a note repeats only up to the end */
                    note_set *s = &g_sets[n++];
                    const int v[4] = { a, b, c, d };
                    s->count = 0;
                    for (int i = 0; i < 4; ++i)
                        if (i == 0 || v[i] != v[i - 1])
                            s->n[s->count++] = (uint8_t)(LOWEST + v[i]);
                }
    CHECK(n == MAX_SETS);
}

/* What the test itself knows of a hand; `notes` ascending. */
typedef struct look {
    unsigned pcs;
    int      pc_count;
    bool     open;
    int      low;
} look;

static look look_at(const uint8_t *notes, int count)
{
    look l = { 0, 0, false, notes[0] };
    for (int i = 0; i < count; ++i) {
        l.pc_count += !(l.pcs >> (notes[i] % 12) & 1u);
        l.pcs |= 1u << (notes[i] % 12);
    }
    l.open = l.pc_count >= 3 && notes[count - 1] - notes[0] >= 12 && notes[1] - notes[0] >= 5;
    return l;
}

/* Reads the slot back and holds it against the notes. Returns false for "none". */
static bool check_answer(int key, int mode, const uint8_t *notes, int count, const sc_found_chord *f)
{
    const look l = look_at(notes, count);
    if (f->status == NONE) {
        static const uint8_t zero[4] = { 0 };
        const int width = notes[count - 1] - notes[0];
        int second = 0;
        for (int i = 1; i < count; ++i)
            second |= (notes[i] - notes[0]) % 12 == 1 || (notes[i] - notes[0]) % 12 == 2;
        CHECK(!memcmp(f->h, zero, 4) && !f->rootless && !f->filled && !f->dropped);
        CHECK((l.pc_count == 2 && second) || (l.pc_count > 2 && width <= 4) || l.pc_count > 6 ||
              f->cost > 5);
        return false;
    }
    sc_slot s;
    sc_resolved r;
    sc_slot_unpack(f->h, &s);
    sc__chord_resolve((uint8_t)key, (uint8_t)mode, f->h, &r);
    unsigned stated = 1u << r.root_pc;
    if (r.triad != SC_TRIAD_POWER)
        stated |= 1u << ((r.root_pc + sc__triad_third[r.triad]) % 12);
    if (!(r.tensions & SC_TEN_OMIT5))
        stated |= 1u << ((r.root_pc + sc__triad_fifth[r.triad]) % 12);
    if (r.seventh)
        stated |= 1u << ((r.root_pc + sc__seventh_iv[r.seventh]) % 12);
    for (int b = 0; b < 7; ++b)
        if (r.tensions >> b & 1)
            stated |= 1u << ((r.root_pc + sc__tension_iv[b]) % 12);
    const unsigned bass = 1u << ((r.root_pc + r.bass_iv) % 12);

    CHECK(sc_slot_valid(f->h) && !r.invalid && r.root_pc == f->root_pc);
    CHECK(f->filled == (stated & ~l.pcs));
    CHECK(f->dropped == (l.pcs & ~stated & ~bass)); /* no held note goes missing unsaid */
    CHECK(f->rootless == !(l.pcs >> r.root_pc & 1u));
    CHECK(f->status == (l.pc_count > 2 ? CHORD : l.pc_count));
    CHECK(f->cost <= 5 || f->rootless);
    if (l.open && !f->rootless)
        CHECK((r.root_pc + r.bass_iv) % 12 == l.low % 12);
    else
        CHECK(r.bass_iv == 0);
    /* A perfect fifth nobody holds is in the key. */
    if (l.pc_count > 1 && r.triad != SC_TRIAD_POWER && sc__triad_fifth[r.triad] == 7 &&
        (f->filled >> ((r.root_pc + 7) % 12) & 1u)) {
        bool in_key = false;
        for (int d = 0; d < 7; ++d)
            in_key |= (key + sc__scale[mode][d]) % 12 == (r.root_pc + 7) % 12;
        CHECK(in_key);
    }
    if (f->dropped) /* only one of two sevenths */
        CHECK(f->dropped == 1u << ((r.root_pc + (r.seventh == SC_SEV_B7 ? 11 : 10)) % 12));
    return true;
}

static void frame_of(int key, int mode, const uint8_t h[4], sc_harmony_frame *f)
{
    static sc_song song;
    memset(&song.chords[0], 0, sizeof song.chords[0]);
    memcpy(song.chords[0].h, h, 4);
    song.chords[0].top_tone = -1;
    song.chords[0].length_16ths = 16;
    song.chord_count = 1;
    song.key_root = (uint8_t)key;
    song.key_mode = (uint8_t)mode;
    sc_song_compile(&song);
    *f = song.frames[0];
}

/* Compiles a slot the first time it comes up in this key. */
#define SEEN 32768 /* far more than one key ever has */
static uint32_t g_seen[SEEN];
static void check_frame(int key, int mode, const sc_found_chord *c)
{
    const uint32_t id = 0x80000000u | (uint32_t)c->h[0] << 20 | (uint32_t)c->h[1] << 12 |
                        (uint32_t)c->h[2] << 4 | c->h[3];
    uint32_t at = id * 2654435761u >> 17;
    while (g_seen[at] && g_seen[at] != id)
        at = (at + 1) % SEEN;
    if (g_seen[at])
        return;
    g_seen[at] = id;
    sc_harmony_frame f;
    frame_of(key, mode, c->h, &f);
    CHECK(!(f.flags & SC_HF_INVALID) && f.root_pc == c->root_pc);
    CHECK(f.tone_count >= 1 && f.tone_count <= SC_MAX_CHORD_NOTES);
    CHECK(f.bass_iv == sc_slot_bass_iv(c->h));
    ++g_slots;
}

/* The notes and the key moved together: the same slot. Only the spelling of a root outside the key
 * may change from flat to sharp, and then the frame still has the same shape. */
static void check_moved(int key, int mode, const sc_found_chord *f, const sc_found_chord *in_c)
{
    CHECK(f->status == in_c->status && f->cost == in_c->cost && f->rootless == in_c->rootless);
    if (f->status == NONE || !memcmp(f->h, in_c->h, 4))
        return;
    sc_harmony_frame a, b;
    CHECK(sc_slot_accidental(f->h) && sc_slot_accidental(in_c->h));
    frame_of(key, mode, f->h, &a);
    frame_of(0, mode, in_c->h, &b);
    CHECK(a.root_pc == (b.root_pc + key) % 12);
    a.root_pc = b.root_pc;
    a.bass_pc = b.bass_pc;
    CHECK(!memcmp(&a, &b, sizeof a));
    ++g_respelled;
}

/* A note doubled an octave up changes nothing, unless it makes the lowest note stand apart (or stop
 * being the only one of its name in an open hand), or widens three close notes that were a cluster. */
static void check_doubled(int mode, const note_set *s, const sc_found_chord *f)
{
    const look l = look_at(s->n, s->count);
    for (int i = 0; i < s->count; ++i) {
        note_set d = *s;
        const uint8_t up = (uint8_t)(s->n[i] + 12);
        int at = d.count;
        bool held = false;
        for (int k = 0; k < s->count; ++k)
            held |= s->n[k] == up;
        if (held)
            continue;
        for (; d.n[at - 1] > up; --at)
            d.n[at] = d.n[at - 1];
        d.n[at] = up;
        d.count++;
        if (look_at(d.n, d.count).open != l.open || (l.open && i == 0) ||
            (l.pc_count > 2 && s->n[s->count - 1] - s->n[0] <= 4))
            continue;
        sc_found_chord g;
        find(0, mode, d.n, d.count, &g);
        CHECK(!memcmp(f, &g, sizeof g));
        const uint8_t back[5] = { d.n[d.count - 1], d.n[0], d.count > 2 ? d.n[1] : d.n[0],
                                  d.count > 3 ? d.n[2] : d.n[0], d.count > 4 ? d.n[3] : d.n[0] };
        find(0, mode, back, 5, &g); /* and so does the order, or a note given twice */
        CHECK(!memcmp(f, &g, sizeof g));
    }
}

static void test_every_small_set(void)
{
    make_sets();
    for (int mode = 0; mode < SC_MODE_COUNT; ++mode)
        for (int key = 0; key < 12; ++key) {
            memset(g_seen, 0, sizeof g_seen);
            for (int i = 0; i < MAX_SETS; ++i) {
                note_set s = g_sets[i];
                sc_found_chord f;
                for (int k = 0; k < s.count; ++k)
                    s.n[k] = (uint8_t)(s.n[k] + key);
                find(key, mode, s.n, s.count, &f);
                g_status[f.status]++;
                g_rootless += f.rootless;
                g_slash += sc_slot_bass_iv(f.h) != 0;
                if (check_answer(key, mode, s.n, s.count, &f))
                    check_frame(key, mode, &f);
                if (key == 0) {
                    g_in_c[i] = f;
                    check_doubled(mode, &s, &f);
                } else {
                    check_moved(key, mode, &f, &g_in_c[i]);
                }
            }
        }
    printf("one to four notes in two octaves, all keys and modes: %ld none, %ld one, %ld two, "
           "%ld chords (%ld without their root, %ld with a bass)\n"
           "%ld slots compiled, %ld spelled otherwise than in C\n",
           g_status[NONE], g_status[ONE], g_status[TWO], g_status[CHORD], g_rootless, g_slash,
           g_slots, g_respelled);
}

/* Every set of pitch classes there is, each of them lowest, closed and with the lowest an octave down. */
static void test_every_pitch_set(void)
{
    long status[4] = { 0 };
    for (int mode = 0; mode < SC_MODE_COUNT; ++mode) {
        memset(g_seen, 0, sizeof g_seen);
        for (int x = 0; x < 12 * 2048 * 2; ++x) {
            uint8_t n[12];
            int count = 1;
            n[0] = (uint8_t)(48 + x / 4096 - (x & 1) * 12);
            for (int i = 0; i < 11; ++i)
                if (x >> (i + 1) & 1)
                    n[count++] = (uint8_t)(49 + x / 4096 + i);
            sc_found_chord f;
            status[find(0, mode, n, count, &f)]++;
            if (check_answer(0, mode, n, count, &f))
                check_frame(0, mode, &f);
        }
    }
    printf("every set of pitch classes, two hands, all modes: %ld none, %ld one, %ld two, %ld chords\n",
           status[NONE], status[ONE], status[TWO], status[CHORD]);
}

int main(void)
{
    test_table();
    test_two_hands();
    test_arguments();
    test_every_root();
    test_borrowed_names();
    test_every_small_set();
    test_every_pitch_set();
    return test_finish("test_chord_find");
}
