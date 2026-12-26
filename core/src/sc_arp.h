/* The fast chip arpeggio: one voice runs through the notes of a chord, fifty or sixty of them a second,
 * so that a single channel is heard as the whole chord.
 *
 * Who does what:
 *  - Whoever knows the chord folds it into one note: the band for a part that asks for it
 *    (SC_BAND_T_ARP), the sequencer for a seat whose instrument is SC_VOICE_ARP_CHORD. What is
 *    carried from there on is sc_arp: semitones above the note's own pitch, and how fast.
 *  - The voice (sc_voice.c) counts frames from note on and tells its engine at each step which
 *    semitones to stand on (sc_engine_api.set_arp). No engine knows a chord or keeps this time.
 *
 * Step k begins at frame k * rate / steps per second, rounded down, in whole numbers: the same at any
 * block size and any tempo. There is no rate tied to the tempo: that would be a written arpeggio, a
 * part like any other. The steps go on through the release. */
#ifndef SC_ARP_H
#define SC_ARP_H

#include "sc/sc.h"

/* What a lifted chord gains, 4.4 dB: measured, three to four voices of the chords' own sounds against one. A part
 * written for one voice needs none, its style's level has it already. */
#define SC_ARP_LIFT 1.66f

/* Folds `n` notes (MIDI, in any order) into one note at the pitch of the lowest, which is returned; -1 if there
 * is none. They are played from low to high and round again. Two notes get the octave of the lower one
 * as a third, or it would be a trill. Of more than SC_ARP_NOTES the inner ones go that are missed least: one
 * that is there in another octave, then a perfect fifth above another note, then the second lowest. A single
 * note stays a plain one (count 0). */
int sc__arp_fold(sc_arp *arp, const uint8_t *midi, int n, uint8_t rate);

/* The chords among the notes of one step become one note each: neighbours that begin on the same tick and
 * are parts of a chord (voice_count above 1). It is as loud as the loudest, as long as the longest and
 * comes with the first, and it is lifted. Returns how many notes are left. */
int sc__arp_merge(sc_note *notes, int n, uint8_t rate);

/* Steps per second for a rate as it is stored: 0 is the frame of the engine's own chip. */
uint32_t sc__arp_hz(uint8_t rate, uint8_t engine);

/* Whether what this seat plays as a chord comes from one voice, by its instrument or by its part. */
bool sc__seat_arps(const sc_song *s, int seat);

#endif
