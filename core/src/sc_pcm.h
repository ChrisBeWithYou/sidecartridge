/* sidecartridge core: the sample player of the drum kits (internal). See sc_pcm.c. */
#ifndef SC_PCM_H
#define SC_PCM_H

#include "sc/sc.h"

/* How a chip of the time got a sample out. It is part of the sound, so each engine has its own. */
typedef enum sc_pcm_way {
    SC_PCM_HELD8 = 0, /* 8 bits at a low rate, each value held until the next */
    SC_PCM_DELTA,     /* one bit a step: up or down by one 64th */
    SC_PCM_HELD4      /* the 8-bit data on sixteen levels */
} sc_pcm_way;

/* One recorded or rendered hit (sc_pcm_data.c, generated). */
typedef struct sc_pcm_sample {
    const uint8_t *held;       /* one byte a value, 128 = nothing */
    const uint8_t *delta;      /* one bit a step, lowest bit first */
    uint32_t       held_count; /* values */
    uint32_t       delta_count;/* steps */
    uint16_t       held_hz;
} sc_pcm_sample;

/* A drum of a sampled kit. */
typedef struct sc_pcm_hit {
    const sc_pcm_sample *sample;
    float                speed; /* 1 = as recorded; pitch and length go with it */
    float                level; /* peak of a full hit */
} sc_pcm_hit;

/* Lives in an engine's voice state. All zero: over. */
typedef struct sc_pcm_voice {
    const sc_pcm_sample *s;
    uint32_t at;            /* value or step that sounds */
    uint32_t part, step;    /* how far into it, and per frame: 1 << 24 is one of them */
    uint32_t base;          /* step without the bend */
    uint32_t left;          /* frames to the end of the hit */
    float    per_step;      /* 1 / step */
    float    value;         /* what sounds, -1..1 */
    float    gain;
    float    bend, bend_mul;/* Motion: starts this much faster, falling */
    uint8_t  way;
    uint8_t  counter;       /* of the one-bit way: 0..127 */
    uint8_t  tick;          /* frames to the next look at the bend */
} sc_pcm_voice;

/* The hit a kit has for a drum, NULL where it is synthesised (and for any other voice or drum). */
const sc_pcm_hit *sc__pcm_hit(uint8_t voice, uint8_t drum);
/* The kit in an engine's own tables that plays the rest of a sampled kit. Any other voice comes
 * back as it is. */
uint8_t sc__pcm_base(uint8_t voice);

void sc__pcm_start(sc_pcm_voice *v, const sc_pcm_hit *hit, sc_pcm_way way, float sample_rate,
                   uint16_t velocity, const float macros[SC_MACROS]);
/* Adds to buf. False once the hit is over. *last is the last value it added. */
bool sc__pcm_render(sc_pcm_voice *v, float *buf, uint32_t frames, float *last);

#endif /* SC_PCM_H */
