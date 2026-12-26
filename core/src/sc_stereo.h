/* sidecartridge core: the stereo field. See sc_stereo.c.
 *
 * The mix is kept as middle and side. The middle is the mono mix, worked out as if there were
 * no width at all; the side is what the left channel has more of and the right one less:
 *
 *   left = middle + side      right = middle - side      (left + right) / 2 = middle
 *
 * So width can never take anything from a mono recording: the sum of the channels is the mono
 * mix, whatever the settings. Everything that makes width follows one rule: it may add to the
 * side and must leave the middle alone.
 *
 *   voices --+-> middle -> character -> tone -> ensemble --+--> level -> mix ----------> limiter
 *            |                                     | taps  |      |                        ^
 *            |                                     v apart |      +-> echo, room -> mix    |
 *            |                                             | pan        | apart            |
 *            +-> side ---> character -> tone -> ensemble --+--> level --+-> low cut->width-+
 *
 * How a later effect plugs in, without changing any of this:
 *  - One on a seat: process the seat's middle, and its side with the same settings and a state
 *    of its own, as sc_tone.c does. If it is not linear, only the middle may decide.
 *  - One that is sent to: feed it the middle, like the echo. Give it two outputs that
 *    differ, add one to the middle and the other to the side. Mono then hears the first alone,
 *    so the two never have to match.
 *  - One on the whole mix (sc_tape.c, sc_vinyl.c): run it on the middle and on the side after the low
 *    cut, both with the same moving delay. Noise: one source for the middle, another for the side.
 *  - Hardware mode (sc_hardware.c) has a third way to the side beside `pan` and `apart`: a seat wired to
 *    one speaker. It joins the side behind the low cut, because half a bass note in the other speaker
 *    is not one side; the middle is not touched, so the first rule holds.
 *  - A state must forget in a bounded time or be a function of the position in the loop; a
 *    recursive filter on the side would keep passes of a loop from being equal.
 */
#ifndef SC_STEREO_H
#define SC_STEREO_H

#include "sc/sc.h"

#define SC_PLACE_FULL 60    /* places of notes and drums run from -60, left, to 60 */

/* The low cut of the side. Linear, exact and forgetful; one per bus. */
#define SC_SIDE_LEN 400     /* frames it looks back at most, enough for 192 kHz */

typedef struct sc_side_bus {
    int64_t box, ramp;      /* running sums over the line */
    int32_t line[SC_SIDE_LEN];
    int32_t len;            /* frames in use */
    int32_t pos;
    int32_t carry;          /* frames until everything in it is zero; 0 = at rest */
    float   scale;
} sc_side_bus;

void sc__side_init(sc_side_bus *b, uint32_t sample_rate);
void sc__side_clear(sc_side_bus *b);
/* Takes the lows out of n frames, in place. Call it for every span while the mix is wide. */
void sc__side_process(sc_side_bus *b, float *buf, uint32_t n);

/* Where the seat stands, -1..1, and how far its own sound reaches, 0..1: sc_seat.pan and .spread
 * with bass and drums held in the centre. */
void sc__seat_stage(const sc_seat *seat, float *pan, float *spread);
/* Places of one note of a chord, and of a drum (sc_band_drum_voice). */
int8_t sc__chord_place(uint8_t index, uint8_t count);
int8_t sc__drum_place(uint8_t drum);

/* The width a style starts with, 0..100 (sc_song.width). */
uint8_t sc__style_width(int style);
#define SC_SECOND_KEYS_PAN 40 /* a second chords seat stands beside the first */

#endif /* SC_STEREO_H */
