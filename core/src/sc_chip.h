/* sidecartridge core: built-in engines and characters (internal). */
#ifndef SC_CHIP_H
#define SC_CHIP_H

#include "sc/sc_engine_api.h"

/* Character ids past SC_CHAR_COUNT are internal: they are reached only through an
 * engine's native_character, never selected directly by a song. */
enum { SC__CHAR_CHIP = SC_CHAR_COUNT, SC__CHAR_FM, SC__CHAR_SID, SC__CHAR_QUAD, SC__CHAR_SAMPLER, SC__CHAR_DISC, SC__CHAR_OPL,
       SC__CHAR_CART, SC__CHAR_TOTAL };

extern const sc_engine_api    sc_chip_engine;
extern const sc_character_api sc_chip_character;
extern const sc_character_api sc_clean_character;

#endif /* SC_CHIP_H */
