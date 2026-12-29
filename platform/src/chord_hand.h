/* The chord a hand holds on the low keys: which keys to ask the recogniser about, and when. No SDL, unit
 * tested; time is passed in.
 *
 *  - Only a new key can change the chord. Fingers that lift never rename it.
 *  - The hand gets a moment to settle (midi_keys.h) before it is read.
 *  - One or two keys never replace a whole chord while a key of that chord is still down.
 *  - A chord that cannot be read changes nothing.
 *  - A beat the hand is late for waits for it as long as the engine would still count the chord for it.
 *    Then what is there is read at once: a whole chord goes out, one or two keys do not, and what they
 *    become is for the next beat. */
#ifndef SC_CHORD_HAND_H
#define SC_CHORD_HAND_H

#include "midi_keys.h"
#include "sc/sc.h"

/* How long after the end of the late window a chord may still be read for its beat. The engine takes one
 * up to 60 ms after it (ON_THE_WAY_MS in sc_hold.c), less the way there. */
#define HAND_GRACE_US 40000

/* The beats of the band, on the clock of the keys. */
typedef struct hand_beat {
    int    playing;
    double at_us, long_us;   /* any one of them, and how far apart they are */
} hand_beat;

typedef enum {
    HAND_SAME = 0,
    HAND_HOLD,    /* chord_hand.now is what the band should play; *pressed_us: since when, 0 = as from now */
    HAND_LOST,    /* the keys make no chord: nothing changes */
    HAND_RELEASE
} hand_news;

typedef struct chord_hand {
    sc_held_chord now;
    uint8_t  held;       /* `now` was sent and not let go */
    uint8_t  status;     /* sc_find_status of it */
    uint8_t  lost;       /* what is down now could not be read */
    uint8_t  closed;     /* the window of the beat these keys are for is over ... */
    uint8_t  missed;     /* ... and there was no whole chord yet */
    uint64_t keys;       /* of the chord, a bit each */
    uint64_t wait_from;  /* the wait `closed` and `missed` belong to */
} chord_hand;

/* What there is to do at this time. Call it before and after every key and whenever chord_hand_due() says,
 * again until it returns HAND_SAME. */
hand_news chord_hand_step(chord_hand *h, midi_keys *k, uint8_t key_root, uint8_t key_mode, const hand_beat *b,
                          uint64_t now_us, uint64_t *pressed_us);
/* When to call it next if no key moves. 0: not at all. */
uint64_t  chord_hand_due(const chord_hand *h, const midi_keys *k, const hand_beat *b);

#endif /* SC_CHORD_HAND_H */
