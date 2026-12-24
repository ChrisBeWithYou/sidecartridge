/* Feel: how a seat is played. Implemented: the grid-tight feel (velocity from the
 * accent or the note's own, length_pct) and loose_ms. Randomness is stateless: each note's
 * value is a hash of
 * the seat's take seed, the seat, the note's tick and its voice index, so every loop
 * repeat is identical and a render is reproducible from any starting point. */
#include "sc_internal.h"

static const uint16_t k_accent_velocity[3] = {
    38000u, /* weak */
    47000u, /* medium */
    56000u  /* strong */
};

void sc_feel_apply(const sc_feel *feel, sc_note *notes, int count, uint32_t take_seed,
                   uint32_t sample_rate)
{
    int pct = feel->length_pct;
    if (pct == 0)  pct = 100; /* unset field: full length */
    if (pct < 10)  pct = 10;
    if (pct > 120) pct = 120;
    uint32_t loose_frames = (uint32_t)(((uint64_t)feel->loose_ms * sample_rate) / 1000u);

    for (int i = 0; i < count; ++i) {
        sc_note *n = &notes[i];
        uint8_t a = n->accent > 2 ? 2 : n->accent;
        n->offset_frames = 0;
        if (loose_frames > 0) {
            uint32_t h = sc_note_hash(take_seed, n->seat, n->tick, n->voice_index,
                                      SC_STREAM_TIMING);
            int32_t off = sc_hash_spread(h, loose_frames);
            if (off < 0 && (n->flags & SC_NOTE_ANCHOR))
                off = 0; /* anchors are never moved early */
            n->offset_frames = off;
        }
        n->velocity = n->velocity == 0
                          ? k_accent_velocity[a]
                          : (uint16_t)((uint32_t)n->velocity * k_accent_velocity[2] / 65535u);
        int64_t len = ((int64_t)n->length_ticks * pct) / 100;
        n->length_ticks = (int32_t)(len < 1 ? 1 : len);
    }
}
