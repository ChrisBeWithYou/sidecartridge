/* The melody layer: which note each of eight buttons plays while R1 is held. No SDL, no
 * drawing, unit tested.
 *
 * The four face buttons are the chord being heard, from its root up: root, third, fifth, and
 * the seventh or whatever chord tone comes next. The four directions are the scale notes
 * around them, lowest first, and never a note the chord wants avoided: its place goes to the
 * next scale note that fits, or to a chord tone an octave up when none does. Every note is found from the compiled harmony frame, so the
 * buttons keep their meaning while the chords change. */
#ifndef SC_MELODY_H
#define SC_MELODY_H

#include "app.h"
#include "sc/sc.h"

/* The slots as they lie on the screen: the left thumb's, then the right thumb's, each rising
 * from left to right. */
enum { MELODY_STEPS = 4, MELODY_SLOTS = 8 }; /* slots 0..3 directions, 4..7 faces */

typedef struct melody_map {
    uint8_t pitch[MELODY_SLOTS];
} melody_map;

/* Down, Left, Up, Right, South, West, North, East. */
int  melody_button(int slot);
int  melody_slot(int button); /* -1 for any other button */

/* octave: -1, 0 or 1, clamped. */
void melody_map_make(const sc_harmony_frame *f, int octave, melody_map *out);
/* A note's name, spelled as a step of the chord's own scale: over an F minor chord the third is
 * Ab, not G#. symbol: the chord's name, for how its root is written. */
void melody_note_name(const sc_harmony_frame *f, const char *symbol, int pitch, char out[4]);

/* The notes being held, one per button. A new one starts beside those still held, and each
 * ends with its own button. */
typedef struct melody_hold {
    uint8_t on[MELODY_SLOTS], seat[MELODY_SLOTS], pitch[MELODY_SLOTS];
} melody_hold;

typedef struct melody_note { uint8_t seat, pitch; } melody_note;

/* Returns 1 and the note to end first when the slot was still sounding. */
int  melody_press(melody_hold *h, int slot, uint8_t seat, uint8_t pitch, melody_note *end);
/* Returns 1 and the note to end. 0 when nothing sounds on the slot, or when another held button
 * plays the same note, which then goes on. */
int  melody_release(melody_hold *h, int slot, melody_note *end);

#endif /* SC_MELODY_H */
