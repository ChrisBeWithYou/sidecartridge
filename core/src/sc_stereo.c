/* The stereo field: who stands where, and what keeps the lows in the centre. How the mix is
 * built from middle and side is described in sc_stereo.h.
 *
 * The low cut. Below about 180 Hz the side fades out, so lows come from both speakers alike,
 * whatever is panned. It is the signal less its own running average. The average weighs the
 * last two milliseconds with a falling ramp, which is close to a one-pole low-pass, but it looks
 * back a fixed number of frames and is summed in whole numbers. That is what lets it forget down
 * to the last bit: silence comes out as true zeros, and every pass of a loop is the same.
 * Once and not twice: a steeper cut turns the phase so far that a low note leans to the wrong
 * side. This one never does (its real part is 1 - sinc^2), and the lean falls off twice as fast
 * as the level. */
#include "sc_stereo.h"
#include "band_new_styles.h"
#include "band_tables.h"

#include <string.h>

/* ---- Places (tune them here) ------------------------------------------------------ */

/* Where each role stands, -100 left to 100 right, and how wide its own sound is. The chords
 * are spread around the centre rather than put to one side, since often nobody is there to
 * answer them. The lead stays in the centre; its echo does not. */
typedef struct stage_spot { int8_t pan; uint8_t spread; } stage_spot;
static const stage_spot k_stage[SC_SEAT_ROLE_COUNT] = {
    [SC_SEAT_CHORDS]  = {   0, 60 },
    [SC_SEAT_BASS]    = {   0,  0 },
    [SC_SEAT_ARP]     = {  30, 50 },
    [SC_SEAT_LEAD]    = {   0,  0 },
    [SC_SEAT_SECTION] = { -20, 90 },
    [SC_SEAT_DRUMS]   = {   0, 70 }
};

/* The kit as the audience sees it, in SC_PLACE_FULL. Kick and both backbeats are the centre. */
static const int8_t k_kit[SC_BAND_DV_ALL] = {
    [SC_BAND_DV_HH_CLOSED] = 25,  [SC_BAND_DV_HH_OPEN] = 25,  [SC_BAND_DV_HH_PEDAL] = 25,
    [SC_BAND_DV_RIDE] = -30,      [SC_BAND_DV_CRASH] = 35,    [SC_BAND_DV_TOM_HI] = 20,
    [SC_BAND_DV_TOM_MID] = 0,     [SC_BAND_DV_TOM_LOW] = -20, [SC_BAND_DV_TOM_FLOOR] = -35,
    /* the percussion stands around the drummer, the shaker across from his hat */
    [SC_BAND_DV_SHAKER] = -40,    [SC_BAND_DV_COWBELL] = 30,  [SC_BAND_DV_CONGA_HI] = -25,
    [SC_BAND_DV_CONGA_LOW] = -40, [SC_BAND_DV_CONGA_SLAP] = -25, [SC_BAND_DV_CLAVE] = 40,
    [SC_BAND_DV_TAMBOURINE] = -30
};

/* Every style must be listed: one that is missing is mono, and test_stereo fails on it.
 *    45  a few people around one microphone
 *    60  a tight band; floors where one speaker may be all there is
 *    75  a studio mix
 *   100  sounds made of space */
static const uint8_t k_width[SC_BAND_STYLE_COUNT] = {
    [SC_BAND_STYLE_blues] = 45,        [SC_BAND_STYLE_jazz] = 45,
    [SC_BAND_STYLE_manouche_jazz] = 45, [SC_BAND_STYLE_western_swing] = 45,
    [SC_BAND_STYLE_tango] = 45,        [SC_BAND_STYLE_bluegrass] = 45,
    [SC_BAND_STYLE_new_orleans] = 45,  [SC_BAND_STYLE_ragtime] = 45,
    [SC_BAND_STYLE_folk] = 45,         [SC_BAND_STYLE_norteno] = 45,

    [SC_BAND_STYLE_punk] = 60,         [SC_BAND_STYLE_reggae] = 60,
    [SC_BAND_STYLE_disco] = 60,        [SC_BAND_STYLE_afrobeat] = 60,
    [SC_BAND_STYLE_funk] = 60,         [SC_BAND_STYLE_soul] = 60,
    [SC_BAND_STYLE_gospel] = 60,       [SC_BAND_STYLE_latin] = 60,
    [SC_BAND_STYLE_flamenco] = 60,     [SC_BAND_STYLE_country] = 60,

    [SC_BAND_STYLE_rock] = 75,         [SC_BAND_STYLE_metal] = 75,
    [SC_BAND_STYLE_djent] = 75,        [SC_BAND_STYLE_surf] = 75,
    [SC_BAND_STYLE_pop] = 75,          [SC_BAND_STYLE_classical] = 75,
    [SC_BAND_STYLE_emo] = 75,          [SC_BAND_STYLE_prog] = 75,

    [SC_BAND_STYLE_city_pop] = 100,    [SC_BAND_STYLE_shoegaze] = 100,
    [SC_BAND_STYLE_synthwave] = 100,
    SC_NEW_STYLES_WIDTH
};

