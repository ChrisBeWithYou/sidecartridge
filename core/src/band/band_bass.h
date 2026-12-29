/* sidecartridge core: the bass player.
 *
 * Per song, sc_band_bass_plan_build() writes every note of the loop into a fixed-size
 * plan (all whole-loop passes and random draws happen there). Per step,
 * sc_band_bass_plan_notes() is a lookup. Integer only, no allocation, bounded loops.
 *
 * Windows are cut into segments at bar lines, so a chord held for several bars is
 * played as a repeated one-bar chord: figures restart each bar and the generated lines
 * keep moving.
 *
 * Pushed chords: the pattern grid stays on the nominal slot. Only the first note moves
 * to the early start, and it is tied over to where it would have ended. */
#ifndef SC_BAND_BASS_H
#define SC_BAND_BASS_H

#include "band_rng.h"
#include "band_timeline.h"

#define SC_BAND_BASS_MAX_SEGS  (SC_MAX_LOOP_BARS + SC_MAX_CHORDS)
#define SC_BAND_BASS_MAX_NOTES (SC_MAX_LOOP_BARS * 16) /* a note on every 16th */
#define SC_BAND_BASS_MAX_BEATS 4                       /* of one segment */

/* One chord inside one bar. */
typedef struct sc_band_bass_seg {
    int32_t  grid;     /* nominal start: step 0 or beat 1 falls here */
    int32_t  start;    /* sounding start, <= grid; negative when chord 0 is pushed
                          across the loop seam */
    int32_t  end;      /* sounding end, > grid */
    uint16_t iv_mask;  /* bit i: interval i above the root is a chord tone */
    uint8_t  root_pc;
} sc_band_bass_seg;

typedef struct sc_band_bass_note {
    int32_t  tick;
    int32_t  length;
    uint8_t  pitch;
    uint8_t  tier;     /* 0 ghost, 1 normal, 2 accent: index of sc_band_vel_tier_pct */
    uint8_t  hold;     /* SC_BAND_B_TIE, SC_BAND_B_TONIC and SC_BAND_B_FIFTH of its step */
    int8_t   slide;    /* where it starts, in semitones from its pitch; while the line is being
                          made SC_BAND_SLIDE_PREV stands for the note before */
    uint8_t  slide_len; /* how long it takes from there, in quarters of a 16th; 0 = no slide */
    uint8_t  joins;    /* 1: it slides from the note before; 2: the next one does so from it; 3: both */
} sc_band_bass_note;

typedef struct sc_band_bass_plan {
    int32_t count;
    sc_band_bass_note note[SC_BAND_BASS_MAX_NOTES]; /* by tick, all in the loop; not set from `count` on */
} sc_band_bass_plan;

/* ---- Register helpers (MIDI notes, limits from sc_band_bass_range) -------- */

/* Chord root in the figure's root window: at or above the floor, and low enough that
 * root + max_iv stays under the ceiling where an octave down allows it. */
int sc_band_bass_root(int pc, int max_iv);
/* Octave of `pc` nearest to `ref` (a tritone goes up), folded into the range. */
int sc_band_bass_nearest(int pc, int ref);
/* Folds a note into the range by octaves. */
int sc_band_bass_clamp(int note);

/* ---- Generators ------------------------------------------------------------
 * Each returns the number of notes written (at most `max`). Ticks may be negative for
 * a first segment that starts before the loop. */

/* Cuts the timeline into segments in musical order. Returns the count. */
int sc_band_bass_segments(const sc_band_timeline *tl, const sc_harmony_frame *frames,
                          sc_band_bass_seg out[SC_BAND_BASS_MAX_SEGS]);

/* Pattern figure (sc_band_bass_id) over one segment. `first_step` is the figure step
 * that falls on seg->grid: 0, or the start of the second bar of a two-bar figure. On a grid between
 * the beats the steps of a triplet figure after the first go to the triplets of the bar
 * (sc_band_on_triplet), and one that would come to the end of the segment is left out; but the last
 * step of a bar, which leads into the next, takes the triplet before if that one is free. */
int sc_band_bass_pattern(uint8_t figure, const sc_band_bass_seg *seg, int first_step,
                         sc_band_bass_note *out, int max);

/* Walking line. Draws: one per segment that repeats the previous chord, then one per
 * segment of two beats or more. At most SC_BAND_BASS_MAX_SEGS segments are read. */
int sc_band_bass_walk(const sc_band_bass_seg *seg, int count, sc_band_rng *rng,
                      sc_band_bass_note *out, int max);

/* Syncopated chord-tone counter-line on 8ths. Draws: three per segment of four beats,
 * one per segment of two or three. */
int sc_band_bass_counterline(const sc_band_bass_seg *seg, int count, sc_band_rng *rng,
                             sc_band_bass_note *out, int max);

/* ---- Plan ------------------------------------------------------------------ */

/* Fills the plan for a figure of either kind. The same arguments always give the same
 * plan. An unknown figure gives an empty plan. */
void sc_band_bass_plan_build(sc_band_bass_plan *plan, const sc_band_timeline *tl,
                             const sc_harmony_frame *frames, uint8_t figure, uint32_t seed);

/* A tied note is held to the next note of the line, and that one is not struck when it is the same
 * pitch, tied too: a held bass is one note as long as nothing changes, over bar lines and over chords.
 * The loop is not tied to itself: what is held at its end is let go there and struck again at the start. */
void sc_band_bass_tie(sc_band_bass_plan *plan, const sc_band_timeline *tl);

/* The last thing done to a line: slides that start at the note before get to know where that is. The first
 * note of the loop comes after the last. The note before is held up to a slide that follows within a 16th
 * of its end; where nothing has sounded for more than a beat there is no slide. */
void sc_band_bass_join(sc_band_bass_plan *plan, int32_t total_ticks);

/* Notes whose nominal tick lies in [from, to). Swing and feel are not applied: offsets
 * are 0. Velocity is set from the tier, accent is the tier, the seat is left at 0. */
int sc_band_bass_plan_notes(const sc_band_bass_plan *plan, int64_t from, int64_t to,
                            sc_note *out, int max);

#endif /* SC_BAND_BASS_H */
