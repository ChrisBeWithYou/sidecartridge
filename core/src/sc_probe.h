/* Where the time of a block goes: a measuring hook for the benchmark (tools/bench), not in the public header.
 *
 * With no probe attached every call here is one test of a pointer, a dozen or so per span. With one, the
 * clock the caller brings is read at each of them, and the time since the last reading is booked to a part.
 * The engine itself still knows no clock, and nothing it plays depends on this. */
#ifndef SC_PROBE_H
#define SC_PROBE_H

#include <stdint.h>

typedef enum sc_part {
    SC_PART_COMMANDS = 0, /* taking them, and what a press does besides planning and making notes */
    SC_PART_PLAN,         /* the song of a held chord, or a new song: compiled and planned */
    SC_PART_NOTES,        /* the generator: notes made and queued, those of a press included */
    SC_PART_EVENTS,       /* finding what is due and where the next span ends; note offs */
    SC_PART_STARTS,       /* voices started, the one to steal included */
    SC_PART_VOICES,       /* voices rendered */
    SC_PART_CHARACTER,    /* per seat, in the order they come */
    SC_PART_TONE,
    SC_PART_ENSEMBLE,
    SC_PART_SHAPE,
    SC_PART_ECHO,         /* shared */
    SC_PART_MIX,
    SC_PART_ROOM,
    SC_PART_MEDIUM,       /* tape and record */
    SC_PART_MASTER,       /* low cut of the side, width, limiter */
    SC_PART_STATS,
    SC_PART_COUNT
} sc_part;

/* The caller clears the numbers before a block and sets `last` to the time it begins. */
typedef struct sc_probe {
    double (*now_us)(void);
    double   last;
    double   us[SC_PART_COUNT];
    uint32_t spans;       /* pieces the block was cut into */
    uint32_t starts;      /* voices started */
    uint32_t voice_spans; /* voices rendered, once per span */
} sc_probe;

static inline void sc__book(sc_probe *p, sc_part part)
{
    if (p) {
        const double t = p->now_us();
        p->us[part] += t - p->last;
        p->last = t;
    }
}

#endif /* SC_PROBE_H */
