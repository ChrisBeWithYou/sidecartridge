/* See open_tables.h. The generated tables are compiled once more for the test (tests/CMakeLists.txt) with
 * the names of those below changed, so these take their place in the whole engine. */
#define sc_band_drum_rolls    written_drum_rolls
#define sc_band_comp_patterns written_comp_patterns
#include "band_tables.h"
#undef sc_band_drum_rolls
#undef sc_band_comp_patterns

#include <string.h>

unsigned char sc_band_drum_rolls[SC_BAND_DRUM_POOL];
sc_band_comp_pattern sc_band_comp_patterns[SC_BAND_COMP_COUNT];

void open_tables_reset(void)
{
    memcpy(sc_band_drum_rolls, written_drum_rolls, sizeof sc_band_drum_rolls);
    memcpy(sc_band_comp_patterns, written_comp_patterns, sizeof sc_band_comp_patterns);
}

void open_roll(int step, unsigned char roll) { sc_band_drum_rolls[step] = roll; }

void open_comp_flags(int pattern, unsigned char flags)
{
    sc_band_comp_patterns[pattern].flags = (unsigned char)(written_comp_patterns[pattern].flags | flags);
}
