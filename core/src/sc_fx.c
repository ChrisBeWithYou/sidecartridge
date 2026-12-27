/* Effect sounds: names, notes, and the way of the timed ones. See sc_fx.h. */
#include "sc_fx.h"
#include "sc_internal.h"
#include "sc_chord_model.h"

#include <string.h>

#define EVERY 0xFFu

typedef struct fx_info {
    const char *name;
    uint8_t     engine; /* sc_engine_id, or EVERY */
    uint8_t     tuned;  /* the root of the key, in the octave from `low` up */
    uint8_t     low;    /* else always this note */
} fx_info;

static const fx_info k_fx[SC_FX_ROWS] = {
    FX(ZAP)     = { "ZAP",     EVERY,          1, 60 },
    FX(CHIRP)   = { "CHIRP",   EVERY,          1, 72 },
    FX(TICK)    = { "TICK",    EVERY,          0, 60 },
    FX(BURST)   = { "BURST",   EVERY,          0, 33 },
    FX(RISER)   = { "RISER",   EVERY,          1, 48 },
    FX(FALL)    = { "FALL",    EVERY,          1, 48 },
    FX(SPARKLE) = { "SPARKLE", SC_ENGINE_CHIP, 1, 72 },
    FX(RATTLE)  = { "RATTLE",  SC_ENGINE_CHIP, 0, 72 },
    FX(CLANG)   = { "CLANG",   SC_ENGINE_FM,   1, 60 },
    FX(DIVE)    = { "DIVE",    SC_ENGINE_FM,   1, 28 },
    FX(TEAR)    = { "TEAR",    SC_ENGINE_SID,  1, 60 },
    FX(RING)    = { "RING",    SC_ENGINE_SID,  1, 60 },
    FX(STUTTER) = { "STUTTER", SC_ENGINE_QUAD, 1, 60 },
    FX(CRUNCH)  = { "CRUNCH",  SC_ENGINE_QUAD, 1, 72 },
    FX(WHOOSH)  = { "WHOOSH",  SC_ENGINE_WAVE, 1, 48 },
    FX(DROP)    = { "DROP",    SC_ENGINE_WAVE, 1, 28 },
    FX(BRAKE)   = { "BRAKE",   SC_ENGINE_SAMPLER, 1, 60 },
    FX(RUMBLE)  = { "RUMBLE",  SC_ENGINE_SAMPLER, 1, 40 },
    FX(SHATTER) = { "SHATTER", SC_ENGINE_DISC, 1, 72 },
    FX(BOOM)    = { "BOOM",    SC_ENGINE_DISC, 1, 28 },
    FX(LASER)   = { "LASER",   SC_ENGINE_OPL,  1, 60 },
    FX(GROWL)   = { "GROWL",   SC_ENGINE_OPL,  1, 28 },
    FX(WARP)    = { "WARP",    SC_ENGINE_CART, 1, 60 },
    FX(THUD)    = { "THUD",    SC_ENGINE_CART, 1, 36 }
};

const char *sc_fx_name(uint8_t engine, uint8_t id)
{
    if (!SC_VOICE_IS_FX(id) || engine >= SC_ENGINE_COUNT)
        return NULL;
    const fx_info *f = &k_fx[id - SC_VOICE_FX];
    return f->engine == EVERY || f->engine == engine ? f->name : NULL;
}

uint8_t sc__fx_pitch(uint8_t id, uint8_t key_root)
{
    const fx_info *f = &k_fx[SC_VOICE_IS_FX(id) ? id - SC_VOICE_FX : 0];
    return (uint8_t)(f->low + (f->tuned ? sc__mod12((int)key_root - (int)f->low) : 0));
}

uint8_t sc__fx_of(uint8_t engine, int k)
{
    for (int id = SC_VOICE_FX; id < SC_VOICE_FX_END; ++id)
        if (sc_fx_name(engine, (uint8_t)id) && k-- == 0)
            return (uint8_t)id;
    return 0;
}

void sc__fx_at(const sc_fx_ride *r, uint32_t at, uint32_t span, uint32_t sample_rate, sc_fx_now *out)
{
    const float u = at < span ? (float)at / (float)span : 1.0f, left = 1.0f - u;
    const float way = r->up ? u * u : 1.0f - left * left;
    const float loud = r->up ? u * u * u : left; /* late, so that it leads somewhere */
    const uint32_t fade = sample_rate * SC_FX_LAND_MS / 1000u;
    out->semi = r->semi_from + (r->semi_to - r->semi_from) * way;
    out->open = r->open_from + (r->open_to - r->open_from) * way;
    out->level = r->level_from + (1.0f - r->level_from) * loud;
    out->land = at >= span ? 0.0f : span - at < fade ? (float)(span - at) / (float)fade : 1.0f;
}

float sc__fx_exp2(float x)
{
    if (x < -100.0f) x = -100.0f;
    if (x > 100.0f) x = 100.0f;
    const int n = (int)(x + 128.0f) - 128; /* floor */
    const float t = (x - (float)n) * 0.69314718f;
    const float y = 1.0f + t * (1.0f + t * (0.5f + t * (1.0f / 6.0f + t * (1.0f / 24.0f +
                    t * (1.0f / 120.0f)))));
    const uint32_t bits = (uint32_t)(n + 127) << 23;
    float scale;
    memcpy(&scale, &bits, sizeof scale);
    return y * scale;
}
