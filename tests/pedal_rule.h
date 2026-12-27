/* What a bass note of a pedal may be: the tonic of the key (or its fifth) under any chord, or the bass
 * the chord states, whatever the chord's own scale says. A move may pass through another note of the
 * key, but not where a chord begins. */
#ifndef SC_TEST_PEDAL_RULE_H
#define SC_TEST_PEDAL_RULE_H

#include "band_bass.h"
#include "sc_internal.h"

static inline bool pedal_rule(const sc_song *s, const sc_harmony_frame *f, const sc_band_bass_note *n, bool strike)
{
    const uint8_t *scale = sc_mode_scale(s->key_mode);
    const int home = s->key_root + ((n->hold & SC_BAND_B_FIFTH) ? scale[4] : 0);
    if (n->pitch % 12 == (f->bass_iv ? f->bass_pc : home % 12))
        return true;
    for (int i = 0; i < 7 && !strike; ++i)
        if ((n->pitch + 120 - s->key_root) % 12 == scale[i])
            return true;
    return false;
}

/* A figure of tied notes alone stands still for as long as its note does. */
static inline bool only_tied(int figure)
{
    const sc_band_bass_figure *f = &sc_band_bass_figures[figure];
    for (int i = 0; i < f->steps; ++i) {
        const uint8_t flags = sc_band_bass_steps[f->offset + i].flags;
        if (flags && !(flags & SC_BAND_B_TIE))
            return false;
    }
    return f->steps > 0;
}

/* The note that sounds at a tick, or NULL. */
static inline const sc_band_bass_note *sounding(const sc_band_bass_plan *p, int32_t tick)
{
    for (int i = p->count - 1; i >= 0; --i)
        if (p->note[i].tick <= tick)
            return p->note[i].tick + p->note[i].length > tick ? &p->note[i] : NULL;
    return NULL;
}

#endif
