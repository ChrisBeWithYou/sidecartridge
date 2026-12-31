/* The worker behind the effect hits' button, and the callback's side of it. See hear_fx.h. */
#include "hear_fx.h"

#include <stdio.h>

static int ready(void *user, int count)
{
    hear_fx *h = user;
    if (count > SDL_AtomicGet(&h->ready))
        SDL_AtomicSet(&h->ready, count);
    return !SDL_AtomicGet(&h->stop);
}

static int SDLCALL work(void *user)
{
    hear_fx *h = user;
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW); /* the sound comes first */
    h->made = tryout_make(&h->tape, ready, h);
    SDL_AtomicSet(&h->over, 1);
    return 0;
}

void hear_fx_stop(hear_fx *h)
{
    h->wanted = 0;
    SDL_AtomicSet(&h->on, 0);
    SDL_AtomicSet(&h->stop, 1);
}

void hear_fx_toggle(hear_fx *h)
{
    if (h->wanted)
        hear_fx_stop(h);
    else
        h->wanted = 1;
}

int hear_fx_service(hear_fx *h, const print_page *p, const sc_song *edit, uint32_t muted, const char *style,
                    uint32_t rate)
{
    if (h->thread && SDL_AtomicGet(&h->over)) {
        SDL_WaitThread(h->thread, NULL);
        h->thread = NULL;
        h->whole = h->made;
        if (!h->made && !SDL_AtomicGet(&h->stop)) {
            hear_fx_stop(h);
            printf("effects: could not be made for listening\n");
            return -1;
        }
    }
    if (SDL_AtomicGet(&h->on) && SDL_AtomicGet(&h->ended))
        hear_fx_stop(h);
    /* The callback says busy before it looks at `on`, so with `on` at 0 and not busy it keeps away from the
     * sounds, and they can be made anew. */
    if (!h->wanted || SDL_AtomicGet(&h->on) || h->thread || SDL_AtomicGet(&h->busy))
        return 0;
    SDL_AtomicSet(&h->ended, 0);
    SDL_AtomicSet(&h->sound, 0);
    if (tryout_set(&h->tape, p, edit, muted, style, rate) || !h->whole) {
        h->whole = 0;
        SDL_AtomicSet(&h->ready, 0);
        SDL_AtomicSet(&h->over, 0);
        SDL_AtomicSet(&h->stop, 0);
        h->thread = SDL_CreateThread(work, "effects", h);
        if (!h->thread) {
            hear_fx_stop(h);
            fprintf(stderr, "effects: cannot start a worker: %s\n", SDL_GetError());
            return -1;
        }
    }
    SDL_AtomicSet(&h->on, 1);
    return 0;
}

int hear_fx_at(hear_fx *h, const char **word, int *of)
{
    const int k = SDL_AtomicGet(&h->sound);
    if (!SDL_AtomicGet(&h->on) || k >= SDL_AtomicGet(&h->ready))
        return 0;
    *word = h->tape.word[k];
    *of = h->tape.n;
    return k + 1;
}

void hear_fx_close(hear_fx *h)
{
    hear_fx_stop(h);
    if (h->thread)
        SDL_WaitThread(h->thread, NULL);
    h->thread = NULL;
    h->whole = 0;
    tryout_free(&h->tape);
}

void hear_fx_mix(hear_fx *h, float *out, uint32_t frames, uint32_t rate)
{
    SDL_AtomicSet(&h->busy, 1);
    const int on = SDL_AtomicGet(&h->on), n = SDL_AtomicGet(&h->ready);
    if (on || !tryout_rests(&h->play)) {
        tryout_mix(&h->play, &h->tape, on, n, out, frames, rate);
        SDL_AtomicSet(&h->sound, h->play.sound);
        if (on && n > 0 && h->play.sound >= h->tape.n)
            SDL_AtomicSet(&h->ended, 1);
    }
    if (!on && tryout_rests(&h->play)) {
        tryout_mix(&h->play, &h->tape, 0, n, out, 0, rate); /* back to the first one */
        SDL_AtomicSet(&h->busy, 0);
    }
}