uint8_t sc__style_width(int style)
{
    return style >= 0 && style < SC_BAND_STYLE_COUNT ? k_width[style] : 0;
}

void sc_song_set_stage(sc_song *song)
{
    if (!song)
        return;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        sc_seat *st = &song->seats[i];
        const stage_spot *s = &k_stage[st->role < SC_SEAT_ROLE_COUNT ? st->role : SC_SEAT_CHORDS];
        st->pan = s->pan;
        st->spread = s->spread;
    }
}

void sc__seat_stage(const sc_seat *seat, float *pan, float *spread)
{
    const int p = seat->pan < -100 ? -100 : seat->pan > 100 ? 100 : seat->pan;
    const int s = seat->spread > 100 ? 100 : seat->spread;
    *pan = seat->role == SC_SEAT_BASS || seat->role == SC_SEAT_DRUMS ? 0.0f : (float)p / 100.0f;
    *spread = seat->role == SC_SEAT_BASS ? 0.0f : (float)s / 100.0f;
}

int8_t sc__chord_place(uint8_t index, uint8_t count)
{
    if (count < 2 || index >= count)
        return 0;
    return (int8_t)(2 * index * SC_PLACE_FULL / (count - 1) - SC_PLACE_FULL);
}

int8_t sc__drum_place(uint8_t drum)
{
    return drum < SC_BAND_DV_ALL ? k_kit[drum] : 0;
}

/* ---- The low cut ------------------------------------------------------------------- */

#define LOW_CUT_HZ 180u
#define RAMP_TURNS 374u            /* 1000 * length * cutoff / rate for -3 dB */
#define FIXED      16777216.0f     /* 2^24: finer than the float it is taken from */
#define FIXED_MAX  64.0f

void sc__side_init(sc_side_bus *b, uint32_t rate)
{
    memset(b, 0, sizeof *b);
    b->len = (int32_t)((uint64_t)rate * RAMP_TURNS / (1000u * LOW_CUT_HZ));
    if (b->len > SC_SIDE_LEN)
        b->len = SC_SIDE_LEN;
    b->scale = 1.0f / (FIXED * 0.5f * (float)b->len * (float)(b->len + 1));
}

void sc__side_clear(sc_side_bus *b)
{
    if (b->carry == 0)
        return; /* all zeros already */
    memset(b->line, 0, sizeof b->line);
    b->box = b->ramp = 0;
    b->pos = b->carry = 0;
}

void sc__side_process(sc_side_bus *b, float *buf, uint32_t n)
{
    int32_t last = -1; /* the last frame that is not zero */
    for (uint32_t i = 0; i < n; ++i)
        if (buf[i] != 0.0f)
            last = (int32_t)i;
    if (last < 0 && b->carry == 0)
        return;

    const int32_t len = b->len, frames = (int32_t)n;
    int32_t pos = b->pos;
    int64_t box = b->box, ramp = b->ramp;
    for (uint32_t i = 0; i < n; ++i) {
        const float x = buf[i];
        const float held = x > FIXED_MAX ? FIXED_MAX : x < -FIXED_MAX ? -FIXED_MAX : x;
        const int32_t q = (int32_t)(held * FIXED);
        ramp += (int64_t)len * q - box; /* weights len, len - 1, .. 1 on the last len frames */
        box += (int64_t)q - b->line[pos];
        b->line[pos] = q;
        if (++pos == len)
            pos = 0;
        buf[i] = x - (float)ramp * b->scale;
    }
    b->box = box;
    b->ramp = ramp;
    b->pos = pos;
    b->carry = last >= 0 ? len + 1 - (frames - 1 - last) : b->carry - frames;
    if (b->carry < 0)
        b->carry = 0;
}
