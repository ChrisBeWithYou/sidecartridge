/* Song files on a thread of their own: a card can take its time, and neither the picture nor the
 * sound waits for it. One job at a time. Main thread only. */
#ifndef SC_SONG_WORKER_H
#define SC_SONG_WORKER_H

#include "song_job.h"

#include <SDL.h>

typedef struct song_worker {
    SDL_Thread  *thread;
    SDL_atomic_t over; /* set by the worker as its last act */
    int          running;
    song_job     job;  /* the worker's while it runs */
} song_worker;

/* Starts on w->job, which must be filled in. When no thread can be had it is done at once. */
void song_worker_start(song_worker *w);
/* 1 once, when the job is done. Call every frame. */
int  song_worker_poll(song_worker *w);
/* The same, waiting for it. 0 when there was none. */
int  song_worker_wait(song_worker *w);

#endif /* SC_SONG_WORKER_H */
