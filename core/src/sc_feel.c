/* Feel: how a part is played. Milestone 1 implements the grid-tight feel only.
 * Every sc_feel field is carried through untouched; the random source is passed
 * in so later feels draw from the part's seeded stream without format changes. */
#include "sc_internal.h"

static const uint16_t k_accent_velocity[3] = {
    38000u, /* weak */
    47000u, /* medium */
    56000u  /* strong */
};

void sc_feel_apply(const sc_feel *feel, sc_note *notes, int count, sc_pcg32 *rng,
                   uint32_t sample_rate)
{
    (void)rng;
    (void)sample_rate;
    int pct = feel->length_pct;
    if (pct == 0)  pct = 100; /* unset field: full length */
    if (pct < 10)  pct = 10;
    if (pct > 120) pct = 120;

    for (int i = 0; i < count; ++i) {
        sc_note *n = &notes[i];
        uint8_t a = n->accent > 2 ? 2 : n->accent;
        n->offset_frames = 0;
        n->velocity = k_accent_velocity[a];
        int64_t len = ((int64_t)n->length_ticks * pct) / 100;
        n->length_ticks = (int32_t)(len < 1 ? 1 : len);
    }
}
