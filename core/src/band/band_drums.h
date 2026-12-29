/* sidecartridge core: the drummer, a pure note generator.
 *
 * A groove from the band tables plus a loop position gives drum notes. Every choice
 * (overlay, velocity variation) is a hash of the seed and the position, so
 * the same position always gives the same notes: there is no state to reset or carry.
 *
 * Density changes who plays, not only how loud: every hit of a groove names the first tier it is
 * in, so a sparse drummer leaves strokes out and a full one adds some.
 *
 * A drum note is an sc_note whose `pitch` is an sc_band_drum_voice. Integer only, no
 * allocation, work bounded by the span asked for (clamped to the loop). */
#ifndef SC_BAND_DRUMS_H
#define SC_BAND_DRUMS_H

#include "band_tables.h"
#include "sc/sc.h"

/* Most notes one call returns per 16th step (240 ticks, starting anywhere). A lane is
 * never denser than 16ths, so this is one note per lane sounding in a bar: a crash, at most four
 * strokes of the drummer and at most three of the percussion (the generator checks both). */
#define SC_BAND_DRUM_MAX_PER_STEP 8

#define SC_BAND_DRUM_FILL_EVERY 8   /* bars between fills when the groove names none */

/* sc_band_drummer.flags */
enum {
    /* A fill in the last bar of the loop puts its crash on the loop's first beat. The
     * crash is then there in every cycle, the first included. Off: that crash is dropped. */
    SC_BAND_DRUMS_CRASH_WRAP = 1 << 0,
    /* Fills written for the groove (sc_band_groove_fills), where it has some, in place of the general
     * ones: by himself, at the end of a phrase and on demand. How often is then said per density. */
    SC_BAND_DRUMS_OWN_FILLS = 1 << 1
};

/* Zero is a valid default for every field except loop_ticks. */
typedef struct sc_band_drummer {
    int64_t  loop_ticks;   /* clamped to SC_MAX_LOOP_BARS bars of 4/4 */
    uint32_t seed;
    uint8_t  groove;       /* sc_band_drum_id; out of range (SC_BAND_NONE) plays nothing */
    uint8_t  seat;         /* copied to the notes and part of every hash */
    uint8_t  human_pct;    /* velocity variation: 0 none, 100 a live player,
                              about 20 a drum machine; values above 100 count as 100 */
    uint8_t  overlay_pin;  /* 0 = the drummer picks an overlay per bar, k >= 1 = always
                              overlay k - 1 */
    uint8_t  flags;        /* SC_BAND_DRUMS_* */
    uint8_t  density;      /* 0 = the groove as written, k >= 1 = sc_band_tier k - 1 */
} sc_band_drummer;

/* The density tier a seat's sc_feel.busy stands for. A bare seat starts from the sparse one
 * (band_bare.h). */
static inline int sc_band_tier_of_busy(uint8_t busy)
{
    return busy < 34 || busy == SC_BUSY_BARE ? SC_BAND_TIER_SPARSE
         : busy < 34 ? SC_BAND_TIER_SPARSE : busy < 67 ? SC_BAND_TIER_GROOVE : SC_BAND_TIER_FULL;
}
static inline int sc_band_drummer_tier(const sc_band_drummer *d)
{
    return d->density == 0 || d->density > SC_BAND_TIER_COUNT ? SC_BAND_TIER_GROOVE
                                                              : d->density - 1;
}

/* The hit of a lane (an index into sc_band_drum_lanes) at a step in a density tier, a rest
 * where the tier leaves it out. Every reader of the grooves goes through this. */
