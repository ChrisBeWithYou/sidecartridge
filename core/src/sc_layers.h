/* sidecartridge core: what a note of two recordings is made of. The 32-bit disc era engine (sc_disc.c) and the
 * 64-bit cart era engine (sc_cart.c) both play such notes: each includes this, writes its tables, and then
 * includes sc_layers_voice.h, which plays them. */
#ifndef SC_LAYERS_H
#define SC_LAYERS_H

#include "sc_internal.h"
#include "sc_fx.h"
#include "sc_glide.h"
#include "sc_perc.h"
#include "sc_smp_read.h"
#include "band_tables.h" /* sc_band_drum_voice: the ids a drums seat receives */

#include <string.h>

typedef struct layers_one {
    uint8_t ins;                /* 1 + sc_smp_instrument_id; 0: no such layer */
    int8_t  semis;              /* plays this far from the note */
    float   gain;               /* the second one's: beside the first */
    float   cents;
    float   attack_ms;
} layers_one;

typedef struct layers_patch {
    float      gain;            /* of both; 0: the engine does not have this instrument */
    layers_one a, b;
    float      dies;            /* dB a second from the start on, on top of what the recordings do */
    float      release_ms;      /* to silence */
    float      soft;            /* 0..1: how much duller a soft note is */
    float      drift;           /* cents, each way, at Motion 0 */
    float      vib, vib_motion; /* semitones at Motion 0; added at 1 */
    float      slide_semi, slide_ms; /* pitch at the start, falling to the note */
} layers_patch;

#define INS(name) (1 + SC_SMP_I_##name)
#define NONE { 0, 0, 0.0f, 0.0f, 0.0f }

/* ---- Kits -------------------------------------------------------------------------- */

typedef struct layers_hit {
    uint16_t zone, under;       /* sc_smp_zone_id; what lies under it, 0: nothing (zone 0 is no drum) */
    float    semis;
    float    level, more;       /* peak of a full hit; the lower one's beside it */
    float    dies;              /* dB a second on top */
} layers_hit;

#define Z(name) SC_SMP_Z_##name

enum { KIT_OWN = 0, KIT_ROWS = 1 + SC_KIT_COUNT };
#define KIT_ROW(kit) (1 + (kit))

/* An effect sound: a note that ignores note off. In a timed one `ride` moves pitch, shelf and level. */
typedef struct layers_fx {
    uint16_t   zone;            /* a drum to play as the first layer, 0: p.a.ins */
    layers_patch p;
    sc_fx_ride ride;
} layers_fx;

#endif /* SC_LAYERS_H */
