/* What a feel changes of its style's sounds and effect amounts. Rows are made from data
 * (tools/bandgen/new_styles.py, SC_NEW_STYLES_FEEL_LOOKS); a feel without a row, like those the first
 * styles were made with, is as its style says. Control thread. */
#ifndef SC_BAND_LOOKS_H
#define SC_BAND_LOOKS_H

#include "sc/sc.h"

enum { SC_BAND_AS_STYLE = 255 }; /* an amount the feel leaves alone */

/* What is left out of `sound` is 0, so an engine that comes later keeps the style's sounds. */
typedef struct sc_band_look {
    uint8_t style, feel;
    uint8_t echo[4];     /* chords, section, arp, lead */
    uint8_t ensemble[2]; /* section, chords */
    uint8_t tone[4];     /* chords, section, arp, bars of a sweep */
    uint8_t room[5];     /* chords, section, arp, lead, drums */
    uint8_t width;
    uint8_t plain;       /* the groove of its own plain drummer */
    uint8_t sound[SC_ENGINE_COUNT][SC_SEAT_ROLE_COUNT]; /* for sc_seat_set_voice(); 0 as the style,
                                                           SC_BAND_ROLE_VOICE the role's own */
} sc_band_look;

enum { SC_BAND_ROLE_VOICE = 255 };

/* NULL: nothing of its own. */
const sc_band_look *sc_band_look_of(int style, int feel);

/* Puts the feel's amounts over those of the style, which every seat has already. */
void sc_band_look_effects(sc_song *song, int style);

/* The sound of a role: `voice` is the style's, and comes back when the feel has none. */
uint8_t sc_band_look_sound(int style, int feel, uint8_t engine, uint8_t role, uint8_t voice);

#endif
