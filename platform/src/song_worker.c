/* Song files on a worker thread. See song_worker.h. */
#include "song_worker.h"

#include <stdio.h>

static int SDLCALL work(void *user)
{
    song_worker *w = user;
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW); /* the sound comes first */
    song_job_run(&w->job);
    SDL_AtomicSet(&w->over, 1);
    return 0;
}

void song_worker_start(song_worker *w)
{
    SDL_AtomicSet(&w->over, 0);
    w->running = 1;
    w->thread = SDL_CreateThread(work, "songs", w);
    if (!w->thread) {
        fprintf(stderr, "songs: no worker (%s), done in place\n", SDL_GetError());
        song_job_run(&w->job);
        SDL_AtomicSet(&w->over, 1);
    }
}

int song_worker_wait(song_worker *w)
{
    if (!w->running)
        return 0;
    if (w->thread)
        SDL_WaitThread(w->thread, NULL);
    w->thread = NULL;
    w->running = 0;
    return 1;
}

int song_worker_poll(song_worker *w)
{
    return w->running && SDL_AtomicGet(&w->over) ? song_worker_wait(w) : 0;
}
