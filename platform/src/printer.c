/* File prints on a worker thread. See printer.h. */
#include "printer.h"

#include <stdio.h>

static int progress(void *user, double done)
{
    printer *w = user;
    SDL_AtomicSet(&w->permille, (int)(1000.0 * done));
    return !SDL_AtomicGet(&w->stop);
}

static int SDLCALL work(void *user)
{
    printer *w = user;
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW); /* the sound comes first */
    (void)save_job_run(&w->job);
    SDL_AtomicSet(&w->over, 1);
    return 0;
}

static int begin(printer *w)
{
    w->job.progress = progress;
    w->job.user = w;
    w->has_result = 0;
    SDL_AtomicSet(&w->over, 0);
    SDL_AtomicSet(&w->permille, 0);
    SDL_AtomicSet(&w->stop, 0);
    w->thread = SDL_CreateThread(work, "print", w);
    if (!w->thread) {
        fprintf(stderr, "print: cannot start a worker: %s\n", SDL_GetError());
        w->job.result = SAVE_NO_MEMORY;
        w->has_result = 1;
        return -1;
    }
    w->running = 1;
    return 0;
}

int printer_start_live(printer *w, const print_job *job, const sc_song *song, uint32_t rate, int n,
                       const char *style, const char *dir)
{
    if (w->running)
        return 0;
    w->has_result = 0; /* the job is written over even if there is nothing to save */
    if (!save_job_live(&w->job, job, song, rate, n, style, dir))
        return 0;
    return begin(w) == 0;
}

int printer_start(printer *w, const print_page *p, const sc_song *edit, uint32_t muted,
                  const char *style, const char *dir)
{
    if (w->running)
        return -1;
    save_job_set(&w->job, p, edit, muted, style, dir);
    return begin(w);
}

int printer_poll(printer *w)
{
    if (!w->running || !SDL_AtomicGet(&w->over))
        return 0;
    SDL_WaitThread(w->thread, NULL);
    w->thread = NULL;
    w->running = 0;
    w->has_result = 1;
    printf("print: %s, %s/%s%s\n", save_text(w->job.result), w->job.dir, w->job.name,
           w->job.no_note ? ", but no line in " PRINT_NOTES : "");
    if (w->job.live && w->job.result == SAVE_OK)
        printf("print: the played line alone: %s\n", w->job.line[0] ? w->job.line : "none, the band plays on its seat");
    return 1;
}

void printer_stop(printer *w)
{
    if (w->running)
        SDL_AtomicSet(&w->stop, 1);
}

void printer_close(printer *w)
{
    if (!w->running)
        return;
    SDL_AtomicSet(&w->stop, 1);
    SDL_WaitThread(w->thread, NULL);
    w->thread = NULL;
    w->running = 0;
}
