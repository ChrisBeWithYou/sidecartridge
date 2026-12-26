/* Hearing the effect hits before they are printed. They are rendered by the code that prints them, from the
 * same song with everything that is on, at the output's rate, into memory; then played one after another in
 * place of the band, which runs on unheard and comes back where it is by then. Nothing here is saved.
 * This part has no SDL and no threads, and is unit tested; hear_fx.h runs it. */
#ifndef SC_TRYOUT_H
#define SC_TRYOUT_H

#include "print_page.h"

#define TRYOUT_MAX 16

typedef struct tryout {
    sc_song   song;            /* set by tryout_set, as is the job */
    print_job job;
    uint32_t  rate;

    int       n;               /* sounds; what follows is good for those said to be ready */
    float    *pcm;             /* stereo, one sound behind the other */
    uint64_t  room;            /* frames */
    uint64_t  from[TRYOUT_MAX];
    uint32_t  len[TRYOUT_MAX];
    char      word[TRYOUT_MAX][20];
} tryout;

/* What the page would print. Returns 1 if it is another print than the one t is of. The strings of style must
 * last. */
int  tryout_set(tryout *t, const print_page *p, const sc_song *edit, uint32_t muted, const char *style,
                uint32_t rate);
/* Renders it with an engine of its own. ready is told how many sounds are complete, now and then, and says
 * 0 to stop. Returns 1 if all are there. Takes the memory it needs and keeps it for the next time. */
int  tryout_make(tryout *t, int (*ready)(void *user, int count), void *user);
void tryout_free(tryout *t);

/* Where the playing is. All zero: at rest. */
typedef struct tryout_play {
    int      sound;            /* the one that is heard, or comes next; n: all have been */
    uint32_t at, rest;         /* frames into it; silence before it */
    float    down, gone;       /* how far the band, and a sound that is cut short, are faded: 0..1 */
} tryout_play;

/* Puts it in place of what is in out. on: it is wanted; ready: how many sounds are complete. The band goes
 * and comes over 10 ms, and stays until there is something to hear. For the audio thread: it only reads. */
void tryout_mix(tryout_play *p, const tryout *t, int on, int ready, float *out, uint32_t frames, uint32_t rate);
/* The band is as it was and nothing of t is being read. */
int  tryout_rests(const tryout_play *p);

#endif /* SC_TRYOUT_H */
