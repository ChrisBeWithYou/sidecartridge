/* 64-bit cart era engine: short, dull recordings in a warm room.
 *
 *   recording -> straight lines -> 12 bits -> half the rate -> shelf -> level
 *
 * That machine had no sound chip at all: its main processor mixed the music between two pictures, and what a
 * song was made of had to fit into the corner of a cart. So everything was small. Recordings were short and
 * taken at a low rate, the mix was made as slowly as one could get away with, and a reverb hid the joins.
 * What was left is muffled, round and close, and that is the sound:
 *
 *  - The voices are worked out at half the output rate and read their recordings in straight lines. Nothing
 *    above the middle of the band survives, and what folds back is soft.
 *  - Twelve bits, so a tail has a little sand in it.
 *  - Most sounds are one recording (the disc era engine plays two of the same); a few have a second one
 *    under them. Those that ring are cut short, as they had to be.
 *  - A small speaker's warmth on the way out, and a room of middling size (sc_room.c).
 *
 * What a note is made of is in sc_layers.h, and how it is played in sc_layers_voice.h, which the disc era engine
 * shares: the envelopes, the vibrato, and the rule that every note starts from the same state.
 *
 * Liberties. Up to 32 voices, where a song had about half of that. No hardware mode: it had places and a
 * room of its own (sc_hardware.c).
 *
 * Macros, each neutral at the home value (Tone 0.3, Shape 0.25, Motion and Space 0):
 *   Tone    darker below, brighter above; on drums the speed of the recording, and pitch goes with it
 *   Shape   long to short: how fast it dies away, and what is held starts to die as well
 *   Motion  vibrato after a moment, and drift where there are two recordings; on drums a hit that falls
 *   Space   how long a note rings on after it was let go
 */
#include "sc_cart.h"
#include "sc_chip.h" /* SC__CHAR_CART */
#include "sc_layers.h"

/* ---- Patches ----------------------------------------------------------------------- */

static const layers_patch k_patch[SC_SEAT_DRUMS] = {
    [SC_SEAT_CHORDS]  = { 1.436f, { INS(SOFT_PIANO), 0, 1.0f, 0.0f, 0.0f }, NONE,
                          6.0f, 200.0f, 0.6f, 0.0f, 0.0f, 0.10f, 0.0f, 0.0f },
    [SC_SEAT_BASS]    = { 1.777f, { INS(FINGER_BASS), 0, 1.0f, 0.0f, 0.0f }, NONE,
                          2.0f, 70.0f, 0.5f, 0.0f, 0.0f, 0.15f, 0.0f, 0.0f },
    [SC_SEAT_ARP]     = { 1.009f, { INS(MARIMBA), 0, 1.0f, 0.0f, 0.0f }, NONE,
                          4.0f, 300.0f, 0.4f, 0.0f, 0.0f, 0.15f, 0.0f, 0.0f },
    [SC_SEAT_LEAD]    = { 0.818f, { INS(RECORDER), 0, 1.0f, 0.0f, 10.0f }, NONE,
                          0.0f, 130.0f, 0.3f, 0.0f, 0.05f, 0.30f, 0.0f, 0.0f },
    [SC_SEAT_SECTION] = { 1.130f, { INS(STRINGS), 0, 1.0f, -4.0f, 90.0f }, { INS(CHOIR), 0, 0.30f, 5.0f, 160.0f },
                          0.0f, 380.0f, 0.4f, 2.0f, 0.0f, 0.12f, 0.0f, 0.0f }
};

#include "sc_cart_kits.h"
#include "sc_cart_bank.h"
#include "sc_fx_cart.h"

#define LAYERS_HALF_RATE 1
#include "sc_layers_voice.h"

const sc_engine_api sc_cart_engine = {
    "cart",
    sizeof(layers_voice),
    1,
    SC__CHAR_CART,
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
 * Two gentle low-passes, which take what the straight lines leave up there; a round top, as a small
 * speaker has when it is pushed; and what lies below hearing goes. */
#define LOW_HZ    22.0f
#define TOP_HZ    7800.0f
#define HEADROOM  1.35f

typedef struct cart_char { float pole, x1, y1, lp, a, b; } cart_char;

_Static_assert(sizeof(cart_char) <= SC_CHAR_STATE_MAX, "character state too large");

static void cart_char_init(void *cs, uint32_t sample_rate)
{
    cart_char *c = (cart_char *)cs;
    memset(c, 0, sizeof *c);
    c->pole = 1.0f - 6.2831853f * LOW_HZ / (float)sample_rate;
    c->lp = 1.0f - sc__fx_exp2(-9.0647203f * TOP_HZ / (float)sample_rate);
}

static void cart_char_process(void *cs, float *buf, uint32_t frames)
{
    cart_char *c = (cart_char *)cs;
    const float pole = c->pole, lp = c->lp;
    float x1 = c->x1, y1 = c->y1, a = c->a, b = c->b;
    for (uint32_t i = 0; i < frames; ++i) {
        a += lp * (buf[i] - a);
        b += lp * (a - b);
        const float x = bend(b * (1.0f / HEADROOM)) * HEADROOM;
        y1 = x - x1 + pole * y1;
        x1 = x;
        buf[i] = y1;
    }
    c->x1 = x1;
    c->y1 = y1;
    c->a = a;
    c->b = b;
}

const sc_character_api sc_cart_character = {
    "cart native",
    sizeof(cart_char),
    cart_char_init,
    cart_char_process,
    NULL /* set_hardware */
};
