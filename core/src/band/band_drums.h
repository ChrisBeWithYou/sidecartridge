/* sidecartridge core: the drummer, a pure note generator.
 *
 * A groove from the band tables plus a loop position gives drum notes. Every choice
 * (overlay, velocity and timing variation) is a hash of the seed and the position, so
 * the same position always gives the same notes: there is no state to reset or carry.
 *
 * A drum note is an sc_note whose `pitch` is an sc_band_drum_voice. Integer only, no
 * allocation, work bounded by the span asked for (clamped to the loop). */
#ifndef SC_BAND_DRUMS_H
#define SC_BAND_DRUMS_H

#include "band_tables.h"
#include "sc/sc.h"

/* Most notes one call returns per 16th step (240 ticks, starting anywhere). A lane is
 * never denser than 16ths, so this is one note per lane sounding in a bar: the busiest
 * bar has six (a tom fill's lanes; a groove has at most four, plus an overlay lane and
 * the crash that ends a fill). */
#define SC_BAND_DRUM_MAX_PER_STEP 8

#define SC_BAND_DRUM_FILL_EVERY 8   /* bars between fills when the groove names none */

/* sc_band_drummer.flags */
enum {
    /* A fill in the last bar of the loop puts its crash on the loop's first beat. The
     * crash is then there in every cycle, the first included. Off: that crash is dropped. */
    SC_BAND_DRUMS_CRASH_WRAP = 1 << 0
};

/* Zero is a valid default for every field except loop_ticks. */
typedef struct sc_band_drummer {
    int64_t  loop_ticks;   /* clamped to SC_MAX_LOOP_BARS bars of 4/4 */
    uint32_t seed;
    int16_t  snare_us;     /* constant lean, + late (see sc_band_drums_set_lean) */
    int16_t  xstick_us;
    uint8_t  groove;       /* sc_band_drum_id; out of range (SC_BAND_NONE) plays nothing */
    uint8_t  seat;         /* copied to the notes and part of every hash */
    uint8_t  human_pct;    /* velocity and timing variation: 0 none, 100 a live player,
                              about 20 a drum machine; values above 100 count as 100 */
    uint8_t  overlay_pin;  /* 0 = the drummer picks an overlay per bar, k >= 1 = always
                              overlay k - 1 */
    uint8_t  flags;        /* SC_BAND_DRUMS_* */
} sc_band_drummer;

/* Hits changed for one take (band_takes.h), per loop bar. All zero: none. */
#define SC_BAND_DRUM_EDITS 4
typedef struct sc_band_drum_edit {
    uint8_t at;    /* 0 = unused, else 48ths of a bar + 1 */
    uint8_t voice; /* sc_band_drum_voice */
    uint8_t hit;   /* sc_band_drum_hit played there in place of what the bar has; 0 rests */
} sc_band_drum_edit;
typedef struct sc_band_drum_edits {
    sc_band_drum_edit bar[SC_MAX_LOOP_BARS][SC_BAND_DRUM_EDITS];
} sc_band_drum_edits;

/* Writes the notes whose nominal tick lies in [from, to), measured from the loop start,
 * ordered by tick and then by lane. Ticks outside the loop give nothing. Consecutive
 * spans give exactly the notes of one call over the joined span. offset_frames is 0.
 * length_ticks matters for the open hat only (it reaches to the next hat hit); the other
 * voices are one-shots with a nominal length. Returns the count; stops at `max`. */
int sc_band_drums_notes(const sc_band_drummer *d, int64_t from, int64_t to, sc_note *out,
                        int max);

/* The same with a take's edits (NULL: none); edited hits come last on their tick. */
int sc_band_drums_notes_edited(const sc_band_drummer *d, const sc_band_drum_edits *edits,
                               int64_t from, int64_t to, sc_note *out, int max);

/* A fill on demand, to `end` (a beat, a bar line or the loop end), its first 16th at `first`.
 * Writes the hits whose tick lies in [from, end), unswung. The drummer picks among fills of
 * his kind that are one beat, half a bar or a bar long, the shortest that reaches back to
 * `first`, and plays the end of it: the pick is a hash of the seed, the bar and `first`.
 * `energy` 0..2: without ghost notes and softer, as written, louder with kicks on the beats.
 * Works for any groove, also one that takes no fills. */
int sc_band_drums_live_fill(const sc_band_drummer *d, int64_t from, int64_t first, int64_t end,
                            int energy, sc_note *out, int max);
/* The hits a fill lands on at `tick`: kick for energy 0 and inside a bar, crash for 1, both for
 * 2. Not to be moved by any feel. At most 2. */
int sc_band_drums_landing(const sc_band_drummer *d, int64_t tick, bool bar_line, int energy,
                          sc_note *out);

/* True if the groove's ticks may be swing-warped. False for grooves already written on a
 * triplet grid, fills included. */
bool sc_band_drums_swings(int groove);

/* Copies a style's snare and cross-stick lean into the drummer (0 if the style has none). */
void sc_band_drums_set_lean(sc_band_drummer *d, int style);

/* Timing offset of one of this drummer's notes in microseconds: lean plus bounded
 * variation. Never negative on an anchor note (the loop's first beat). Call it with the
 * note's unwarped tick. */
int32_t sc_band_drums_offset_us(const sc_band_drummer *d, const sc_note *n);

/* Sets offset_frames on the notes from sc_band_drums_offset_us. Call before swinging. */
void sc_band_drums_apply_timing(const sc_band_drummer *d, sc_note *notes, int count,
                                uint32_t sample_rate);

/* True if this loop bar is a fill. Only a whole bar inside the loop can be one. */
bool sc_band_drums_is_fill(const sc_band_drummer *d, int bar);

/* Overlay index for this loop bar (0 = the empty one, also for grooves without any).
 * Neighbouring bars differ, the last and first bar of the loop included. */
int sc_band_drums_overlay(const sc_band_drummer *d, int bar);

/* Ticks an open hat at `pattern_tick` rings: to the next open, closed or pedal hat of the
 * groove, which wraps on its own length; at most one bar. */
int32_t sc_band_drums_open_hat_ticks(const sc_band_drum_groove *g, int64_t pattern_tick);

#endif /* SC_BAND_DRUMS_H */
