/* sidecartridge core: chord tone classification for the band's voicings. */
#ifndef SC_BAND_THEORY_H
#define SC_BAND_THEORY_H

#include <stdint.h>

/* What a tone does in its chord. Values up to SC_BAND_TONE_ROOT index
 * sc_band_voice_order in the same order; a test checks the two agree. */
typedef enum {
    SC_BAND_TONE_9 = 0, SC_BAND_TONE_11, SC_BAND_TONE_13, SC_BAND_TONE_3RD,
    SC_BAND_TONE_B5, SC_BAND_TONE_5TH, SC_BAND_TONE_S5, SC_BAND_TONE_7TH,
    SC_BAND_TONE_DIM7, SC_BAND_TONE_B9, SC_BAND_TONE_S9, SC_BAND_TONE_S11,
    SC_BAND_TONE_B13,
    SC_BAND_TONE_ROOT
} sc_band_tone_kind;

#define SC_BAND_MAX_TONES      12 /* distinct pitch classes */
#define SC_BAND_RANK_MANDATORY 1  /* this rank or lower: always voiced */
#define SC_BAND_RANK_AVOID     90 /* this rank or higher: never voiced */

typedef struct sc_band_tone {
    uint8_t iv;   /* semitones above the root, 0..11 */
    uint8_t pc;   /* sounding pitch class */
    uint8_t kind; /* sc_band_tone_kind */
    uint8_t rank; /* inclusion rank, lower = kept first */
} sc_band_tone;

/* Classifies the distinct pitch classes of a chord in order of first appearance.
 * `iv` holds `n` intervals above the root in stated order; the order decides ties
 * later on, so do not sort it. Returns the tone count. */
int sc_band_classify_tones(int root_pc, const uint8_t *iv, int n,
                           sc_band_tone out[SC_BAND_MAX_TONES]);

/* Stacking order of a tone among the upper voices, lower = placed lower. */
int sc_band_tone_order(uint8_t kind);

#endif /* SC_BAND_THEORY_H */
