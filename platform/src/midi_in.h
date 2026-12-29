/* MIDI keyboards, read on a thread of their own.
 *
 * The thread waits in the system until something comes in, stamps it with clock_us() and hands it to whoever
 * plays (`act`), at once and on this thread. A copy goes to the main thread through a lock-free queue, for
 * the log and the screen. The thread also notices keyboards that are plugged in or out. The system's part is in
 * midi_linux.c (the kernel's sequencer, plain system calls), midi_win.c (WinMM), or
 * midi_none.c where there is none. */
#ifndef SC_MIDI_IN_H
#define SC_MIDI_IN_H

#include "midi_event.h"
#include "midi_ports.h"

#include <SDL.h>

#define MIDI_QUEUE 512 /* a power of two */

typedef struct midi_in {
    /* Set before the start; called on the thread. tick: called when it asked to be, and after every
     * event; returns when it wants to be called again, 0 = after the next event. */
    void       (*act)(void *user, const midi_event *e);
    uint64_t   (*tick)(void *user, uint64_t now_us);
    void        *user;
    midi_event   queue[MIDI_QUEUE];
    SDL_atomic_t head, tail;   /* written by the thread, by the main thread */
    SDL_atomic_t lost;         /* the queue was full */
    SDL_atomic_t connected;    /* keyboards, right also when the queue lost something */
    SDL_atomic_t quit, over;
    SDL_Thread  *thread;
    midi_ports   ports;        /* the thread's */
    char         script[512];  /* played in place of real keyboards */
    uint64_t     script_us;
    char         name[MIDI_PORTS_MAX][MIDI_PORT_NAME]; /* of the open ones */
} midi_in;

/* audio_too: also listen to boxes that play sound. Returns at once; everything is in the log. */
void midi_in_start(midi_in *m, int audio_too);
/* 0: a driver hangs, and the thread is left behind: what it uses has to stay. */
int  midi_in_stop(midi_in *m);

/* The next event for the main thread; 0 when there is none. */
int  midi_in_take(midi_in *m, midi_event *e);

/* In place of midi_in_start(): plays the lines of a script that are bytes of a keyboard (midi_line()), on
 * the same thread and in the same way. start_us: where its times count from. */
void midi_in_play(midi_in *m, const char *path, uint64_t start_us);
/* Whether a script has such lines. */
int  midi_in_scripted(const char *path);

/* ---- For the system's part, on the thread --------------------------------------- */

/* Runs until midi_in_quitting(); midi_sys_wake() is called from the main thread to end a wait. */
void midi_sys_run(midi_in *m);
void midi_sys_wake(void);
int  midi_sys_present(void); /* 0: not built for this system */

/* Opens or closes the port in this slot. Returns 0, or a text that says why not. */
const char *midi_sys_open(int slot, const midi_found *f);
void        midi_sys_close(int slot);

int  midi_in_quitting(midi_in *m);
/* Does what is due, and says how many ms the thread may wait: until then or until until_us (0 = for ever),
 * -1 = for ever. */
int  midi_in_wait_ms(midi_in *m, uint64_t until_us);
void midi_in_emit(midi_in *m, midi_event *e);
/* A message from the port in this slot. */
void midi_in_message(midi_in *m, int slot, uint64_t t_us, uint8_t status, uint8_t a, uint8_t b);
/* Hands over all inputs there are. Returns 1 while one was refused and should be asked for again. */
int  midi_in_found(midi_in *m, const midi_found *f, int n);

#endif /* SC_MIDI_IN_H */
