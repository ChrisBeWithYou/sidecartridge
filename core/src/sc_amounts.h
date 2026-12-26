/* sidecartridge core: how much of the filter, the echo and the room a seat really gets, from its
 * own settings, the song's two amounts and what a kit already has. See sc_amounts.c. */
#ifndef SC_AMOUNTS_H
#define SC_AMOUNTS_H

#include "sc/sc.h"

/* 0..1, the song's amounts included. Pure and cheap: the audio thread asks for every span. */
float sc__seat_tone(const sc_song *song, int seat);
float sc__seat_echo(const sc_song *song, int seat);
float sc__seat_room(const sc_song *song, int seat);
float sc__seat_pump(const sc_song *song, int seat);

/* What a drums seat sends when it is asked for `asked` and its kit already has `has` (0..100). */
int   sc__kit_send(int asked, int has);
/* The room a kit has in its sound, 0..100 (sc_seat_voice() of a drums seat). */
uint8_t sc__kit_space(uint8_t engine, uint8_t voice);

/* The filter, sweep and room of a style, for sc_song_apply_style(). Resets the song's amounts. */
void  sc__style_effects(sc_song *song, int style);
/* Its pump and swell in one of its feels. `drummer`: the feel has one, whose kicks can be followed. */
void  sc__style_shape(sc_song *song, int style, int feel, bool drummer);

/* 2^x and tan(x), x in 0..1.32, in plain arithmetic: the same on every platform. */
float sc__exp2(float x);
float sc__tan(float x);

#endif /* SC_AMOUNTS_H */
