/* Where notes played by hand meet the engine: the melody of the buttons and of the MIDI keyboards, and the
 * chord held on the low keys.
 *
 * Two threads play: the main thread (buttons) and the one that reads the keyboards. Both decide and post
 * under one lock, so the engine's queue has one producer at a time and its order is that of the
 * decisions. The audio thread never takes the lock. EVERYTHING the app posts goes through desk_post() or
 * happens between desk_lock() and desk_unlock(). Never draw, wait, print or do file work in there.
 *
 * Notes carry the frame they belong to: the time of the key on the audio clock, plus one buffer. So each
 * sounds equally long after its key, wherever in a buffer the key came. */
#ifndef SC_DESK_H
#define SC_DESK_H

#include "audio.h"
#include "chord_hand.h"
#include "late_cmds.h"
#include "melody.h"
#include "midi_event.h"
#include "midi_keys.h"

/* What happened, for the log and the screen: the threads that play do not print. */
typedef enum { DESK_NOTE = 0, DESK_HOLD, DESK_RELEASE, DESK_LOST } desk_kind;
typedef struct desk_line {
    uint8_t  kind, on, seat, pitch;
    uint16_t velocity;
    uint64_t t_us;        /* of the key; of a chord: of its first key, 0 = it missed its beat */
    uint64_t posted_us, frame;
    sc_held_chord chord;
    uint64_t keys;
} desk_line;
#define DESK_LINES 128

/* What the main thread says of the app, once per frame. */
typedef struct desk_scene {
    int       deaf;       /* no key does anything: the start screen */
    int       octave;     /* of the melody */
    uint8_t   lead;       /* its seat */
    uint8_t   key_root, key_mode;
    hand_beat beat;
} desk_scene;

#define DESK_FACES 4
typedef struct desk_face_note { uint8_t on, seat, pitch; } desk_face_note;

typedef struct desk {
    SDL_mutex   *lock;
    audio_state *audio;   /* NULL: nothing is posted */
    melody_hold *buttons; /* what the buttons hold of the melody */
    desk_face_note face[DESK_FACES]; /* and the notes of the face buttons without it */
    uint32_t     failures; /* commands lost; read it with desk_failures() */
    late_cmds    late;     /* what waits for room in the engine's queue */

    midi_keys    keys;
    chord_hand   hand;
    uint32_t     hand_serial; /* goes up with every change of the held chord */
    desk_scene   scene;

    desk_line    line[DESK_LINES];
    int          first, lines;
} desk;

void desk_init(desk *d, melody_hold *buttons);
void desk_close(desk *d);
void desk_lock(desk *d);     /* may be nested */
void desk_unlock(desk *d);

/* 0: the queue was full, and it is lost; the end of a note and the held chord wait instead (late_cmds.h).
 * Without audio nothing happens, and that is no failure. */
int  desk_post(desk *d, const sc_cmd *c);
uint32_t desk_failures(desk *d);
/* A melody note of a button pressed or let go at t_us. */
void desk_note(desk *d, int on, uint8_t seat, uint8_t pitch, uint16_t velocity, uint64_t t_us);
/* A face button's own note: begins it, or ends the one it began. */
void desk_face_on(desk *d, int i, uint8_t seat, uint8_t pitch, uint16_t velocity, uint64_t t_us);
void desk_face_off(desk *d, int i, uint64_t t_us);
/* Whether a button or a key still holds this note: it is ended by the last one that lets go. */
int  desk_holds(const desk *d, uint8_t seat, uint8_t pitch);

/* On the keyboards' thread (midi_in.h): an event, and a look at the clock. The latter returns when it
 * wants to be called again, 0 = after the next event. */
void     desk_event(void *desk_, const midi_event *e);
uint64_t desk_tick(void *desk_, uint64_t now_us);

/* As if every hand left every keyboard. A key that is still down is silent until it is struck again. */
void desk_let_go(desk *d);

void desk_set_scene(desk *d, const desk_scene *s); /* also posts what waits */
int  desk_take_line(desk *d, desk_line *out);

#endif /* SC_DESK_H */
