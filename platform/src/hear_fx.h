/* The button that plays the effect hits: a worker makes them (tryout.h) and the audio callback plays them.
 * Main thread only, but for hear_fx_mix. */
#ifndef SC_HEAR_FX_H
#define SC_HEAR_FX_H

#include "tryout.h"

#include <SDL.h>

typedef struct hear_fx {
    SDL_Thread  *thread;
    SDL_atomic_t over, stop;   /* the worker has ended; it is to */
    SDL_atomic_t ready;        /* sounds that are complete */
    SDL_atomic_t on;           /* they are to be heard */
    SDL_atomic_t busy;         /* the callback may be reading them */
    SDL_atomic_t sound, ended; /* which one it is at; it has played them all */
    int          made, whole;  /* whether the worker finished; what is there can be heard again */
    int          wanted;       /* the button was pressed and it is not over */
    tryout       tape;
    tryout_play  play;         /* the callback's own */
} hear_fx;

/* Plays them from the first one, or stops. */
void hear_fx_toggle(hear_fx *h);
void hear_fx_stop(hear_fx *h);
/* Once per frame, with what the page would print. Returns -1 on the frame it has failed, else 0. */
int  hear_fx_service(hear_fx *h, const print_page *p, const sc_song *edit, uint32_t muted, const char *style,
                     uint32_t rate);
/* The one that is heard, from 1, with its word and how many there are; 0: they are being made. */
int  hear_fx_at(hear_fx *h, const char **word, int *of);
/* When the audio callback has ended for good. */
void hear_fx_close(hear_fx *h);

/* On the audio thread, after the engine: never waits, takes no memory. */
void hear_fx_mix(hear_fx *h, float *out, uint32_t frames, uint32_t rate);

#endif /* SC_HEAR_FX_H */
