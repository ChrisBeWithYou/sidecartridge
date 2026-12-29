/* sidecartridge core: touch, how a player's hands sit against the grid.
 *
 * A seat that is played loose (sc_feel.loose_ms above 0) is not random: the player has habits
 * and drifts. Every offset is
 *
 *   lean + habit + drift + rest, kept inside the limits of the limb,
 *
 *   lean   constant, sc_feel.timing_ms; on drums the backbeat has it, ghost notes and the hats
 *          have their own (ghost_ms, hat_ms), and the kick and a timeline have none
 *   habit  the same in every bar: a hash of the take, the seat, the limb and the place in the bar
 *   drift  one slow line for the whole seat, knots every two beats, closed over the loop end
 *   rest   a small part of its own for every hit
 *
 * Drift and rest grow with the length of a beat (0.7 to 1.3 times), but not for the kick and the
 * bass. A lean is at most 12 % of a 16th. A pitched seat that drags (sc_feel.drag_hi_ms) has another
 * lean in every bar, up to 45 % of a 16th, is never early, and is as loose on a chip as on any engine.
 *
 * What a sampler has to lock to stays put: tick 0 of the loop is exactly on the grid for every
 * seat, the kick stays within 1.5 ms, the bass within 8. How far a seat strays also depends on its
 * sound engine: a chip sounds right tight.
 *
 * Touch only sets frame offsets, from ticks that are not swung yet; swing only moves ticks.
 * Pure functions, integer only. */
#ifndef SC_BAND_TOUCH_H
#define SC_BAND_TOUCH_H

#include "band_drums.h"
#include "sc/sc.h"

typedef enum {
    SC_BAND_LIMB_KICK = 0, /* and the crash, which is struck with it */
    SC_BAND_LIMB_BACKBEAT, /* snare and cross-stick strokes */
    SC_BAND_LIMB_GHOST,    /* their ghost notes */
    SC_BAND_LIMB_CYMBAL,   /* hats and ride */
    SC_BAND_LIMB_TOM,
    SC_BAND_LIMB_CLAVE,    /* a timeline: a clave on the cross-stick, a bell on the hat or ride */
    SC_BAND_LIMB_BASS,
    SC_BAND_LIMB_CHORDS,
    SC_BAND_LIMB_SECTION,
    SC_BAND_LIMB_COUNT
} sc_band_limb;

/* Microseconds, + late. `vary` is the peak of habit, drift and rest together for a drummer at
 * 100 BPM (a pitched seat has its own, loose_ms). lo and hi hold for everything but a lean the song states,
 * which is played as stated. */
typedef struct sc_band_limb_limits { int32_t vary, lo, hi; } sc_band_limb_limits;
extern const sc_band_limb_limits sc_band_limbs[SC_BAND_LIMB_COUNT];

#define SC_BAND_BASS_BAR_US 4000 /* the bass on a bar line */
#define SC_BAND_UNISON_US   4000 /* most a backbeat is off a kick on the same tick */

typedef struct sc_band_touch {
    uint32_t seed;
    int32_t  total;      /* loop ticks */
    int32_t  lean_us;
    int32_t  ghost_us, hat_us; /* drums: leans of the ghost notes and of the hats and ride */
    int32_t  vary_us;    /* pitched seats */
    int32_t  hi_us;      /* the latest a pitched seat plays, strum included */
    int32_t  drag_lo_us, drag_hi_us; /* a drag drawn for every bar, in place of the lean; 0, 0 = none */
    int32_t  strum_us;
    int32_t  bpm_milli;
    int32_t  slow_pct;   /* drift and rest at this tempo, 70..130 */
    uint8_t  seat;
    uint8_t  limb;       /* pitched seats */
    uint8_t  human_pct;  /* drums: share of the limbs' variation, engine included */
    uint8_t  strum_dir;  /* sc_strum_dir */
    uint8_t  accent_pct; /* drums: depth of the hat and ride accents */
    uint8_t  hat_grid, ride_grid; /* drums: 1 quarters, 2 8ths, 3 triplets, 4 16ths; 0 none */
    uint8_t  clave, bell; /* drums: the cross-stick, or the hat and ride, carry a timeline */
    uint8_t  swung;
    uint8_t  shaker_grid; /* as hat_grid */
} sc_band_touch;

/* For a chords, bass, section or drums seat of a song. */
void sc_band_touch_build(sc_band_touch *t, const sc_song *song, int seat);

/* Share of a seat's variation its engine plays, in percent. */
int sc_band_touch_engine_pct(uint8_t engine);

/* The slow line at a loop tick, -1000..1000. 0 at tick 0 and continuous everywhere, the loop end
 * included. */
int32_t sc_band_touch_drift(const sc_band_touch *t, int64_t tick);

/* Sets offset_frames on the notes of a pitched seat, strum included, and shortens a held note that
 * would otherwise reach over the next chord. Ticks must not be swung yet. */
void sc_band_touch_notes(const sc_band_touch *t, sc_note *notes, int count, uint32_t sample_rate);

/* The same for drum notes in tick order, all notes of a tick together. `edits` as for
 * sc_band_drums_notes_edited(); `fill`: they are a fill on demand. Fills have no lean. */
void sc_band_touch_drums(const sc_band_touch *t, const sc_band_drummer *d,
                         const sc_band_drum_edits *edits, bool fill, sc_note *notes, int count,
                         uint32_t sample_rate);

/* The pulse of closed hats and ride: beats over off-beats over the 16ths between them, on the
 * grid the groove's own lane has. Written accents and ghost notes stay. Scales velocity. */
void sc_band_touch_accents(const sc_band_touch *t, sc_note *notes, int count);

#endif /* SC_BAND_TOUCH_H */
