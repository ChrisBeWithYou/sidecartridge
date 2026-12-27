/* Press grammar: one place that decides what a button press means before any screen sees
 * it. No SDL, unit tested.
 *
 * L1 and R1 do two things each, told apart without ever making the player wait:
 *  - Held, a shoulder is a layer. A second button belongs to it from the moment that button
 *    goes down; there is no hold timer.
 *  - Tapped, it fires on release, and only if no other button went down while it was held
 *    and the press was shorter than the tap window.
 *  - A long press with nothing else does nothing, so changing your mind costs nothing.
 * Two shoulders held together: neither is a tap any more, and the one that went down first
 * keeps the layer. The other is only a button inside it (R1 then L1 is the melody an octave up,
 * never a mute). When the first is let go:
 *  - L1 first: R1 takes over, so sliding from the mutes into the melody works;
 *  - R1 first: L1 is spent, and buttons do nothing until it is up too. It was held as an
 *    octave, and the next press must not turn into a mute or a tempo change.
 * A shoulder pressed while Select is held is part of a Select combination, never a tap, and is
 * spent in the same way.
 *
 * L2 is no layer, but it too has a tap and a hold: let go before PRESS_LONG_US it is a tap, and
 * held that long, with nothing else pressed meanwhile, a long press. It is always one of the two,
 * so a slow tap is not lost. Where a screen has no use for them, the press itself still counts.
 *
 * A button keeps the meaning it had when it went down: its release carries the same layer,
 * whichever is let go first. */
#ifndef SC_PRESS_H
#define SC_PRESS_H

#include "app.h"

#define PRESS_NO_LAYER   0xFF
#define PRESS_SPENT      0xFE /* inside the hold of a shoulder that means nothing any more */
#define PRESS_TAP_MS     250 /* default tap window */
#define PRESS_TAP_MIN_MS 80
#define PRESS_TAP_MAX_MS 600

/* A held direction repeats where a screen asks for it. */
#define PRESS_REPEAT_FIRST_US 420000u
#define PRESS_REPEAT_NEXT_US  150000u

/* A held button that runs through numbers one by one, faster the longer it is held: from RUN_SLOW steps a
 * second to RUN_FAST, which it has reached after RUN_FULL. */
#define PRESS_RUN_FIRST_US 400000u
#define PRESS_RUN_FULL_US  1500000u
#define PRESS_RUN_SLOW     8.0
#define PRESS_RUN_FAST     30.0
#define PRESS_RUN_STALL_US 100000u /* a frame that took longer counts as this much */

/* A button held this long with nothing else pressed is a long press (Select: help; L2: chip). */
#define PRESS_LONG_US         500000u

typedef enum { PRESS_DOWN = 0, PRESS_UP, PRESS_TAP } press_kind;

typedef struct press {
    uint8_t kind;    /* press_kind */
    uint8_t button;  /* app_button */
    uint8_t layer;   /* BTN_L1 or BTN_R1 when it was pressed inside that hold, or one of the
                        two above */
} press;

typedef struct press_state {
    uint64_t tap_us;
    uint64_t t_down[BTN_COUNT];
    uint32_t held;
    uint32_t clean;             /* shoulders, L2 included, that may still be a tap */
    uint8_t  layer[BTN_COUNT];  /* of each held button */
    uint8_t  first;             /* the shoulder that owns the layer, or PRESS_NO_LAYER, PRESS_SPENT */
    uint64_t t_repeat;
    uint8_t  repeat_button;
    uint64_t t_run;             /* press_run(): asked last, */
    uint64_t run_us;            /* how long it has been held by then, */
    int      run_steps;         /* and the steps it has made */
    uint8_t  alone;             /* held button that went down alone and still is */
} press_state;

void press_init(press_state *s, int tap_ms);
/* Feeds one change of a button. Returns how many presses it means (0 to 2); a tap comes
 * after the release it belongs to. */
int  press_feed(press_state *s, int button, int down, uint64_t t_us, press out[2]);
/* True once a held shoulder cannot be a tap any more: something was pressed with it, or the
 * window has passed. Screens show what the layer does from then on. */
int  press_layer_open(const press_state *s, int shoulder, uint64_t now_us);
/* The held button out of `mask` that is due to repeat now, or -1. Buttons inside a layer do
 * not repeat. Call once per frame. */
int  press_repeat(press_state *s, uint32_t mask, uint64_t now_us);
/* The steps a button has made in all when it has been held for so long, the press itself not counted. */
int  press_run_steps(uint64_t held_us);
/* How many of them are due since it was asked last, and for which held button out of `mask`; 0 = none. It
 * goes by the clock, so the steps are the same at any frame rate. Two of `mask` held together stop it
 * until the next press, and so does any other button. Call once per frame. */
int  press_run(press_state *s, uint32_t mask, uint64_t now_us, int *button);
/* True once per press, when `button` has been held alone for PRESS_LONG_US; L2 may go down while
 * another button is still on its way up. After that its release is no tap. Call once per frame. */
int  press_long(press_state *s, int button, uint64_t now_us);

#endif /* SC_PRESS_H */
