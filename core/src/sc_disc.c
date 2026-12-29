/* 32-bit disc era engine: two recordings to a note, in a hall.
 *
 *   recording a -> 4-point curve -> envelope --+
 *                                              +-> shelf -> level
 *   recording b -> 4-point curve -> envelope --+
 *
 * A machine of this time had a few megabytes for its sounds and voices to spare, so a sound was no longer
 * one short recording: a piano had strings behind it, a pad was two pads that never quite agree. That
 * is the sound, and what sets it off from the 16-bit sampler, which plays the same recordings:
 *
 *  - Two layers. The second has an instrument, a distance, a level and an attack of its own, and stands a
 *    few cents beside the first. Both read the bundled recordings (sc_smp_read.h).
 *  - A curve through four samples in place of the bell: it keeps the top the older chip rounded off.
 *  - Envelopes in smooth curves, with no steps in them.
 *  - Drift: the layers wander a few cents against each other, slowly, each its own way. It is counted
 *    from note on, so a note is the same every time and loops repeat.
 *  - The hall is the band's room (sc_room.c), set as large as a loop allows.
 *
 * Liberties. Up to 32 voices of two layers, where it had 24 of one. No hardware mode: it had places and a
 * hall of its own (sc_hardware.c).
 *
 * What a note is made of is in sc_layers.h, and how it is played in sc_layers_voice.h.
 *
 * Macros, each neutral at the home value (Tone 0.3, Shape 0.25, Motion and Space 0):
 *   Tone    darker below, brighter above; on drums the speed of the recording, and pitch goes with it
 *   Shape   long to short: how fast it dies away, and what is held starts to die as well
 *   Motion  more drift between the layers, and vibrato after a moment; on drums a hit that falls
 *   Space   how long a note rings on after it was let go
 */
#include "sc_disc.h"
#include "sc_chip.h" /* SC__CHAR_DISC */
#include "sc_layers.h"

/* ---- Patches ----------------------------------------------------------------------- */

static const layers_patch k_patch[SC_SEAT_DRUMS] = {
    [SC_SEAT_CHORDS]  = { 1.020f, { INS(TINE_PIANO), 0, 1.0f, -3.0f, 0.0f }, { INS(GRAND_PIANO), 0, 0.55f, 3.0f, 0.0f },
                          0.0f, 240.0f, 0.6f, 1.0f, 0.0f, 0.10f, 0.0f, 0.0f },
    [SC_SEAT_BASS]    = { 1.780f, { INS(FINGER_BASS), 0, 1.0f, 0.0f, 0.0f }, { INS(PICK_BASS), 0, 0.30f, 4.0f, 0.0f },
                          0.0f, 90.0f, 0.5f, 0.0f, 0.0f, 0.15f, 0.0f, 0.0f },
    [SC_SEAT_ARP]     = { 1.220f, { INS(HARP), 0, 1.0f, -3.0f, 0.0f }, { INS(VIBES), 0, 0.50f, 4.0f, 0.0f },
                          0.0f, 420.0f, 0.4f, 1.0f, 0.0f, 0.15f, 0.0f, 0.0f },
    [SC_SEAT_LEAD]    = { 1.080f, { INS(FLUTE), 0, 1.0f, -3.0f, 8.0f }, { INS(CHOIR), 0, 0.40f, 5.0f, 60.0f },
                          0.0f, 160.0f, 0.4f, 2.0f, 0.0f, 0.30f, 0.0f, 0.0f },
    [SC_SEAT_SECTION] = { 0.630f, { INS(STRINGS), 0, 1.0f, -5.0f, 70.0f }, { INS(WARM_PAD), 0, 0.70f, 6.0f, 120.0f },
                          0.0f, 420.0f, 0.4f, 3.0f, 0.0f, 0.12f, 0.0f, 0.0f }
};

#include "sc_disc_kits.h"
#include "sc_disc_bank.h"
#include "sc_fx_disc.h"

#define LAYERS_HALF_RATE 0
#include "sc_layers_voice.h"

const sc_engine_api sc_disc_engine = {
    "disc",
    sizeof(layers_voice),
    1,
    SC__CHAR_DISC,
    layers_voice_init,
    layers_note_on,
    layers_note_off,
    layers_set_macro,
    layers_render,
    NULL, /* set_hardware */
    layers_set_span,
    layers_set_glide,
    layers_set_arp
};

/* ---- Native character: the way out ----------------------------------------------------
 *
 * A clean converter: a little warmth before it would clip, and what lies below hearing goes. */
#define LOW_HZ    18.0f
#define HEADROOM  1.8f

typedef struct disc_char { float pole, x1, y1; } disc_char;

_Static_assert(sizeof(disc_char) <= SC_CHAR_STATE_MAX, "character state too large");

static void disc_char_init(void *cs, uint32_t sample_rate)
{
    disc_char *c = (disc_char *)cs;
    memset(c, 0, sizeof *c);
    c->pole = 1.0f - 6.2831853f * LOW_HZ / (float)sample_rate;
}

static void disc_char_process(void *cs, float *buf, uint32_t frames)
{
    disc_char *c = (disc_char *)cs;
    const float pole = c->pole;
    float x1 = c->x1, y1 = c->y1;
    for (uint32_t i = 0; i < frames; ++i) {
        const float x = bend(buf[i] * (1.0f / HEADROOM)) * HEADROOM;
        y1 = x - x1 + pole * y1;
        x1 = x;
        buf[i] = y1;
    }
    c->x1 = x1;
    c->y1 = y1;
}

const sc_character_api sc_disc_character = {
    "disc native",
    sizeof(disc_char),
    disc_char_init,
    disc_char_process,
    NULL /* set_hardware */
};
