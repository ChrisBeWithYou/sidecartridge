/* sidecartridge core: the band plan, one song worked out for every seat.
 *
 * Built once when a song is adopted (audio thread: bounded, integer, no allocation), then
 * read once per seat and 16th step. It holds everything that needs the whole loop: chord
 * windows, voicings led from chord to chord, bass lines, comp variants, the drummer.
 *
 * Capacities: every seat has its own voicings, so seats may differ in richness and
 * template. At most SC_BAND_MAX_BASS_PLANS different bass lines exist at once: bass seats
 * with the same figure and take seed share one, and seats past the limit play the first. */
#ifndef SC_BAND_PLAN_H
#define SC_BAND_PLAN_H

#include "band_bare.h"
#include "band_bass.h"
#include "band_comp.h"
#include "band_drums.h"
#include "band_dynamics.h"
#include "band_takes.h"
#include "band_timeline.h"
#include "band_touch.h"
#include "band_voicing.h"
#include "sc_harmony.h"

#define SC_BAND_MAX_BASS_PLANS 2

typedef enum {
    SC_BAND_PLAY_PLACEHOLDER = 0, /* sc_harmony_notes() */
    SC_BAND_PLAY_COMP,
    SC_BAND_PLAY_BASS,
    SC_BAND_PLAY_DRUMS,
    SC_BAND_PLAY_PAD,
    SC_BAND_PLAY_BARE_DRUMS,
    SC_BAND_PLAY_HOLD, /* chords of the bare band: struck once each */
    SC_BAND_PLAY_REST
} sc_band_play;

typedef struct sc_band_seat_plan {
    uint8_t play;       /* sc_band_play */
    uint8_t index;      /* comp pattern, or index into sc_band_plan.bass */
    uint8_t keys;       /* the voicing is played for shell hits too: the keys one, or a block */
    uint8_t vel_pct;    /* velocity scale of the density tier (sc_feel.busy) */
    uint8_t varied;     /* not the home take: some voicings are turned over */
    uint8_t second;     /* comp: the second part, on an arp seat; its hits are notes of its voicing */
    int8_t  shift;      /* comp: semitones every hit is moved by (sc_band_comp_pattern.octave) */
    uint8_t drone;      /* pad: this note under it for the whole loop, 0 = none */
    uint32_t turned;    /* comp: slots whose shells are turned over */
    uint8_t variant[SC_MAX_LOOP_BARS];      /* comp */
    sc_band_voicing voicing[SC_MAX_CHORDS]; /* comp and pad: notes per chord slot */
    sc_band_drummer drummer;                /* drums */
    union {
        sc_band_comp_edits comp;
        sc_band_drum_edits drums;
        sc_band_bare_drums bare;
    } take;                                 /* the form of the loop and what this take changes */
    sc_band_touch touch;
    sc_band_dynamics dynamics; /* every pitched player: how hard each note is struck */
    uint8_t arps;           /* the part is one for the fast chip arpeggio: chords come from one voice */
} sc_band_seat_plan;

typedef struct sc_band_plan {
    sc_harmony_plan   placeholder;
    sc_band_timeline  tl;
    sc_band_seat_plan seat[SC_MAX_SEATS];
    sc_band_bass_plan bass[SC_BAND_MAX_BASS_PLANS]; /* not set from bass_count on: they are most of it */
    uint32_t bass_seed[SC_BAND_MAX_BASS_PLANS];
    uint8_t  bass_figure[SC_BAND_MAX_BASS_PLANS];
    uint8_t  bass_bare[SC_BAND_MAX_BASS_PLANS];
    uint8_t  bass_count;
    uint8_t  lift;        /* a bass seat plays: chords stay clear of its register */
    int32_t  min_length;  /* shortest comp hit in ticks: 60 ms at the song's tempo */
    int32_t  swing;       /* per-mille */
} sc_band_plan;

/* The song's frames must be compiled. */
void sc_band_plan_build(sc_band_plan *plan, const sc_song *song);

/* The same plan, to the note, for a song with one chord all through, a bar each and no pushes: a chord
 * held over the loop (sc_hold.c). It is made while the band plays, so it costs little and nearly the same
 * for any length of loop: only bars that differ are worked out, by their place in the form, and the
 * others are copies. Drums and lead seats are left out, and so is `placeholder` where nobody reads it. */
void sc_band_plan_build_same(sc_band_plan *plan, const sc_song *song);

/* Fits a bass figure's interval (0..12 semitones above the root) to a chord, read as a role:
 * third, fifth, sixth and seventh become the chord's own, 1, 2, 5 and 6 go to the chord
 * scale, and an avoid note on a strong position goes to the nearest chord tone. A stated
 * chord tone (tensions aside) comes back unchanged. */
int sc_band_fit_interval(const sc_harmony_frame *f, int iv, bool strong);

/* Notes seat `seat` starts in [from, to), feel included: swung ticks, velocity, offsets.
 * Not for a seat that plays the placeholder. Returns the count. */
int sc_band_seat_notes(const sc_band_plan *plan, const sc_song *song, int seat, int64_t from,
                       int64_t to, uint32_t sample_rate, sc_note *out, int max);

/* The notes of a comp or pad seat on a chord, as a full hit plays them. */
void sc_band_seat_voicing(const sc_band_plan *plan, int seat, int slot, sc_band_voicing *out);

/* Whether a seat has notes that outlast their chord or bar without being struck again: a tied bass, a
 * pad with a drone. When a song comes in at a bar line these may have to be let go and struck there. */
bool sc_band_holds(const sc_band_plan *plan, int seat);
/* What a bass or pad seat has sounding across `tick`, struck before it: as notes that start there. For a
 * plan of this song. Returns the count. */
int sc_band_held_over(const sc_band_plan *plan, const sc_song *song, int seat, int64_t tick,
                      sc_note *out, int max);
/* The bass is a pedal: it stays on one note of the key under any chord without a bass of its own. */
bool sc_band_bass_is_pedal(const sc_band_plan *plan, int seat);

/* What a chords, section or bass seat strikes at `tick`, on a beat, because the chord changes there while
 * its part has nothing: its voicing or root, held to its next own note or the end of the chord. Not
 * swung, else as its other notes. Placeholders included. Returns the count. */
int sc_band_strike(const sc_band_plan *plan, const sc_song *song, int seat, int64_t tick,
                   uint32_t sample_rate, sc_note *out, int max);

/* A fill on demand by the drummer on seat `seat`, read from the song alone (no plan). Loop
 * ticks: the hits written from `from` on, the fill's first 16th at `first`, landing at `end`.
 * The hits come back swung and with their offsets, rolls written out, in any order of time; the landing comes
 * last, its tick exactly `end`. Returns the count. */
int sc_band_live_fill(const sc_song *song, int seat, int64_t from, int64_t first, int64_t end,
                      bool bar_line, int energy, uint32_t sample_rate, sc_note *out, int max);
/* What of the groove plays on through that fill. */
sc_band_press sc_band_live_press(const sc_song *song, int seat, int64_t first, int64_t end, int energy);
/* Where a chord that starts at a tick is played, swing included. */
int64_t sc_band_song_tick(const sc_song *song, int64_t tick);
/* Where a tick of that drummer is played, swing included. */
int64_t sc_band_live_tick(const sc_song *song, int seat, int64_t tick);

#endif /* SC_BAND_PLAN_H */
