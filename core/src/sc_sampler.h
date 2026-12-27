/* sidecartridge core: the 16-bit sampler engine and its native character (internal). */
#ifndef SC_SAMPLER_H
#define SC_SAMPLER_H

#include "sc/sc_engine_api.h"

extern const sc_engine_api    sc_sampler_engine;
extern const sc_character_api sc_sampler_character;

/* Reads once through the bank, so that the system has it in memory before the audio thread asks.
 * sc_engine_init() calls it. */
void sc__sampler_touch(void);

#endif /* SC_SAMPLER_H */
