/* Engine and character tables. */
#include "sc_internal.h"
#include "sc_chip.h"
#include "sc_fm.h"
#include "sc_wave.h"
#include "sc_sid.h"
#include "sc_quad.h"
#include "sc_sampler.h"
#include "sc_disc.h"
#include "sc_opl.h"
#include "sc_cart.h"

static void clean_init(void *cs, uint32_t sample_rate)
{
    (void)cs;
    (void)sample_rate;
}

static void clean_process(void *cs, float *buf, uint32_t frames)
{
    (void)cs;
    (void)buf;
    (void)frames;
}

const sc_character_api sc_clean_character = {
    "clean", 0, clean_init, clean_process, NULL
};

static const sc_engine_api *const k_engines[SC_ENGINE_COUNT] = {
    [SC_ENGINE_CHIP] = &sc_chip_engine,
    [SC_ENGINE_FM] = &sc_fm_engine,
    [SC_ENGINE_WAVE] = &sc_wave_engine,
    [SC_ENGINE_SID] = &sc_sid_engine,
    [SC_ENGINE_QUAD] = &sc_quad_engine,
    [SC_ENGINE_SAMPLER] = &sc_sampler_engine,
    [SC_ENGINE_DISC] = &sc_disc_engine,
    [SC_ENGINE_OPL]  = &sc_opl_engine,
    [SC_ENGINE_CART] = &sc_cart_engine
};

const sc_engine_api *sc_engine_api_get(uint8_t engine_id)
{
    return engine_id < SC_ENGINE_COUNT ? k_engines[engine_id] : NULL;
}

/* SC_CHAR_NATIVE has no stage of its own: the core resolves it through the
 * engine's native_character before asking for an api. Asking for it here gives
 * the clean stage. */
const sc_character_api *sc_character_api_get(uint8_t character_id)
{
    switch (character_id) {
    case SC__CHAR_CHIP:  return &sc_chip_character;
    case SC__CHAR_FM:    return &sc_fm_character;
    case SC__CHAR_SID:   return &sc_sid_character;
    case SC__CHAR_QUAD:  return &sc_quad_character;
    case SC__CHAR_SAMPLER: return &sc_sampler_character;
    case SC__CHAR_DISC: return &sc_disc_character;
    case SC__CHAR_OPL: return &sc_opl_character;
    case SC__CHAR_CART: return &sc_cart_character;
    case SC_CHAR_CLEAN:
    case SC_CHAR_NATIVE: return &sc_clean_character;
    default:             return NULL;
    }
}
