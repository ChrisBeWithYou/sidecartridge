/* sidecartridge core: the plug points for sound engines and characters.
 *
 * An engine turns a note into sound, one voice at a time. A character is a per-seat
 * stage the summed voices pass through (bit depth, bandwidth, colour). Any engine can
 * run through any character. Both use fixed-size state the core allocates up front.
 */
#ifndef SC_ENGINE_API_H
#define SC_ENGINE_API_H

#include "sc/sc.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SC_VOICE_STATE_MAX 256 /* bytes; every engine's voice state must fit */
#define SC_CHAR_STATE_MAX  512 /* bytes; every character's seat state must fit */

typedef struct sc_engine_api {
    const char *name;
    size_t      voice_state_size; /* <= SC_VOICE_STATE_MAX */
    uint8_t     voice_cost;       /* relative CPU weight for the voice allocator */
    uint8_t     native_character; /* sc_character_id used by SC_CHAR_NATIVE */

    void (*voice_init)(void *vs, uint32_t sample_rate);
    /* role is what sc_seat_voice() resolved: the sc_seat_role whose voice to play (the seat's
     * own unless its patch asks for another one), an instrument id this engine has, or on a
     * drums seat a kit id (sc_voices.h). */
    void (*note_on)(void *vs, uint8_t role, uint8_t pitch, uint16_t velocity,
                    const float macros[SC_MACROS]);
    void (*note_off)(void *vs);
    void (*set_macro)(void *vs, uint8_t macro, float value);
    /* Adds `frames` mono samples into buf. Returns false once the voice is silent
     * and can be reused. */
    bool (*render)(void *vs, float *buf, uint32_t frames);
} sc_engine_api;

typedef struct sc_character_api {
    const char *name;
    size_t      state_size;       /* <= SC_CHAR_STATE_MAX */
    void (*init)(void *cs, uint32_t sample_rate);
    /* Processes one seat's mono mix in place. */
    void (*process)(void *cs, float *buf, uint32_t frames);
} sc_character_api;

const sc_engine_api    *sc_engine_api_get(uint8_t engine_id);
const sc_character_api *sc_character_api_get(uint8_t character_id);

#ifdef __cplusplus
}
#endif
#endif /* SC_ENGINE_API_H */
