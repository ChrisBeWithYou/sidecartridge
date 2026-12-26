/* What makes a progression its style's, in a sentence: "The major IV over a minor home chord is the
 * whole tune." Apart from the engine's table, so that only a program that shows them carries them.
 * The table is generated, see tools/bandgen/README.md. */
#ifndef STYLE_PROG_NOTES_H
#define STYLE_PROG_NOTES_H

#include <stdint.h>

/* By the number of a style's progression (sc_style_prog_at). ASCII, one line of at most 160
 * characters; NULL for any other number. */
const char *style_prog_note(int prog);

/* A hash of the ids it was made for, in their order: for the test that both tables belong together. */
uint32_t style_prog_notes_hash(void);

#endif
