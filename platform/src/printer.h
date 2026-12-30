/* File prints on a worker thread. The audio thread is not involved: the worker has an engine and
 * a copy of the song of its own, so the band can play on meanwhile. Main thread only. */
#ifndef SC_PRINTER_H
#define SC_PRINTER_H

#include "print_page.h"

#include <SDL.h>

typedef struct printer {
    SDL_Thread  *thread;
    SDL_atomic_t over;      /* set by the worker as its last act */
    SDL_atomic_t permille, stop;
    save_job     job;
    int          running, has_result;
} printer;

/* Sets up from the page and starts. Returns 0, or -1 with a result to show. */
int  printer_start(printer *w, const print_page *p, const sc_song *edit, uint32_t muted,
                   const char *style, const char *dir);
/* Saves the live print that has just ended, if somebody played in it: w->job.played holds what
 * sc_engine_played() gave, n its answer. Returns 1 if a worker has begun. */
int  printer_start_live(printer *w, const print_job *job, const sc_song *song, uint32_t rate, int n,
                        const char *style, const char *dir);
/* Call once per frame. Returns 1 on the frame a print has ended. */
int  printer_poll(printer *w);
/* Asks the worker to stop; it ends within a moment. */
void printer_stop(printer *w);
/* Stops it and waits. */
void printer_close(printer *w);

#endif /* SC_PRINTER_H */
