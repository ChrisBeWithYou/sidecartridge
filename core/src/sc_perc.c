/* Clap and hand percussion: the part all engines share.
 *
 * A clap is not one burst but a few palms close together, a shaker swells before it stops, and the
 * jingles of a tambourine rattle after the stroke. All three are the same thing: a noise that is
 * struck again a few times before it decays. The chips did it by writing the volume again from the
 * driver's tick, so it is a list of 4-bit levels on a 240 Hz tick here, counted from note on, and
 * every engine reads the same list. The machine kit's palms are even, people's are not. */
#include "sc_perc.h"
#include "sc_pcm.h"

enum { ONSET_NONE = 0, ONSET_EVEN, ONSET_HANDS, ONSET_TWO, ONSET_SOFT, ONSET_SHAKE, ONSET_FLICK, ONSET_JINGLE,
       ONSET_COUNT };

static const sc_onset k_onset[ONSET_COUNT] = {
    [ONSET_EVEN]   = { 9, { 15, 6, 1, 15, 6, 1, 15, 6, 1 } }, /* 12.5 ms apart */
    [ONSET_HANDS]  = { 7, { 11, 3, 15, 5, 1, 13, 4 } },       /* nobody is quite together */
    [ONSET_TWO]    = { 3, { 12, 4, 1 } },
    [ONSET_SOFT]   = { 2, { 7, 3 } },                         /* a brush laid on the head, not struck */
    [ONSET_SHAKE]  = { 3, { 3, 6, 10 } },                     /* the grains fly, then land */
    [ONSET_FLICK]  = { 1, { 6 } },
    [ONSET_JINGLE] = { 4, { 15, 6, 11, 5 } },
};

/* own, tight, machine, brush, hand */
static const uint8_t k_clap[SC_PERC_KITS] = { ONSET_HANDS, ONSET_TWO, ONSET_EVEN, ONSET_SOFT, ONSET_HANDS };
static const uint8_t k_shaker[SC_PERC_KITS] = { ONSET_SHAKE, ONSET_FLICK, ONSET_NONE, ONSET_SHAKE, ONSET_SHAKE };
static const uint8_t k_jingle[SC_PERC_KITS] = { ONSET_JINGLE, ONSET_FLICK, ONSET_NONE, ONSET_JINGLE, ONSET_JINGLE };

const sc_onset *sc__onset(uint8_t kind) { return &k_onset[kind < ONSET_COUNT ? kind : ONSET_NONE]; }

int sc__perc_kit(uint8_t voice)
{
    voice = sc__pcm_base(voice);
    return voice >= SC_VOICE_KIT && voice < SC_VOICE_KIT + SC_KIT_BANKED ? 1 + voice - SC_VOICE_KIT : 0;
}

uint8_t sc__onset_of(uint8_t voice, uint8_t drum)
{
    const int kit = sc__perc_kit(voice);
    return drum == SC_BAND_DV_CLAP ? k_clap[kit] : drum == SC_BAND_DV_SHAKER ? k_shaker[kit]
         : drum == SC_BAND_DV_TAMBOURINE ? k_jingle[kit] : (uint8_t)ONSET_NONE;
}

float sc__onset_at(const sc_onset *o, uint32_t frame, uint32_t sample_rate)
{
    const uint32_t at = frame * SC_ONSET_HZ, step = at / sample_rate;
    if (step >= o->count)
        return 1.0f;
    const float here = (float)o->level[step] * (1.0f / 15.0f);
    const float next = step + 1u < o->count ? (float)o->level[step + 1u] * (1.0f / 15.0f) : 1.0f;
    return next < here ? here + (next - here) * (float)(at % sample_rate) / (float)sample_rate : here;
}
