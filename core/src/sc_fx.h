/* Effect sounds: what every engine shares. The recipes are tables of their own, one per engine
 * (sc_fx_chip.h, sc_fx_fm.h, sc_fx_sid.h, sc_fx_quad.h, sc_fx_wave.h, sc_fx_sampler.h, sc_fx_disc.h,
 * sc_fx_opl.h, sc_fx_cart.h).
 *
 * An effect is one voice that ends by itself and ignores note off. Six of them every engine has, two
 * more are its own. Two, the riser and the fall, last exactly as long as they are told: they are timed.
 * All start from the same state on every note and move on the engine's tick, as any note does. */
#ifndef SC_FX_H
#define SC_FX_H

#include "sc/sc.h"

/* Where an effect's row is in the table of an engine. */
#define FX(name) [SC_FX_##name - SC_VOICE_FX]
#define SC_FX_ROWS (SC_VOICE_FX_END - SC_VOICE_FX)

#define SC_FX_TIMED(id) ((id) == SC_FX_RISER || (id) == SC_FX_FALL)
#define SC_FX_LAND_MS 5 /* a timed effect fades out over the last of its time */

/* The way of a timed effect. A riser goes slowly at first and then faster, a fall settles. */
typedef struct sc_fx_ride {
    float semi_from, semi_to; /* against the note */
    float open_from, open_to; /* what the engine makes brighter: octaves of a filter or a noise clock,
                               * the binary logarithm of an FM depth, a place in a row of waves */
    float level_from;         /* 0..1: a riser begins at it, a fall ends at it */
    uint8_t up;               /* 1 a riser, 0 a fall */
} sc_fx_ride;

typedef struct sc_fx_now {
    float semi, open, level;
    float land;               /* 1, and down to 0 over the last SC_FX_LAND_MS */
} sc_fx_now;

/* `at` frames into a ride of `span`, both counted from note on; land is 0 from `span` on. */
void sc__fx_at(const sc_fx_ride *r, uint32_t at, uint32_t span, uint32_t sample_rate, sc_fx_now *out);

/* 2^x, x in -100..100: the same arithmetic as in the engines. */
float sc__fx_exp2(float x);

/* The note an effect is played on in this key (0..11). The tick, the burst and the rattle have no key. */
uint8_t sc__fx_pitch(uint8_t id, uint8_t key_root);

/* The eight of an engine in the order of a print: six shared ones, then its own two. */
#define SC_FX_PER_ENGINE 8
uint8_t sc__fx_of(uint8_t engine, int k);

#endif
