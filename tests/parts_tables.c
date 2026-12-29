/* The band tables with a test style in them. See parts_tables.h. */
#define sc_band_comp_steps       usual_comp_steps
#define sc_band_comp_patterns    usual_comp_patterns
#define sc_band_bass_steps       usual_bass_steps
#define sc_band_bass_lens        usual_bass_lens
#define sc_band_bass_slides      usual_bass_slides
#define sc_band_bass_figures     usual_bass_figures
#define sc_band_recipes          usual_recipes
#define sc_band_style_feels      usual_style_feels
#define sc_band_style_feel_parts usual_style_feel_parts
#include "../core/src/band_tables.c"
#undef sc_band_comp_steps
#undef sc_band_comp_patterns
#undef sc_band_bass_steps
#undef sc_band_bass_lens
#undef sc_band_bass_slides
#undef sc_band_bass_figures
#undef sc_band_recipes
#undef sc_band_style_feels
#undef sc_band_style_feel_parts

#include "parts_tables.h"

#define HIT(target, artic) (SC_BAND_T_##target | SC_BAND_A_##artic << 4)
#define BAR(k) ((k) * 16)

const uint8_t sc_band_comp_steps[SC_BAND_COMP_POOL] = {
    [BAR(0)] = HIT(CHORD, SUS),
    [BAR(1)] = HIT(CHORD, CUT), [BAR(1) + 4] = HIT(CHORD, LONG), [BAR(1) + 8] = HIT(CHORD, LONG),
    [BAR(1) + 9] = HIT(CHORD, STAB), [BAR(1) + 12] = HIT(CHORD, CUT),
    [BAR(2)] = HIT(LOW, STAB), [BAR(2) + 2] = HIT(LOW2, STAB), [BAR(2) + 4] = HIT(MID, STAB),
    [BAR(2) + 6] = HIT(TOP, STAB), [BAR(2) + 8] = HIT(PAIR, STAB),
    [BAR(3)] = HIT(CHORD, SUS), [BAR(3) + 2] = HIT(TOP, STAB), [BAR(3) + 6] = HIT(TOP, STAB),
    [BAR(3) + 10] = HIT(TOP, STAB), [BAR(3) + 14] = HIT(TOP, STAB),
    [BAR(4)] = HIT(SHELL, CUT), [BAR(4) + 4] = HIT(ROOT5, CUT), [BAR(4) + 8] = HIT(PEDAL, CUT),
};
#define COMP(k, octave) { "test", "test", BAR(k), 4, 1, 16, 0, 0, 0, octave }
const sc_band_comp_pattern sc_band_comp_patterns[SC_BAND_COMP_COUNT] = {
    [0] = COMP(0, 0), /* what a row of zeros would be */
    [COMP_HOLD] = COMP(0, 0),   [COMP_LENGTHS] = COMP(1, 0), [COMP_LINE] = COMP(2, 1),
    [COMP_BELLS] = COMP(3, 0),  [COMP_PLACED] = COMP(4, 0),  [COMP_DOWN] = COMP(0, -1),
    [COMP_UP2] = COMP(0, 2),
};

