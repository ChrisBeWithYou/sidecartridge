/* The one who talks to the firmware's sound server (route.h): a thread of its own with low priority, because
 * every question is a program that has to run. It moves the sound to a USB output, notices when the
 * volume or the output changes, and puts the output back at the end.
 *
 * It listens to the sound server's own report of changes and asks when there is one. Should that report
 * end (the sound server restarts) it is started again, and until then the thread asks twice a second.
 *
 * Where the sound server's tool is not installed no thread is started. */
#ifndef SC_ROUTE_WATCH_H
#define SC_ROUTE_WATCH_H

#include "route.h"
#include "volume.h"

#include <SDL.h>

typedef struct route_state {
    int          available;            /* the sound server has answered */
    char         name[ROUTE_NAME_MAX]; /* the default output, "" = not known */
    int          output;               /* goes up when that is another one */
    volume_level volume;
} route_state;

typedef struct route_watch {
    SDL_Thread  *thread;
    SDL_mutex   *lock;       /* around `told`. The main thread only ever tries it */
    route_state  told;
    int          news;       /* `told` has not been taken yet */
    SDL_atomic_t quit;
    SDL_atomic_t usb;        /* tries that were asked for, 0 = none */
    SDL_atomic_t step;       /* outputs to step on by hand */
    /* the thread's own */
    route_state  now;
    char         home[ROUTE_NAME_MAX];
    int          looks;
    double       look_sum, look_worst; /* ms */
} route_watch;

/* Returns 1 when the thread runs. The first thing it does is prefer a USB output that is there. */
int  route_watch_start(route_watch *w);
/* Main thread, every frame: 1 when there is something new, in *out. Never waits. */
int  route_watch_take(route_watch *w, route_state *out);
/* A USB output may have come: look for it so many times, 0.7 s apart. */
void route_watch_usb(route_watch *w, int tries);
/* The next output (1) or the one before (-1). */
void route_watch_step(route_watch *w, int dir);
/* Puts the output back to what it was at the start, and ends the thread. Waits for that. */
void route_watch_stop(route_watch *w);

#endif /* SC_ROUTE_WATCH_H */
