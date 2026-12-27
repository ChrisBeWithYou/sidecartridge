/* The loops of the start screen's cartridges. See title_loops.h. No SDL. */
#include "title_loops.h"

#include <string.h>

#define READY_STYLE "soul"

/* Four to six lines a chip. To change what a chip may play, change only this table: test_title_loops says
 * what is wrong with a line. */
static const title_line table[] = {
    /* chip           style      feel  progression                      tempo */
    { SC_ENGINE_CHIP,   "chiptune",   0, "chiptune_flat_six_lift",        144 },
    { SC_ENGINE_CHIP,   "disco",      0, "disco_falls_to_minor",          120 },
    { SC_ENGINE_CHIP,   "rock",       0, "rock_flat_seven_four",          120 },
    { SC_ENGINE_CHIP,   "trap",       0, "trap_held_home_six_five",       140 },
    { SC_ENGINE_CHIP,   "punk",       0, "punk_three_chord_shove",        176 },
    { SC_ENGINE_CHIP,   "jungle",     0, "jungle_home_four_five",         164 },

    { SC_ENGINE_OPL,    "rock",       2, "rock_wide_flat_three",         126 },
    { SC_ENGINE_OPL,    "electro",    0, "electro_low_six_seven",        128 },
    { SC_ENGINE_OPL,    "reggae",     0, "reggae_major_four",             80 },
    { SC_ENGINE_OPL,    "prog",       0, "prog_triads_over_tonic_pedal", 112 },
    { SC_ENGINE_OPL,    "boogie",     3, "boogie_machine_punches",       114 },
    { SC_ENGINE_OPL,    "punk",       3, "punk_cold_two_chords",         136 },

    { SC_ENGINE_FM,     "soul",       2, "soul_minor_walk_down",          124 },
    { SC_ENGINE_FM,     "funk",       0, "funk_minor_to_four_nine",       102 },
    { SC_ENGINE_FM,     "boogie",     0, "boogie_ninth_to_thirteen",      108 },
    { SC_ENGINE_FM,     "rnb",        3, "rnb_two_five_slips_back",        88 },
    { SC_ENGINE_FM,     "city-pop",   1, "city-pop_four_three_six",       118 },
    { SC_ENGINE_FM,     "uk_garage",  0, "uk_garage_minor_two",           132 },

    { SC_ENGINE_SID,    "synthwave",  3, "synthwave_minor_flat_six",      108 },
    { SC_ENGINE_SID,    "metal",      0, "metal_gallop_answer",           144 },
    { SC_ENGINE_SID,    "pop",        1, "pop_two_bar_minor_lift",        124 },
    { SC_ENGINE_SID,    "prog",       1, "prog_minor_nine_altered_five",   98 },
    { SC_ENGINE_SID,    "chiptune",   2, "chiptune_half_step_threat",     158 },
    { SC_ENGINE_SID,    "techno",     2, "techno_hanging_fourth",         134 },

    { SC_ENGINE_QUAD,   "reggae",     2, "reggae_major_late_drop",         78 },
    { SC_ENGINE_QUAD,   "hiphop",     0, "hiphop_minor_nine_soft_five",    90 },
    { SC_ENGINE_QUAD,   "afrobeat",   3, "afrobeat_one_four_five_home",   114 },
    { SC_ENGINE_QUAD,   "latin",      3, "latin_minor_four_vamp",         120 },
    { SC_ENGINE_QUAD,   "surf",       0, "surf_flat_two_answer",          152 },
    { SC_ENGINE_QUAD,   "electro",    0, "electro_late_answers",          122 },

    { SC_ENGINE_SAMPLER, "jazz",      0, "jazz_turnaround_home_then_iii", 132 },
    { SC_ENGINE_SAMPLER, "classical", 0, "classical_minor_fifths_sevenths", 92 },
    { SC_ENGINE_SAMPLER, "folk",      0, "folk_two_drones_ring",         104 },
    { SC_ENGINE_SAMPLER, "salsa",     2, "salsa_three_majors",           150 },
    { SC_ENGINE_SAMPLER, "emo",       0, "emo_shared_tone_loop",         126 },
    { SC_ENGINE_SAMPLER, "new_orleans", 0, "new_orleans_bass_climb_circle", 104 },

    { SC_ENGINE_DISC,   "jungle",     3, "jungle_ninth_steps_down",       160 },
    { SC_ENGINE_DISC,   "rnb",        1, "rnb_climb_to_sus",             102 },
    { SC_ENGINE_DISC,   "trance",     2, "trance_dark_steps",             146 },
    { SC_ENGINE_DISC,   "film_score", 0, "film_score_heroic_flat_lift",    96 },
    { SC_ENGINE_DISC,   "pop",        0, "pop_home_withheld",             112 },
    { SC_ENGINE_DISC,   "gospel",     0, "gospel_climb_past_four",         88 },

    { SC_ENGINE_CART,   "cumbia",     0, "cumbia_down_from_three",       100 },
    { SC_ENGINE_CART,   "film_score", 0, "film_score_thirds_circle",      88 },
    { SC_ENGINE_CART,   "ragtime",    0, "ragtime_rise_and_creep",        96 },
    { SC_ENGINE_CART,   "surf",       0, "surf_fall_to_v",               160 },
    { SC_ENGINE_CART,   "reggae",     0, "reggae_major_there_and_back",   78 },
    { SC_ENGINE_CART,   "techno",     0, "techno_same_shape_down",       130 },

    { SC_ENGINE_WAVE,   "house",      0, "house_minor_lift",              124 },
    { SC_ENGINE_WAVE,   "film_score", 0, "film_score_rising_flat_two",     96 },
    { SC_ENGINE_WAVE,   "ambient",    1, "ambient_soft_five_pair",         86 },
    { SC_ENGINE_WAVE,   "shoegaze",   2, "shoegaze_minor_falls",          132 },
    { SC_ENGINE_WAVE,   "gospel",     1, "gospel_one_four_drive",         144 },
    { SC_ENGINE_WAVE,   "trance",     0, "trance_climb_to_five",          138 },
};

