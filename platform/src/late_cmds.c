#include "late_cmds.h"

#include <string.h>

static int of_chord(const sc_cmd *c) { return c->type == SC_CMD_HOLD_CHORD || c->type == SC_CMD_RELEASE_CHORD; }

static void take_out(late_cmds *l, int i)
{
    --l->n;
    memmove(&l->cmd[i], &l->cmd[i + 1], (size_t)(l->n - i) * sizeof l->cmd[0]);
}

void late_flush(late_cmds *l, sc_engine *e)
{
    while (l->n && sc_engine_post(e, &l->cmd[0]))
        take_out(l, 0);
}

int late_post(late_cmds *l, sc_engine *e, const sc_cmd *c)
{
    late_flush(l, e);
    if (!l->n && sc_engine_post(e, c))
        return 1;
    if (!of_chord(c) && c->type != SC_CMD_NOTE_OFF)
        return 0;
    int notes = 0;
    for (int i = l->n - 1; i >= 0; --i) {
        const sc_cmd *x = &l->cmd[i];
        if (of_chord(c) ? of_chord(x) : !of_chord(x) && x->u.live.seat == c->u.live.seat && x->u.live.pitch == c->u.live.pitch)
            take_out(l, i); /* only the last word on the chord, or on a note, counts */
        else
            notes += !of_chord(x);
    }
    if (!of_chord(c) && notes == LATE_CMDS)
        return 0;
    l->cmd[l->n++] = *c;
    return 1;
}
