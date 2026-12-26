/* The MIDI inputs of the system from one look to the next: which are new, which are gone, and which are
 * not taken for a keyboard. No SDL, no system calls, unit tested.
 *
 * A box that also plays sound is left alone unless `audio_too`: a hardware sampler that is plugged in for
 * its sound sends its pads as notes, and choosing a pad to record into would change the chord. */
#ifndef SC_MIDI_PORTS_H
#define SC_MIDI_PORTS_H

#include <stdint.h>

#define MIDI_PORTS_MAX 16
#define MIDI_PORT_KEY  256
#define MIDI_PORT_NAME 80

typedef struct midi_found {
    char key[MIDI_PORT_KEY];   /* tells it from every other one, also from one plugged in later */
    char name[MIDI_PORT_NAME]; /* for the log */
    int  audio;                /* the same box plays sound */
    int  a, b;                 /* the system's own numbers for it, right now */
} midi_found;

typedef enum { PORT_FREE = 0, PORT_IGNORED, PORT_OPEN, PORT_REFUSED } midi_port_state;

typedef struct midi_port {
    midi_found is;
    uint8_t    state;          /* midi_port_state */
    uint8_t    seen;
    uint16_t   keyboard;       /* its id, while open */
} midi_port;

typedef struct midi_ports {
    midi_port port[MIDI_PORTS_MAX];
    uint16_t  last_id;
    int       audio_too;
} midi_ports;

typedef enum {
    PORT_TO_CLOSE,   /* it is gone, or turned out to play sound; `keyboard` was its id */
    PORT_TO_OPEN,    /* say midi_ports_opened() or midi_ports_refused() */
    PORT_LEFT_ALONE  /* seen for the first time, or again */
} midi_port_todo;

typedef struct midi_port_change {
    uint8_t  todo;    /* midi_port_todo */
    uint8_t  slot, again; /* again: it was refused before */
    uint8_t  gone;    /* PORT_TO_CLOSE: it is not there any more */
    uint16_t keyboard;
} midi_port_change;

/* A look at everything there is. Returns how many changes; closings come first. */
int  midi_ports_look(midi_ports *p, const midi_found *found, int n, midi_port_change out[2 * MIDI_PORTS_MAX]);
void midi_ports_opened(midi_ports *p, int slot);  /* gives it an id */
void midi_ports_refused(midi_ports *p, int slot); /* asked for again at the next look */
int  midi_ports_any_refused(const midi_ports *p);

#endif /* SC_MIDI_PORTS_H */
