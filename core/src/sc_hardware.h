/* sidecartridge core: hardware mode (sc_song.hardware). See sc_hardware.c. */
#ifndef SC_HARDWARE_H
#define SC_HARDWARE_H

#include "sc/sc.h"

/* The mode is on for a seat with this engine: the song asks for it and the engine is one of the old
 * chips (sc_engine_has_hardware). Pure and cheap: asked for every span and every note. */
bool sc__hardware_engine(const sc_song *song, uint8_t engine);
bool sc__hardware(const sc_song *song, int seat);

/* Where a seat stands. All but `spread` are left -1 .. 1 right. */
typedef struct sc_place {
    float pan, spread;  /* softly, through the low cut of the side (sc_stereo.h) */
    float hard;         /* wired to one speaker: 0 or, whatever the song's width, all the way. It goes around
                           the low cut, and is divided by the width here because the mix multiplies by it
                           at the end */
    float answer;       /* the same for the seat's one repeat in the hardware echo, never 0 while the mode
                           is on */
} sc_place;

/* For the filters behind a converter: how far a one-pole low-pass moves each frame, 0..1. Exact, unlike
 * w / (w + 1), and without libm. A high-pass of that frequency has the pole 1 - this. */
float sc__hardware_pole(float hz, uint32_t rate);

/* What a hard place is multiplied by so that it is all the way out once the mix multiplies it by the
 * song's width. 1 in mono, where nothing is heard of it. */
float sc__hardware_full(const sc_song *song);

void sc__seat_place(const sc_song *song, int seat, sc_place *out);

#endif /* SC_HARDWARE_H */
