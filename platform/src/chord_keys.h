/* What a press means while chords are written: a tap or a held colour, a button that came a
 * moment too early, and the two modifiers. No SDL, unit tested.
 *
 * Buttons may be read only once in 16 ms, so every window is a whole number of polls and the
 * clock here is a count of them. The rules are docs/design/chord-input.md, section 3:
 *  - a face button acts at once; what is held with it (a direction, L2 or Select) colours it;
 *  - a direction alone acts when it is let go, and only if that was soon;
 *  - a direction that lands with the face button or just after it still colours that chord;
 *  - with L2 a direction acts at once, with Select it does nothing;
 *  - L2 and Select alone are taps if they were short.
 * In the detail view the D-pad only points, so there it acts at once, and South and West are held
 * to change what it points at. */
#ifndef SC_CHORD_KEYS_H
#define SC_CHORD_KEYS_H

#include "app.h"

#define CHORD_POLL_US    16000u
#define CHORD_TAP_POLLS  16 /* shorter than this is a tap: 250 ms */
#define CHORD_LATE_POLLS 3  /* a direction this late still belongs to the face button: 48 ms */

typedef struct chord_keys {
    uint32_t held, used;        /* used: pressed with something else, so no tap */
    uint32_t down[BTN_COUNT];   /* poll each went down in */
    int      face, dir;         /* the face button that may still be coloured; the last direction */
    uint32_t face_poll;
} chord_keys;

/* A press as the binding table knows it (bindings.h). */
typedef struct chord_press {
    uint8_t key;        /* button, perhaps with KEY_TAP */
    int8_t  hold;       /* button held with it, -1 = none */
    uint8_t late;       /* 1: `hold` came after `key`, which has acted already */
} chord_press;

void chord_keys_init(chord_keys *k);
/* One of the D-pad, the faces, L2, R2 and Select went down or up. Returns 1 and what it means, or 0. */
int  chord_keys_feed(chord_keys *k, int detail, int button, int down, uint32_t poll, chord_press *out);
/* Some other button went down: what is held is no tap any more. */
void chord_keys_other(chord_keys *k);
/* For the screen: the direction held, or -1, and whether letting go of it still moves. */
int  chord_keys_direction(const chord_keys *k);
int  chord_keys_moves(const chord_keys *k, uint32_t poll);
/* L2 or Select while it is held, else -1. */
int  chord_keys_modifier(const chord_keys *k);

#endif /* SC_CHORD_KEYS_H */
