/* What must reach the engine even if its queue is full: the end of a note, and the chord held or let go. Lost,
 * a note would sound for ever and a chord would stay. These wait here and go in, in order, before anything
 * else does. Everything else is refused: a note that starts late is worse than none. No SDL, unit tested. */
#ifndef SC_LATE_CMDS_H
#define SC_LATE_CMDS_H

#include "sc/sc.h"

#define LATE_CMDS 128 /* ends of notes, one for each: more than there are keys */

typedef struct late_cmds { sc_cmd cmd[LATE_CMDS + 1]; int n; } late_cmds; /* there is always room for the chord */

/* 1: it is in the queue or waits here; 0: it is lost. */
int  late_post(late_cmds *l, sc_engine *e, const sc_cmd *c);
/* Tries what waits. Call it now and then. */
void late_flush(late_cmds *l, sc_engine *e);

#endif /* SC_LATE_CMDS_H */
