/* sidecartridge core: chord model internals shared by sc_chord.c and sc_chord_name.c.
 * Spec: docs/design/chord-model.md. Control-thread code: bounded, no allocation.
 */
#ifndef SC_CHORD_MODEL_H
#define SC_CHORD_MODEL_H

#include "sc/sc.h"

/* SCALE[mode][degree] (spec 4.1). */
extern const uint8_t sc__scale[SC_MODE_COUNT][7];
/* Interval of each tension bit 0..6. */
extern const uint8_t sc__tension_iv[7];
/* Third and fifth interval of each triad (power: third 0 = none). */
extern const uint8_t sc__triad_third[SC_TRIAD_COUNT];
extern const uint8_t sc__triad_fifth[SC_TRIAD_COUNT];
/* Interval of each seventh field value (none: 0). */
extern const uint8_t sc__seventh_iv[SC_SEV_COUNT];

/* A slot resolved against its key (spec 4, canonical rules of section 2 applied). */
typedef struct sc_resolved {
    uint8_t key_root;     /* 0..11 */
    uint8_t mode;         /* effective mode, < SC_MODE_COUNT */
    uint8_t degree;       /* 0..6 */
    int8_t  acc;          /* -1, 0, +1 */
    int8_t  source;       /* source mode S, -1 = none */
    uint8_t triad_explicit;
    uint8_t seventh_auto;
    uint8_t root_pc;
    uint8_t triad;        /* sc_triad */
    uint8_t seventh;      /* sc_seventh, canonical */
    uint8_t tensions;     /* canonical bits (power: 0) */
    uint8_t bass_iv;      /* 0..11 */
    uint8_t harmonic_v;
    uint8_t borrowed;
    uint8_t invalid;
} sc_resolved;

int  sc__mod12(int v);
/* Stacking rule (4.3): the triad of mode `mode` on degree `d`. Thirds and fifths
 * outside maj/min/dim/aug give SC_TRIAD_MAJ. */
int  sc__stack_triad(int mode, int d);
/* Stacked seventh interval of mode `mode` on degree `d` (10 or 11 in v1 modes). */
int  sc__stack_seventh_iv(int mode, int d);
/* Source mode (4.2), -1 = none. */
int  sc__source_mode(int mode, int d, int acc);
/* Auto seventh legalized by the triad (4.4 step 2), from a stacked interval. */
int  sc__legalize_seventh(int triad, int stacked_iv);
void sc__chord_resolve(uint8_t key_root, uint8_t key_mode, const uint8_t h[4],
                       sc_resolved *r);
/* Accidentals (0 or 1) in the name of pitch class `pc` as the root on this degree (6.2). */
int  sc__root_accidentals(int key_root, int mode, int degree, int pc);

#endif /* SC_CHORD_MODEL_H */
