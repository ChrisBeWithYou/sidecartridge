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

#define SC_VOICE_STATE_MAX 384 /* bytes; every engine's voice state must fit */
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
    /* Hardware mode (sc_song.hardware) for the note that has just begun, or NULL for an engine that
     * sounds the same in it. Called once per note, right after note_on and before its first frame,
     * with false as well as true, also on a voice taken from another note. It is fixed for the life of
     * the note: a song that switches the mode is heard in the notes after it. False must be, to the last
     * bit, the sound of an engine that has no such function.
     *
     * What a voice may do with it: put its own output through the chip's converter, in render(), on the
     * voice alone, and last unless the chip had it further in. The core pans, sums and levels after
     * that, so a hard-panned voice stays clean of the others. The steps are relative to a full-level voice and may follow the
     * patch and the velocity, never the seat's level, which the voice does not know. Silence in must
     * be true zeros out, and a finished voice must reach them, or it is never free again. No state that
     * outlives the note, nothing that depends on the block size, nothing random that is not a function of
     * the note. */
    void (*set_hardware)(void *vs, bool on);
    /* The note that has just begun lasts exactly `frames` and moves over that time. Called right after
     * note_on and before the first frame, for the timed effect sounds only (SC_FX_RISER, SC_FX_FALL)
     * and only when the note has a length; without it they take two seconds. NULL: the engine has none. */
    void (*set_span)(void *vs, uint32_t frames);
    /* The note that has just begun starts `semis` away from its pitch (below 0: under it) and moves there in
     * a straight line of semitones over `frames`. Called right after note_on and before the first frame, only
     * for notes that glide. It takes the place of any slide the patch has at its start, and of a glide the
     * engine does by itself. The note is a new one in every other way: where it comes from is the
     * sequencer's business, not the voice's. Drums and effect sounds ignore it. NULL: the engine has none. */
    void (*set_glide)(void *vs, float semis, uint32_t frames);
    /* The voice plays a whole chord by itself (sc_arp) and stands `semi` semitones above the pitch of its
     * note_on from here on. Called with the first step right after note_on and set_hardware, before the
     * first frame, and then at each step between two calls of render(), on the exact frame, also while
     * the note is released. Never called for a plain note. Only the pitch moves, with what follows
     * from it (band limits, key scaling, the choice of a wave): no envelope starts again, and no phase
     * jumps. What else bends the note (vibrato, a slide, a glide) is on top of the step it stands on.
     * NULL: the engine holds the first pitch. */
    void (*set_arp)(void *vs, int8_t semi);
} sc_engine_api;

typedef struct sc_character_api {
    const char *name;
    size_t      state_size;       /* <= SC_CHAR_STATE_MAX */
    void (*init)(void *cs, uint32_t sample_rate);
    /* Processes one seat's mono mix in place. */
    void (*process)(void *cs, float *buf, uint32_t frames);
    /* Hardware mode for the seat, or NULL. After init() it is off. Called when it changes, between two
     * calls of process() and possibly while the seat sounds: keep the filter's memory and change only its
     * settings, or it clicks. A seat's side has a state of its own and is told too. Off must be the
     * sound of a character without this function. Steps and other bends belong in the voice: middle
     * and side come through here apart. */
    void (*set_hardware)(void *cs, bool on);
} sc_character_api;

const sc_engine_api    *sc_engine_api_get(uint8_t engine_id);
const sc_character_api *sc_character_api_get(uint8_t character_id);

#ifdef __cplusplus
}
#endif
#endif /* SC_ENGINE_API_H */
