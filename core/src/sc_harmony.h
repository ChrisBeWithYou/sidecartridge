/* sidecartridge core: harmony bus, milestone 1 placeholder.
 *
 * Turns each chord into notes for the chords, bass and arp roles. The voicing and
 * pattern logic here is deliberately simple and will be replaced; the rest of the
 * engine only depends on the two functions below.
 */
#ifndef SC_HARMONY_H
#define SC_HARMONY_H

#include "sc/sc.h"

typedef struct sc_harmony_plan {
    uint8_t voicing[SC_MAX_CHORDS][SC_MAX_CHORD_NOTES]; /* MIDI, low to high */
    uint8_t voice_count[SC_MAX_CHORDS];
    uint8_t bass_root[SC_MAX_CHORDS];
    uint8_t bass_fifth[SC_MAX_CHORDS];
} sc_harmony_plan;

/* Precomputes voicings for every chord of the song in loop order from its compiled
 * frames (song->frames). Bounded work, no allocation; called when a song is adopted. */
void sc_harmony_plan_build(sc_harmony_plan *plan, const sc_song *song);
/* The same when all chords and their frames are alike. */
void sc_harmony_plan_build_same(sc_harmony_plan *plan, const sc_song *song);

/* Writes the notes a seat of `role` plays for chord `idx` whose nominal tick lies in
 * [from, to). Ticks are measured from the loop start; the chord occupies
 * [chord_start, chord_start + chord_len). Feel is not applied here: offsets are
 * zero and velocity is left at 0 for the feel to fill. Returns the note count. */
int sc_harmony_notes(const sc_harmony_plan *plan, const sc_song *song, int idx,
                     int64_t chord_start, int64_t chord_len, uint8_t role,
                     int64_t from, int64_t to, sc_note *out, int max);

#endif /* SC_HARMONY_H */
