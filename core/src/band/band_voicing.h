/* sidecartridge core: band voicings.
 *
 * Pure integer functions: a root pitch class and an ordered interval list in, MIDI
 * notes low to high out. No state, no allocation, every loop bounded. Intervals keep
 * the chord's stated order (see band_theory.h). An output may alias an input voicing. */
#ifndef SC_BAND_VOICING_H
#define SC_BAND_VOICING_H

#include "sc/sc.h"

#include <stdbool.h>
#include <stdint.h>

typedef struct sc_band_voicing {
    uint8_t count;
    uint8_t midi[SC_MAX_CHORD_NOTES]; /* low to high */
} sc_band_voicing;

/* Register and shape of a block voicing. */
typedef struct sc_band_template {
    uint8_t bass_lo, bass_hi; /* window the root is folded into */
    uint8_t bass_gap;         /* least distance from the bass to the first upper voice */
    uint8_t center;           /* the first upper voice sits nearest this note */
    uint8_t upper_hi;         /* a voice above this drops an octave */
    uint8_t max_voices;       /* tones kept, root included; clamped to 1..5 */
    uint8_t double_root;      /* 1 = add the root again on top (one voice over the cap) */
    uint8_t lead_lo, lead_hi; /* bass window when voice leading; lead_hi 0 = never leads */
} sc_band_template;

typedef enum {
    SC_BAND_VT_SPREAD = 0,  /* bass, then guide tones around the middle */
    SC_BAND_VT_SPREAD_LIFT, /* the same, clear of a playing bass seat */
    SC_BAND_VT_TRIAD,       /* low strummed shape with a doubled root; never leads */
    SC_BAND_VT_TRIAD_LIFT,
    SC_BAND_VT_LOW,         /* wide shape over a bass-register root */
    SC_BAND_VT_COUNT
} sc_band_template_id;

extern const sc_band_template sc_band_templates[SC_BAND_VT_COUNT];

/* Lowest note of pitch class `pc` at or above `floor` (floor >= 0). */
int sc_band_pc_at_or_above(int pc, int floor);

/* Block voicing: root in the bass, guide tones kept, colour tones on top. */
void sc_band_voice_chord(int root_pc, const uint8_t *iv, int n,
                         const sc_band_template *t, sc_band_voicing *out);

/* Voices a chord from the previous voicing: common tones hold, the others move the
 * least. Gives the plain block voicing when `prev` is NULL or has under two notes,
 * when the template never leads, or when the led shape is too thin or too wide. */
void sc_band_voice_lead(int root_pc, const uint8_t *iv, int n, sc_band_template_id tid,
                        const sc_band_voicing *prev, sc_band_voicing *out);

/* Two-hand rootless keys voicing, 3-5-7-9 on even bars and 7-9-3-5 on odd ones. A
 * chord without both a 3rd and a minor or major 7th gets the lifted spread voicing. */
void sc_band_voice_keys(int root_pc, const uint8_t *iv, int n, int bar,
                        sc_band_voicing *out);

/* One shape moved as a block, as if a sampled chord were played up and down the keys: `iv` from the root
 * up as it is, not folded into an octave, so the same intervals give the same shape on every root. The
 * root is the one nearest the tonic, which lies from note 52 to 63; a block that reaches past its top comes down
 * an octave as a whole. */
void sc_band_voice_block(int root_pc, int tonic_pc, const uint8_t *iv, int n, sc_band_voicing *out);

/* Rootless sustained pad, up to three notes placed just above the comp voicing.
 * `comp` may be NULL or empty. May return no notes if the comp already has them. */
void sc_band_voice_pad(int root_pc, const uint8_t *iv, int n, const sc_band_voicing *comp,
                       sc_band_voicing *out);

/* Notes for one comp step. `target` is an sc_band_target: chord, shell, top, root5 or
 * pedal; any other target gives no notes. `voicing` is the chord's current voicing;
 * `lift` moves the pedal above a playing bass seat. */
void sc_band_comp_target(uint8_t target, const sc_band_voicing *voicing, int root_pc,
                         const uint8_t *iv, int n, bool lift, sc_band_voicing *out);

#endif /* SC_BAND_VOICING_H */
