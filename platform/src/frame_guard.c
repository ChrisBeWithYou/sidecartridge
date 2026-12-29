/* See frame_guard.h. */
#include "frame_guard.h"

int frame_guard_step(frame_guard *f, double ms, double budget_ms)
{
    f->over = ms > budget_ms ? f->over + 1 : 0;
    f->calm = ms < GUARD_EASY * budget_ms ? f->calm + 1 : 0;
    if (!f->reduced) {
        if (f->over < GUARD_OVER)
            return 0;
        f->reduced = 1;
        f->calm = 0;
        return 1;
    }
    if (f->wait == 0)
        f->wait = GUARD_CALM;
    if (f->calm < f->wait)
        return 0;
    f->reduced = f->over = 0;
    /* where it happens again and again, the picture must not keep changing */
    f->wait = 2 * f->wait < GUARD_LONG ? 2 * f->wait : GUARD_LONG;
    return 1;
}
