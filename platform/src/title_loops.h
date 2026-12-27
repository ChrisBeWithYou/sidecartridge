/* What each cartridge of the start screen plays. When the app starts, every chip draws one loop from a
 * short list of its own (the table in title_loops.c): a style, a feel, one of the style's progressions and a
 * tempo. It keeps that loop until the app ends, so a chip one comes back to plays the same again. START takes
 * the band as it plays. No SDL, unit tested.
 *
 * The draw is the app's: the engine knows nothing of it. The same seed draws the same loops. */
#ifndef SC_TITLE_LOOPS_H
#define SC_TITLE_LOOPS_H

#include "band_state.h"
#include "follow.h"

#include <stdint.h>

/* A line of the table. Everything goes by id, so a line this build has no style or progression for is
 * passed over. */
typedef struct title_line {
    uint8_t     engine; /* sc_engine_id */
    const char *style;
    int         feel;   /* its number in the style, as sc_render --list has it */
    const char *prog;   /* sc_render --list-progs STYLE */
    int         tempo;  /* 0 = the progression's own */
} title_line;

typedef struct title_loop {
    int   style, feel, prog; /* numbers of this build; prog as in chord_edit.h */
    float tempo;             /* 0 = the demo's */
} title_loop;

const title_line *title_lines(int *count);
/* 0: this build does not have it. */
int  title_line_find(const title_line *line, title_loop *out);

/* One loop for each engine, from these lines. Two chips get the same style only when a list has nothing
 * else. A chip without a line that can be played gets the opening of the ready style. */
void title_loops_draw(const title_line *line, int count, uint32_t seed, title_loop out[SC_ENGINE_COUNT]);

/* The band that plays a loop: a new song of the app's own, as START has it. */
typedef struct title_band {
    band_state band;
    chord_edit chords;
    follow     follow; /* the song is still the app's: another style brings its own chords */
    sc_song    song;   /* compiled */
} title_band;
void title_band_make(const title_loop *l, int engine, int lineup, title_band *out);

#endif /* SC_TITLE_LOOPS_H */
