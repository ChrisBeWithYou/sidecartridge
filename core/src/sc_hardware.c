/* Hardware mode: a band on an old chip as such a chip was heard, instead of with our effects.
 *
 * One switch for the song (sc_song.hardware). It takes nothing out of the song: every amount and place
 * stays as it is and is heard again when the switch goes off. What it does, for seats on the old chips:
 *
 *  - Stage. Those chips could send a channel left, right or to both, nothing between. So a seat stands
 *    at one side or in the centre: SNAP or more of sc_seat.pan is all the way, and its own spread is
 *    off. Bass and drums are in the centre as always. Any width but 0 is full width; 0 is still mono.
 *  - Room, ensemble and tone filter are out (sc_amounts.c, sc_engine.c). There were none.
 *  - The echo is one repeat, as bright as the note, from the other side: the way a second channel played
 *    the same line late (sc_echo.c).
 *  - Voices and characters are told (sc_engine_api.h), because the converter's grit and the filter
 *    behind it belong to the chip and lie in the engines.
 *
 * Tape and vinyl stay: they are what a recording was kept on, not the chip.
 *
 * The middle is still the mono mix. A seat wired to the left has side = middle, so left = 2 * middle and
 * right = 0: it is 6 dB louder in its own speaker than it was in each of two, and the mono sum of the
 * channels has it exactly as loud as from the centre. A real chip would lose half of it in that sum;
 * ours does not, because a sampler may record in mono.
 *
 * The wavetable engine is left alone. There never was such a chip, so there is no hardware it could
 * sound like; it is the modern one, and the contrast. In a band of both, its seats keep room,
 * ensemble, filter and place. Echo and room are shared and voiced by the chords seat's engine, as
 * ever, so that one also decides which kind of echo the band has. */
#include "sc_hardware.h"
#include "sc_stereo.h"

#define SNAP 0.10f /* a pan of less than this is the centre */

static const uint8_t k_modern[SC_ENGINE_COUNT] = { [SC_ENGINE_WAVE] = 1 };

bool sc__hardware_engine(const sc_song *song, uint8_t engine)
{
    /* an unknown engine is played by the 8-bit one */
    return song->hardware != 0 && !(engine < SC_ENGINE_COUNT && k_modern[engine]);
}

bool sc__hardware(const sc_song *song, int seat)
{
    return sc__hardware_engine(song, song->seats[seat].patch.engine);
}

void sc__seat_place(const sc_song *song, int seat, sc_place *out)
{
    sc__seat_stage(&song->seats[seat], &out->pan, &out->spread);
    out->hard = out->answer = 0.0f;
    if (!song->hardware)
        return;
    const float full = song->width > 0 && song->width < 100 ? 100.0f / (float)song->width : 1.0f;
    const float side = out->pan >= SNAP ? full : out->pan <= -SNAP ? -full : 0.0f;
    out->answer = side > 0.0f ? -full : full; /* of a seat in the centre: from the right */
    if (sc__hardware(song, seat)) {
        out->hard = side;
        out->pan = out->spread = 0.0f;
    }
}
