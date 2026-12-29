/* What the keys of the MIDI keyboards mean. No SDL, unit tested.
 *
 * From middle C up they are the melody: the note pressed, at once. Below it they are chord keys, which
 * are silent: here they are only collected, and midi_keys_chord() says when the hand has settled and
 * which keys make the chord (chord_hand.h asks it). All keyboards are one big one, but each lets go of its own keys only. */
#ifndef SC_MIDI_KEYS_H
#define SC_MIDI_KEYS_H

#include "midi_event.h"

#define MIDI_SPLIT      60     /* the lowest melody key */
#define MIDI_KEYBOARDS  8      /* that hold keys at the same time; one more is not heard */
#define MIDI_MELODY     6      /* melody notes at once; one more ends the oldest */
#define MIDI_WAIT_US    25000u /* no new chord key for so long: the hand has settled */
#define MIDI_WAIT1_US   50000u /* the same while there is only one: more may be on their way */

typedef struct midi_voice {
    uint8_t  on, kept;       /* kept: the key is up, the pedal holds the note */
    uint16_t keyboard;
    uint8_t  key, seat, pitch;
    uint32_t order;
} midi_voice;

typedef struct midi_hand { /* one keyboard */
    uint16_t keyboard;       /* 0 = free */
    uint8_t  pedal;
    uint64_t down;           /* chord keys, a bit each */
    uint64_t struck;         /* those struck since the wait began, let go or not */
    uint64_t kept;           /* let go while the pedal was down */
} midi_hand;

typedef struct midi_keys {
    midi_voice voice[MIDI_MELODY];
    midi_hand  hand[MIDI_KEYBOARDS];
    uint32_t   order;
    uint64_t   first_us;     /* when the first key of the wait was struck: that is when the chord was played */
    uint64_t   newest_us;    /* and the last */
    uint8_t    waiting;      /* for the hand to settle */
    uint8_t    alive;        /* a chord was reported and is not over */
} midi_keys;

/* A melody note to start or to end. */
typedef struct midi_note { uint8_t on, seat, pitch; uint16_t velocity; } midi_note;
#define MIDI_NOTES_MAX (MIDI_MELODY + 1)

/* Takes an event and says what the melody does: up to MIDI_NOTES_MAX notes, in order. A new note goes to
 * `seat`, `octave` octaves up; it ends where it began. Call midi_keys_chord() with the event's
 * time before it, so that a key let go after the wait does not count as one let go during it. */
int midi_keys_event(midi_keys *k, const midi_event *e, uint8_t seat, int octave,
                    midi_note out[MIDI_NOTES_MAX]);

/* Whether a melody key holds this note, for the buttons that play the same instrument. */
int midi_keys_sounds(const midi_keys *k, uint8_t seat, uint8_t pitch);

/* The chord, as of now:
 *   MIDI_CHORD_READ  the hand has settled. *keys: a bit for every key held and for every one struck during
 *                    the wait, so a short stab is whole. Said once each time. Only a new key leads to
 *                    this, so lifting a finger never changes a chord.
 *   MIDI_CHORD_OVER  nothing holds the chord any more, neither a key nor the pedal. Said once. */
typedef enum { MIDI_CHORD_SAME = 0, MIDI_CHORD_READ, MIDI_CHORD_OVER } midi_chord_news;
midi_chord_news midi_keys_chord(midi_keys *k, uint64_t now_us, uint64_t *keys);

/* While keys are arriving (midi_keys.waiting): what READ would say if the wait were over, and when it will
 * be if no other key comes. */
uint64_t midi_keys_peek(const midi_keys *k);
uint64_t midi_keys_settles(const midi_keys *k);
/* The chord keys that are down now. */
uint64_t midi_keys_down(const midi_keys *k);

#endif /* SC_MIDI_KEYS_H */
