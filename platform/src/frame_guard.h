/* When to draw simpler, and when to go back. No SDL, unit tested. */
#ifndef SC_FRAME_GUARD_H
#define SC_FRAME_GUARD_H

#define GUARD_OVER   30    /* frames over the budget in a row before effects are reduced */
#define GUARD_CALM   300   /* frames well within it in a row before they come back */
#define GUARD_LONG   9600  /* the longest that wait grows to when they had to go again */
#define GUARD_EASY   0.6   /* of the budget: the full picture costs more than the reduced one */

typedef struct frame_guard {
    int over, calm;        /* frames in a row */
    int wait;              /* calm frames asked for next time; 0 = GUARD_CALM */
    int reduced;           /* 1: draw simpler */
} frame_guard;

/* Takes a frame's drawing time. Returns 1 when `reduced` has changed. */
int frame_guard_step(frame_guard *f, double ms, double budget_ms);

#endif /* SC_FRAME_GUARD_H */
