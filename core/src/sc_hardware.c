/* Hardware mode: a band on an old chip as such a chip was heard, instead of with our effects.
 *
 * One switch for the song (sc_song.hardware). It takes nothing out of the song: every amount and place
 * stays as it is and is heard again when the switch goes off. What it does, for seats on the old chips:
 *
 *  - Stage. Those chips could send a channel left, right or to both, nothing between, and the music for
 *    them used it: the beat and the tune in the middle, the parts that fill in between them at the
 *    sides. So the mode has places of its own, by role (side_of() below), and sc_seat.pan and .spread
 *    wait. Any width but 0 is full width; 0 is still mono.
 *  - Room, ensemble and tone filter are out (sc_amounts.c, sc_engine.c). There were none.
 *  - The echo is one repeat, as bright as the note, from the other side: the way a second channel played
 *    the same line late (sc_echo.c).
 *  - Voices and characters are told (sc_engine_api.h) and play through what stood between the chip and
 *    the socket. Each engine has its own, described where it is:
 *      8-bit       the seat's channels press on each other in the 2A03's mixer; a high-pass and a low-pass
 *      16-bit FM   each voice in 9 bits with a hole around zero, so tails end in a buzz; a dull low-pass
 *      6581 style  each waveform through a converter with uneven bits, an amplifier that leans, a low-pass
 *      4-bit wave  quieter waves have fewer levels, and every note starts with the knock of its channel
 *      2-op FM     levels move in the chip's steps; ten bits that slide with the loudness; a dull low-pass
 *    A sampled drum goes the way of the other voices, or the way a sample got out of that chip.
 *    There is no hiss: nobody has a figure for it that could be trusted.
 *    None of it remembers a note that is over. A converter is a function of the sample; the filters of a
 *    seat forget within a pass of the loop, as those of the characters always did. So loops repeat and
 *    a stolen voice changes nothing. The two sides of a seat never meet in one of these bends, because in
 *    this mode a seat has no side of its own.
 *
 * Tape and vinyl stay: they are what a recording was kept on, not the chip.
 *
 * The middle is still the mono mix. A seat wired to the left has side = middle, so left = 2 * middle and
 * right = 0: it is 6 dB louder in its own speaker than it was in each of two, and the mono sum of the
 * channels has it exactly as loud as from the centre. A real chip would lose half of it in that sum;
 * ours does not, because a sampler may record in mono.
 *
 * Which engines have the mode is stated in k_old_chip, and an engine that is not in it has none: with
 * nothing to copy there is nothing to do. That is the wavetable engine, and any modern one that comes
 * after it without a word being said here. The samplers are not in it either: those chips had places
 * from left to right and an echo of its own, so the band is heard on it as we play it. In a band of both, the seats on such an engine keep room,
 * ensemble, filter and place. Echo and room are shared and voiced by the chords seat's engine, as
 * ever, so that one also decides which kind of echo the band has. An engine that is entered here needs
 * a line in k_again of sc_echo.c too; test_hardware looks for it. */
#include "sc_hardware.h"
#include "sc_stereo.h"

#define SNAP 0.10f /* a modern seat with a pan of less than this counts as in the centre, for its repeat */

static const uint8_t k_old_chip[SC_ENGINE_COUNT] = {
    [SC_ENGINE_CHIP] = 1,
    [SC_ENGINE_FM]   = 1,
    [SC_ENGINE_SID]  = 1,
    [SC_ENGINE_QUAD] = 1,
    [SC_ENGINE_OPL]  = 1
};

bool sc_engine_has_hardware(uint8_t engine)
{
    return engine < SC_ENGINE_COUNT && k_old_chip[engine] != 0;
}

bool sc__hardware_engine(const sc_song *song, uint8_t engine)
{
    return song->hardware != 0 && sc_engine_has_hardware(engine);
}

bool sc__hardware(const sc_song *song, int seat)
{
    return sc__hardware_engine(song, song->seats[seat].patch.engine);
}

/* No playing seat of the same role before this one, among the old chips. */
static bool first_of_role(const sc_song *song, int seat)
{
    for (int i = 0; i < seat; ++i)
        if (song->seats[i].enabled && song->seats[i].role == song->seats[seat].role && sc__hardware(song, i))
            return false;
    return true;
}

/* -1 left, 0 centre, 1 right.
 *
 * Bass, drums and lead: the centre. The first chords seat: left. The first section and the first arp:
 * right, across from the chords. These hold in every band, so a player who joins moves none of them.
 * Whoever is left over (second keys, a second section) goes, in seat order, to the side with fewer
 * players, and to the right if they are even: second keys alone with the first are across from them,
 * and a band with everybody is two and two instead of one and three.
 *
 * It goes by who is in the band, not by who is heard: a mute, a stem or a one-shot moves nobody. */
static int side_of(const sc_song *song, int seat)
{
    int left = 0, right = 0;
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < SC_MAX_SEATS; ++i) {
            const uint8_t role = song->seats[i].role;
            if (role != SC_SEAT_CHORDS && role != SC_SEAT_SECTION && role != SC_SEAT_ARP)
                continue;
            if ((i != seat && !song->seats[i].enabled) || !sc__hardware(song, i))
                continue;
            const bool first = first_of_role(song, i);
            if (first != (pass == 0))
                continue;
            const int side = first ? (role == SC_SEAT_CHORDS ? -1 : 1) : left < right ? -1 : 1;
            if (i == seat)
                return side;
            left += side < 0;
            right += side > 0;
        }
    return 0;
}

float sc__hardware_full(const sc_song *song)
{
    return song->width > 0 && song->width < 100 ? 100.0f / (float)song->width : 1.0f;
}

void sc__seat_place(const sc_song *song, int seat, sc_place *out)
{
    sc__seat_stage(&song->seats[seat], &out->pan, &out->spread);
    out->hard = out->answer = 0.0f;
    if (!song->hardware)
        return;
    const float full = sc__hardware_full(song);
    int side = out->pan >= SNAP ? 1 : out->pan <= -SNAP ? -1 : 0;
    if (sc__hardware(song, seat)) {
        side = side_of(song, seat);
        out->hard = (float)side * full;
        out->pan = out->spread = 0.0f;
    }
    out->answer = side > 0 ? -full : full; /* of a seat in the centre: from the right */
}

float sc__hardware_pole(float hz, uint32_t rate)
{
    /* 1 - exp(-w): the start of the series for a 64th of w, then squared six times */
    const double x = 6.283185307179586 * (double)hz / (double)rate / 64.0;
    double e = 1.0 - x * (1.0 - x * (0.5 - x * (1.0 / 6.0 - x * (1.0 / 24.0))));
    for (int i = 0; i < 6; ++i)
        e *= e;
    return (float)(1.0 - e);
}
