/* Chord tone classification: role and inclusion rank per pitch class. */
#include "band_theory.h"

#include "band_tables.h"

int sc_band_classify_tones(int root_pc, const uint8_t *iv, int n,
                           sc_band_tone out[SC_BAND_MAX_TONES])
{
    unsigned mask = 0;
    for (int i = 0; i < n; ++i) mask |= 1u << (iv[i] % 12);

    const int maj3 = (mask >> 4) & 1u, min3 = (mask >> 3) & 1u, p5 = (mask >> 7) & 1u;
    const int dim7 = !(mask & (3u << 10)) && (mask & (1u << 9)) && min3 && (mask & (1u << 6));
    const int has_7th = (mask & (3u << 10)) != 0 || dim7;

    unsigned seen = 0;
    int count = 0;
    for (int i = 0; i < n; ++i) {
        const int t = iv[i] % 12;
        if (seen & (1u << t)) continue;
        seen |= 1u << t;

        int kind, rank;
        switch (t) {
        case 0:  kind = SC_BAND_TONE_ROOT; rank = 0; break;
        case 1:  kind = SC_BAND_TONE_B9;   rank = 3; break;
        case 2:  kind = SC_BAND_TONE_9;    rank = 4; break;
        case 3:  /* a raised 9th when the major 3rd is there too */
            kind = maj3 ? SC_BAND_TONE_S9 : SC_BAND_TONE_3RD;
            rank = maj3 ? 3 : 1;
            break;
        case 4:  kind = SC_BAND_TONE_3RD;  rank = 1; break;
        case 5:  /* clashes with a major 3rd, a colour otherwise */
            kind = SC_BAND_TONE_11;
            rank = maj3 ? SC_BAND_RANK_AVOID : 3;
            break;
        case 6:
            kind = p5 ? SC_BAND_TONE_S11 : SC_BAND_TONE_B5;
            rank = p5 ? 3 : 2;
            break;
        case 7:  /* completes a triad, first to go once there is a 7th */
            kind = SC_BAND_TONE_5TH;
            rank = has_7th ? 5 : 1;
            break;
        case 8:
            kind = p5 ? SC_BAND_TONE_B13 : SC_BAND_TONE_S5;
            rank = p5 ? 3 : 2;
            break;
        case 9:
            kind = dim7 ? SC_BAND_TONE_DIM7 : SC_BAND_TONE_13;
            rank = dim7 ? 1 : 3;
            break;
        default: kind = SC_BAND_TONE_7TH;  rank = 1; break; /* 10, 11 */
        }
        out[count].iv = (uint8_t)t;
        out[count].pc = (uint8_t)(((root_pc % 12) + 12 + t) % 12);
        out[count].kind = (uint8_t)kind;
        out[count].rank = (uint8_t)rank;
        ++count;
    }
    return count;
}

int sc_band_tone_order(uint8_t kind)
{
    return kind < SC_BAND_VOICE_ORDER_COUNT ? sc_band_voice_order[kind].rank : 9;
}
