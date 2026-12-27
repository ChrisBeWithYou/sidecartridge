/* The instrument bank: names, families, stand-ins, and which sounds a style starts with.
 * Control thread, except sc_seat_voice(), which only reads tables. */
#include "sc_internal.h"
#include "sc_pcm.h"
#include "band/band_looks.h"
#include "band_tables.h"
#include "sc_voices_tables.h"
#include "sc_style_sounds.h"

#include <string.h>

static bool in_bank(uint8_t id) { return SC_VOICE_IS_INSTRUMENT(id); }
static bool is_kit(uint8_t id)  { return SC_VOICE_IS_KIT(id); }

/* A role or an id the engine has. */
static uint8_t resolve(uint8_t engine, uint8_t id)
{
    const int k = SC_VOICE_INDEX(id);
    if (engine >= SC_ENGINE_COUNT)
        engine = SC_ENGINE_CHIP;
    if (k_name[engine][k])
        return id;
    const uint8_t other = k_stand_in[engine][k];
    return other >= SC_VOICE_BANK ? other : (uint8_t)(other - 1);
}

/* A kit the engine has. The wavetable engine is no chip that played samples in its own rough way: it
 * plays the kit of its own that a sampled one takes its other drums from. All kits of the two samplers are
 * samples, so the one that is called that is their own. */
static uint8_t resolve_kit(uint8_t engine, uint8_t id)
{
    if (engine == SC_ENGINE_SAMPLER || engine == SC_ENGINE_DISC || engine == SC_ENGINE_CART)
        return id == SC_VOICE_KIT + SC_KIT_SAMPLED ? (uint8_t)SC_SEAT_DRUMS : id;
    return engine == SC_ENGINE_WAVE ? sc__pcm_base(id) : id;
}

uint8_t sc__voice_home(uint8_t engine, uint8_t id)
{
    const uint8_t v = resolve(engine, id);
    return v < SC_SEAT_ROLE_COUNT ? v : k_info[SC_VOICE_INDEX(v)].home;
}

uint8_t sc_seat_voice(const sc_seat *seat)
{
    const uint8_t v = seat->patch.voice;
    if (seat->role == SC_SEAT_DRUMS)
        return is_kit(v) ? resolve_kit(seat->patch.engine, v) : (uint8_t)SC_SEAT_DRUMS;
    return in_bank(v) ? resolve(seat->patch.engine, v) : sc_seat_voice_role(seat);
}

bool sc__seat_set_bank(sc_seat *seat, uint8_t id)
{
    if (seat->role == SC_SEAT_DRUMS) {
        if (id != 0 && !is_kit(id))
            return false;
        seat->patch.voice = id;
        return true;
    }
    if (!in_bank(id))
        return false;
    const uint8_t v = resolve(seat->patch.engine, id);
    if (v < SC_SEAT_ROLE_COUNT) { /* stands in with a role voice: at home where that one is */
        (void)sc_seat_set_voice(seat, (uint8_t)(1 + v));
        seat->patch.voice = id;
        return true;
    }
    seat->patch.voice = id;
    seat->patch.macros[SC_MACRO_TONE] = 0.3f;
    seat->patch.macros[SC_MACRO_SHAPE] = 0.25f;
    seat->patch.macros[SC_MACRO_MOTION] = k_info[SC_VOICE_INDEX(v)].motion;
    seat->patch.macros[SC_MACRO_SPACE] = 0.0f;
    return true;
}

const char *sc_voice_name(uint8_t engine, uint8_t id)
{
    static const char *const kit[SC_KIT_COUNT] = { "TIGHT KIT", "MACHINE KIT", "BRUSH KIT", "HAND KIT",
                                                  "SAMPLED KIT", "REAL KIT" };
    if (engine >= SC_ENGINE_COUNT)
        return NULL;
    return id < SC_SEAT_ROLE_COUNT ? sc_voice_label(engine, id)
         : in_bank(id) ? k_name[engine][SC_VOICE_INDEX(id)]
         : is_kit(id) && resolve_kit(engine, id) == id ? kit[id - SC_VOICE_KIT] : NULL;
}

int sc_voice_family_of(uint8_t id)
{
    static const uint8_t role[SC_SEAT_DRUMS] = { SC_FAMILY_KEYS, SC_FAMILY_BASS, SC_FAMILY_PLUCK,
                                                 SC_FAMILY_LEAD, SC_FAMILY_STRINGS };
    return id < SC_SEAT_DRUMS ? role[id] : in_bank(id) ? k_info[SC_VOICE_INDEX(id)].family : -1;
}

bool sc_song_apply_style_sounds(sc_song *song, int style)
{
    if (!song || style < 0 || style >= SC_BAND_STYLE_COUNT)
        return false;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        sc_seat *s = &song->seats[i];
        const float shape = s->patch.macros[SC_MACRO_SHAPE];
        if (s->role >= SC_SEAT_ROLE_COUNT)
            continue;
        const uint8_t v = (s->patch.engine == SC_ENGINE_CHIP ? k_style_sound_chip
                         : s->patch.engine == SC_ENGINE_FM ? k_style_sound_fm
                         : s->patch.engine == SC_ENGINE_WAVE ? k_style_sound_wave
                         : s->patch.engine == SC_ENGINE_SID ? k_style_sound_sid
                         : s->patch.engine == SC_ENGINE_QUAD ? k_style_sound_quad
                         : s->patch.engine == SC_ENGINE_SAMPLER ? k_style_sound_sampler
                         : s->patch.engine == SC_ENGINE_DISC ? k_style_sound_disc
                         : s->patch.engine == SC_ENGINE_OPL ? k_style_sound_opl
                         : s->patch.engine == SC_ENGINE_CART ? k_style_sound_cart : k_style_sound)[style][s->role];
        (void)sc_seat_set_voice(s, sc_band_look_sound(style, song->feel, s->patch.engine, s->role, v)); /* 0 gives the role its own voice back */
        if (sc__pattern_has_shape(s))
            s->patch.macros[SC_MACRO_SHAPE] = shape;
    }
    return true;
}