#define NOTE(iv, flags) { iv, SC_BAND_B_ON | (flags) }
#define TIED (SC_BAND_B_HOLD | SC_BAND_B_TIE)
const sc_band_bass_step sc_band_bass_steps[SC_BAND_BASS_POOL] = {
    [BAR(0)] = NOTE(0, TIED),
    [BAR(1)] = NOTE(0, TIED), [BAR(2)] = NOTE(0, SC_BAND_B_GHOST), [BAR(2) + 8] = NOTE(7, SC_BAND_B_GHOST),
    [BAR(3)] = NOTE(0, TIED | SC_BAND_B_TONIC),
    [BAR(4)] = NOTE(0, SC_BAND_B_TONIC), [BAR(4) + 4] = NOTE(0, SC_BAND_B_TONIC),
    [BAR(4) + 8] = NOTE(0, SC_BAND_B_TONIC), [BAR(4) + 12] = NOTE(0, SC_BAND_B_TONIC),
    [BAR(5)] = NOTE(0, TIED | SC_BAND_B_FIFTH),
    [BAR(6)] = NOTE(0, SC_BAND_B_HOLD),
    [BAR(7)] = NOTE(0, TIED), [BAR(8)] = NOTE(0, TIED),
};
const sc_band_bass_slide sc_band_bass_slides[SC_BAND_BASS_POOL] = {
    [BAR(7)] = { SC_BAND_SLIDE_PREV, 8 }, [BAR(8)] = { -2, 4 },
};
const uint8_t sc_band_bass_lens[SC_BAND_BASS_POOL] = { 0 };
#define BASS(k, bars) { "test", "test", BAR(k), 4, bars, 16 * (bars), SC_BAND_GEN_PATTERN }
const sc_band_bass_figure sc_band_bass_figures[SC_BAND_BASS_COUNT] = {
    [0] = BASS(6, 1),
    [BASS_TIE] = BASS(0, 1),         [BASS_TIE_FIFTH] = BASS(1, 2),   [BASS_PEDAL] = BASS(3, 1),
    [BASS_PEDAL_BEATS] = BASS(4, 1), [BASS_PEDAL_FIFTH] = BASS(5, 1), [BASS_HELD] = BASS(6, 1),
    [BASS_TIE_GLIDE] = BASS(7, 1),   [BASS_TIE_SCOOP] = BASS(8, 1),
};

#define BAND (SC_BAND_ENS_BASS | SC_BAND_ENS_COMP | SC_BAND_ENS_PAD | SC_BAND_ENS_DRUMS)
#define TIER(feel, tier, comp, bass) \
    { PARTS_STYLE, feel, tier, comp, bass, BAND, SC_BAND_NONE, SC_BAND_NONE, SC_BAND_DRUM_straight_8th_rock }
#define TIERS(feel, comp, bass) TIER(feel, 0, comp, bass), TIER(feel, 1, comp, bass), TIER(feel, 2, comp, bass)
const sc_band_recipe sc_band_recipes[SC_BAND_RECIPE_COUNT] = {
    TIERS(FEEL_SECOND, COMP_HOLD, BASS_TIE),
    TIERS(FEEL_DRAG, COMP_LENGTHS, BASS_PEDAL_BEATS),
    TIERS(FEEL_DRONE, COMP_HOLD, BASS_HELD),
    TIERS(FEEL_PLAIN, COMP_HOLD, BASS_HELD),
};

#define FEEL(feel, name) \
    { name, PARTS_STYLE, feel, { 70, 90, 180 }, 50, 16, { 0 }, 100, { 0 }, 0, SC_BAND_NONE, 0 }
const sc_band_style_feel sc_band_style_feels[SC_BAND_STYLE_FEEL_COUNT] = {
    FEEL(FEEL_SECOND, "Second"), FEEL(FEEL_DRAG, "Drag"), FEEL(FEEL_DRONE, "Drone"), FEEL(FEEL_PLAIN, "Plain"),
};
#define NOBODY { SC_BAND_NONE, SC_BAND_NONE, SC_BAND_NONE }
const sc_band_feel_parts sc_band_style_feel_parts[SC_BAND_STYLE_FEEL_COUNT] = {
    [FEEL_SECOND] = { { SC_BAND_NONE, COMP_BELLS, COMP_PLACED }, 50, { 0, 0 }, { 0, 0 }, 0, 0 },
    [FEEL_DRAG]   = { { COMP_BELLS, COMP_BELLS, COMP_BELLS }, 70, { 22, 30 }, { 5, 15 }, 0, 0 },
    [FEEL_DRONE]  = { NOBODY, 0, { 0, 0 }, { 0, 0 }, 1, 1 },
    [FEEL_PLAIN]  = { NOBODY, 0, { 0, 0 }, { 0, 0 }, 0, 0 },
};