const title_line *title_lines(int *count)
{
    *count = (int)(sizeof table / sizeof table[0]);
    return table;
}

static int style_of(const char *id)
{
    for (int i = 0; i < sc_style_count(); ++i)
        if (!strcmp(id, sc_style_id(i)))
            return i;
    return -1;
}

int title_line_find(const title_line *line, title_loop *out)
{
    title_loop l;
    sc_style_prog p;
    l.style = style_of(line->style);
    l.feel = line->feel;
    l.prog = sc_style_prog_find(line->prog);
    if (l.style < 0 || l.feel < 0 || l.feel >= sc_style_feel_count(l.style) || !sc_style_prog_info(l.prog, &p) ||
        p.style != l.style)
        return 0;
    l.tempo = (float)(line->tempo > 0 ? line->tempo : sc_style_prog_tempo(l.prog, l.feel, false));
    *out = l;
    return 1;
}

/* A number that looks like none of its neighbours'. */
static uint32_t mix(uint32_t x)
{
    x += 0x9e3779b9u;
    x = (x ^ (x >> 16)) * 0x85ebca6bu;
    x = (x ^ (x >> 13)) * 0xc2b2ae35u;
    return x ^ (x >> 16);
}

void title_loops_draw(const title_line *line, int count, uint32_t seed, title_loop out[SC_ENGINE_COUNT])
{
    for (int e = 0; e < SC_ENGINE_COUNT; ++e) {
        title_loop l;
        int fit[2] = { 0, 0 }; /* lines that can be played: all, and those in a style nobody has yet */
        for (int pass = 0, pick = 0; pass < 2; ++pass) {
            const int fresh = fit[1] > 0;
            if (pass)
                pick = fit[fresh] ? (int)(mix(mix(seed) + (uint32_t)e) % (uint32_t)fit[fresh]) : -1;
            for (int i = 0; i < count; ++i) {
                int taken = 0;
                if (line[i].engine != e || !title_line_find(&line[i], &l))
                    continue;
                for (int k = 0; k < e; ++k)
                    taken |= out[k].style == l.style;
                if (!pass) {
                    ++fit[0];
                    fit[1] += !taken;
                } else if (!(fresh && taken) && pick-- == 0) {
                    out[e] = l;
                }
            }
        }
        if (!fit[0]) {
            const int ready = style_of(READY_STYLE);
            out[e].style = ready < 0 ? 0 : ready;
            out[e].feel = 0;
            out[e].prog = sc_style_prog_opening(out[e].style, 0);
            out[e].tempo = (float)sc_style_prog_tempo(out[e].prog, 0, false);
        }
    }
}

void title_band_make(const title_loop *l, int engine, int lineup, title_band *out)
{
    title_band *t = out;
    sc_style_prog own;
    memset(t, 0, sizeof *t);
    band_init(&t->band, engine);
    t->band.hardware = 1; /* the chip as it was heard */
    t->band.style = l->style;
    band_set_feel(&t->band, l->feel);
    chord_edit_init(&t->chords);
    if (sc_style_prog_info(l->prog, &own))
        chord_load_with_style(&t->chords, l->prog, own.key_root);
    else
        chord_load(&t->chords, l->prog);
    t->chords.undos = t->chords.redos = 0; /* that is how it begins */
    t->song.tempo_bpm = l->tempo;
    band_build(&t->band, &t->chords, lineup, &t->song);
    follow_given(&t->follow, &t->chords, t->song.tempo_bpm);
}