static inline uint8_t sc_band_drum_lane_hit(int lane, int step, int tier)
{
    const uint8_t s = sc_band_drum_steps[sc_band_drum_lanes[lane].offset + step];
    return (sc_band_drum_lane_tiers[lane] >> tier & 1) && sc_band_drum_step_from(s) <= tier
               ? sc_band_drum_step_hit(s) : (uint8_t)SC_BAND_HIT_REST;
}
/* The same with its roll above the hit, as in sc_band_drum_edit.hit. */
static inline uint8_t sc_band_drum_lane_stroke(int lane, int step, int tier)
{
    const uint8_t hit = sc_band_drum_lane_hit(lane, step, tier);
    return hit ? (uint8_t)(hit | sc_band_drum_rolls[sc_band_drum_lanes[lane].offset + step] << 3) : hit;
}
/* True if a lane plays at all in a tier, and if any lane of the groove has this voice there. */
bool sc_band_drum_lane_plays(int lane, int tier);
bool sc_band_drum_voice_plays(const sc_band_drum_groove *g, int tier, uint8_t voice);
/* The hit a groove has for a voice at a slot (48 to a bar) of its own bars, as sc_band_drum_hit. */
uint8_t sc_band_drum_voice_hit(const sc_band_drum_groove *g, int tier, uint8_t voice, int slot);
uint8_t sc_band_drum_voice_stroke(const sc_band_drum_groove *g, int tier, uint8_t voice, int slot);

/* What the form of the loop and the take change (band_takes.h), per loop bar. All zero: nothing. */
#define SC_BAND_DRUM_EDITS 6
typedef struct sc_band_drum_edit {
    uint8_t at;    /* 0 = unused, else 48ths of a bar + 1 */
    uint8_t voice; /* sc_band_drum_voice */
    uint8_t hit;   /* sc_band_drum_hit played there in place of what the bar has; 0 rests.
                      From bit 3 on: its roll, on the steps of the groove */
} sc_band_drum_edit;
typedef struct sc_band_drum_edits {
    sc_band_drum_edit bar[SC_MAX_LOOP_BARS][SC_BAND_DRUM_EDITS];
    uint8_t turn[SC_MAX_LOOP_BARS]; /* k >= 1: fill k - 1 of one beat takes the bar's last beat. For a
                                       drummer with fills of his own (sc_band_drums_own): fill k - 1 of his
                                       groove's list ends this bar, a turn or an automatic one */
    uint8_t like[SC_MAX_LOOP_BARS]; /* phrased: this bar takes the overlay of that one */
    uint8_t phrased;                /* the loop has a form. A crash is then the end of a fill:
                                       one written into the groove is left out */
} sc_band_drum_edits;
#define SC_BAND_DRUM_TURNS 2        /* fills of one beat a groove can choose from */

/* Writes the notes whose nominal tick lies in [from, to), measured from the loop start,
 * ordered by tick and then by lane. Ticks outside the loop give nothing. Consecutive
 * spans give exactly the notes of one call over the joined span. offset_frames is 0.
 * length_ticks matters for the open hat only (it reaches to the next hat hit); the other
 * voices are one-shots with a nominal length. Returns the count; stops at `max`.
 * A roll comes as one note, as long as the whole of it, with the roll in sc_note.roll:
 * whatever happens to a stroke (accent, feel, swing) happens to all of it. sc_band_drums_unroll()
 * then writes its hits out. */
int sc_band_drums_notes(const sc_band_drummer *d, int64_t from, int64_t to, sc_note *out,
                        int max);

/* The same with edits (NULL: the groove as written); edited hits come last on their tick. */
int sc_band_drums_notes_edited(const sc_band_drummer *d, const sc_band_drum_edits *edits,
                               int64_t from, int64_t to, sc_note *out, int max);

/* Puts the hits of every roll in place of its note, right after one another: even to the tick, all
 * with the note's offset. Those that start past the span asked for are there too. Returns the new
 * count; without room for all, hits inside rolls are left out, never a stroke of its own. At most
 * SC_BAND_DRUM_MAX_PER_STEP * 3 notes come in. */
int sc_band_drums_unroll(sc_note *notes, int count, uint32_t sample_rate, int max);

/* A flam is unrolled into the hit, where it was, and behind it in the list its soft stroke: on the same
 * tick, SC_BAND_FLAM_MS earlier by its offset, with the flam left in sc_note.roll. On loop tick 0 it is
 * the hit alone. */
