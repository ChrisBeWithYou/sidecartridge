/* MIDI keyboards, read on a thread of their own and handed to the main thread as events.
 *
 * The thread waits in the system until something comes in, stamps it with clock_us() and puts it in a
 * lock-free queue. It also notices keyboards that are plugged in or out. The system's part is in
 * midi_linux.c (the kernel's sequencer, plain system calls), midi_win.c (WinMM), or
 * midi_none.c where there is none. */
#ifndef SC_MIDI_IN_H
#define SC_MIDI_IN_H

#include "midi_event.h"
#include "midi_ports.h"

#include <SDL.h>

#define MIDI_QUEUE 512 /* a power of two */

typedef struct midi_in {
    midi_event   queue[MIDI_QUEUE];
    SDL_atomic_t head, tail;   /* written by the thread, by the main thread */
    SDL_atomic_t lost;         /* the queue was full: nobody knows what is held any more */
    SDL_atomic_t quit, over;
    SDL_Thread  *thread;
    midi_ports   ports;        /* the thread's */
    char         name[MIDI_PORTS_MAX][MIDI_PORT_NAME]; /* of the open ones */
} midi_in;

/* audio_too: also listen to boxes that play sound. Returns at once; everything is in the log. */
void midi_in_start(midi_in *m, int audio_too);
void midi_in_stop(midi_in *m);

/* The next event for the main thread; 0 when there is none. */
int  midi_in_take(midi_in *m, midi_event *e);

/* For scripts, in place of midi_in_start(): bytes as if from keyboard 1 at the time t_us; n = 0 unplugs
 * it, and the next bytes come from a new one. */
void midi_in_inject(midi_in *m, uint64_t t_us, const uint8_t *bytes, int n);

/* ---- For the system's part, on the thread --------------------------------------- */

/* Runs until midi_in_quitting(); midi_sys_wake() is called from the main thread to end a wait. */
void midi_sys_run(midi_in *m);
void midi_sys_wake(void);
int  midi_sys_present(void); /* 0: not built for this system */

/* Opens or closes the port in this slot. Returns 0, or a text that says why not. */
const char *midi_sys_open(int slot, const midi_found *f);
void        midi_sys_close(int slot);

int  midi_in_quitting(midi_in *m);
void midi_in_emit(midi_in *m, midi_event *e);
/* A message from the port in this slot. */
void midi_in_message(midi_in *m, int slot, uint64_t t_us, uint8_t status, uint8_t a, uint8_t b);
/* Hands over all inputs there are. Returns 1 while one was refused and should be asked for again. */
int  midi_in_found(midi_in *m, const midi_found *f, int n);

#endif /* SC_MIDI_IN_H */
