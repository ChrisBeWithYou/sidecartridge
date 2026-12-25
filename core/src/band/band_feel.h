/* sidecartridge core: swing and lean as pure integer functions.
 *
 * Swing is relative to the tempo, so it moves ticks. Lean is a constant time, so it is
 * a frame offset (sc_note.offset_frames) and never touches ticks. */
#ifndef SC_BAND_FEEL_H
#define SC_BAND_FEEL_H

#include <stdint.h>

/* sc_song.swing_pct as per-mille of a pair: 500 is straight, 67 percent is
 * the exact triplet (667). Clamped to 50..75. */
int sc_band_swing_from_pct(uint8_t swing_pct);

/* Warps a loop tick. The grid is made of pairs of 8ths (grid 8) or 16ths (any other
 * value, the default); the second note of each pair moves from the middle of the pair
 * to `permille` of it and everything between moves in proportion. Pair starts never
 * move, and the order of ticks is kept. */
int64_t sc_band_swing_tick(int64_t tick, int permille, uint8_t grid);

/* Warps a note's start and its end, so the length follows. The length stays >= 1. */
void sc_band_swing_note(int64_t *tick, int32_t *length, int permille, uint8_t grid);

/* Constant lean (sc_feel.timing_ms, + late) in frames, rounded to nearest. */
int32_t sc_band_lean_frames(int timing_ms, uint32_t sample_rate);
/* Microseconds in frames, rounded to nearest. */
int32_t sc_band_us_frames(int32_t us, uint32_t sample_rate);

/* The same for ticks written on triplets, where `permille` is the place of the last one in a beat. */
int64_t sc_band_triplet_tick(int64_t tick, int permille);

/* A swing of two thirds at a tempo: all of it up to 140 BPM, 600 from 220 on. */
int sc_band_swing_eased(double bpm);

#endif /* SC_BAND_FEEL_H */
