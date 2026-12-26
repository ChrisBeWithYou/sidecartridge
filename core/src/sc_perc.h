/* sidecartridge core: what the clap and the hand percussion have in common on every engine
 * (internal). See sc_perc.c. */
#ifndef SC_PERC_H
#define SC_PERC_H

#include "band_tables.h"
#include "sc/sc_voices.h"

/* Each engine has a table sc_*_perc.h: its own kit first, then the kits of its bank. */
#define SC_PERC_KITS   (1 + SC_KIT_BANKED)
#define SC_PERC_VOICES (SC_BAND_DV_ALL - SC_BAND_DV_COUNT)
#define SC_IS_PERC_VOICE(id) ((id) >= SC_BAND_DV_COUNT && (id) < SC_BAND_DV_ALL)

/* Row of such a table for a kit id. A sampled kit takes the row of the kit that plays the rest of it;
 * anything that is no kit is the engine's own. */
int sc__perc_kit(uint8_t voice);

/* The strokes a noise begins with: levels of 0 to 15, one every 240th of a second from note on. After
 * the last of them the noise starts its own decay from the top. Count 0: a plain hit. */
#define SC_ONSET_HZ    240
#define SC_ONSET_STEPS 9
typedef struct sc_onset {
    uint8_t count;
    uint8_t level[SC_ONSET_STEPS];
} sc_onset;

/* By place in sc_perc.c's table; 0 is the plain hit. */
const sc_onset *sc__onset(uint8_t kind);
/* The one a kit gives a drum voice. */
uint8_t sc__onset_of(uint8_t voice, uint8_t drum);

/* Its level at a frame of the note, 1 from the end of it on: falling inside a step, jumping up. */
float sc__onset_at(const sc_onset *o, uint32_t frame, uint32_t sample_rate);
static inline uint32_t sc__onset_frames(const sc_onset *o, uint32_t sample_rate)
{
    return o->count * sample_rate / SC_ONSET_HZ;
}

#endif /* SC_PERC_H */
