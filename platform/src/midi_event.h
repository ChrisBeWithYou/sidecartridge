/* What a MIDI keyboard says, as far as the app listens. No SDL, no system calls, unit tested.
 *
 * Understood: note on (with velocity 0 it is a note off), note off, the sustain pedal (controller
 * 64) and "let go of everything" (controllers 120 and 123). Channel 10 is left out: small keyboards
 * send their pads there. All other channels are one. Everything else is nothing: bend, pressure, other
 * controllers, programs, clock, sensing, system-exclusive. */
#ifndef SC_MIDI_EVENT_H
#define SC_MIDI_EVENT_H

#include <stdint.h>

typedef enum {
    MIDI_NOTHING = 0,
    MIDI_ON,
    MIDI_OFF,
    MIDI_PEDAL,   /* velocity: 1 = down, 0 = up */
    MIDI_LET_GO,  /* every key and the pedal; keyboard 0: of every keyboard */
    MIDI_ARRIVED,
    MIDI_GONE,    /* unplugged: whatever it held is let go */
    MIDI_IGNORED  /* one was left out because it also plays sound */
} midi_kind;

typedef struct midi_event {
    uint64_t t_us;     /* when it came in, on clock_us() */
    uint16_t keyboard; /* from 1, never used twice in a run */
    uint8_t  kind;     /* midi_kind */
    uint8_t  note;
    uint8_t  velocity; /* 1..127 of a note on */
} midi_event;

/* One whole message. Fills kind, note and velocity; returns 0 for one that means nothing here. */
int midi_message(uint8_t status, uint8_t a, uint8_t b, midi_event *out);

/* A stream of bytes, for a source that does not cut it into messages. Zero it to begin. Keeps the running
 * status; clock and sensing may stand in the middle of a message. */
typedef struct midi_parser {
    uint8_t status, have, first;
} midi_parser;

/* Returns 1 when this byte ends a message that means something; fills it as midi_message() does. */
int midi_parse(midi_parser *p, uint8_t byte, midi_event *out);

/* A line of a note file, after its time in ms: bytes in hex ("90 3C 64"), or "gone" for a keyboard that
 * is unplugged; # starts a comment. Returns the number of bytes, 0 for "gone", -1 if it is something else. */
#define MIDI_LINE_BYTES 32
int midi_line(const char *s, uint8_t bytes[MIDI_LINE_BYTES]);

#endif /* SC_MIDI_EVENT_H */