#define SC_BAND_FLAM_MS 25
static inline int32_t sc_band_flam_frames(uint32_t sample_rate)
{
    return (int32_t)(sample_rate * SC_BAND_FLAM_MS / 1000u);
}
static inline bool sc_band_is_flam(uint8_t roll) { return (roll & 7u) == SC_BAND_ROLL_FLAM; }

/* One hit as this drummer plays it: the level of the hit and of its lane, and his variation. */
void sc_band_drums_note(const sc_band_drummer *d, int64_t tick, uint8_t voice, uint8_t hit,
                        uint8_t lane_pct, sc_note *out);

/* A fill, of any kind, is the drummer's: hand percussion (SC_BAND_IS_PERC) plays on through it.
 *
 * A fill on demand, to `end` (a beat, a bar line or the loop end), its first 16th at `first`.
 * Writes the hits whose tick lies in [from, end), unswung. The drummer picks among fills of
 * his kind that are one beat, half a bar or a bar long, the shortest that reaches back to
 * `first`, and plays the end of it: the pick is a hash of the seed, the bar and `first`.
 * `energy` 0..2: without ghost notes and softer, as written, louder with kicks on the beats.
 * Works for any groove, also one that takes no fills.
 * One with fills of its own for this plays those, by the same rule; softer and louder as they say
 * (nothing is left out), and kicks are added only to one that has some. Its rolls come as one note
 * each, those that began up to two 16ths before `from` too: whoever writes them out leaves out
 * the hits that are gone by. */
int sc_band_drums_live_fill(const sc_band_drummer *d, int64_t from, int64_t first, int64_t end,
                            int energy, sc_note *out, int max);
/* What that fill leaves alone: a bit per voice of the groove that plays on until it lands. */
typedef struct sc_band_press {
    bool     own;   /* it is one of the groove's own */
    uint16_t keeps;
} sc_band_press;
sc_band_press sc_band_drums_press(const sc_band_drummer *d, int64_t first, int64_t end, int energy);
/* The hits a fill lands on at `tick`: kick for energy 0 and inside a bar, crash for 1, both for
 * 2. Not to be moved by any feel. At most 2. */
int sc_band_drums_landing(const sc_band_drummer *d, int64_t tick, bool bar_line, int energy,
                          sc_note *out);

/* True if the groove's ticks may be swing-warped. False for grooves already written on a
 * triplet grid, fills included. */
bool sc_band_drums_swings(int groove);

/* True if the drummer has fills written for his groove and is to play them. */
bool sc_band_drums_own(const sc_band_drummer *d);
/* The own fill that ends this bar, as sc_band_drum_edits.turn holds it, 0 if there is none: the automatic
 * one, or the one of a beat at the end of a phrase. The home take has the first of its groove's list, and
 * the next one each time in the loop; another take starts elsewhere in the list, and keeps to one turn. */
uint8_t sc_band_drums_own_pick(const sc_band_drummer *d, int bar, bool turn);

/* True if this loop bar ends on an automatic fill, or is all of it. Only a whole bar inside the loop
 * can. */
bool sc_band_drums_is_fill(const sc_band_drummer *d, int bar);
/* True if this loop tick lies in one of the general fills, one of a beat included. The hits of a fill
 * written for the groove are known by SC_NOTE_FILL: a limb may play on beside them. */
bool sc_band_drums_in_fill(const sc_band_drummer *d, const sc_band_drum_edits *edits, int64_t tick);
/* True if the groove may end a phrase on a general fill of one beat (sc_band_drum_edits.turn). A two-bar
 * groove and one that takes no fills never do. */
bool sc_band_drums_turns(int groove);

/* Overlay index for this loop bar (0 = the empty one, also for grooves without any).
 * Neighbouring bars differ, the last and first bar of the loop included. */
int sc_band_drums_overlay(const sc_band_drummer *d, int bar);

/* Ticks an open hat at `pattern_tick` rings: to the next open, closed or pedal hat of the
 * groove in this tier, which wraps on its own length; at most one bar. */
int32_t sc_band_drums_open_hat_ticks(const sc_band_drum_groove *g, int tier, int64_t pattern_tick);

#endif /* SC_BAND_DRUMS_H */
