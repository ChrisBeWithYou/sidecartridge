/* Swing and lean. See band_feel.h. */
#include "band_feel.h"

#include "sc/sc.h"

int sc_band_swing_from_pct(uint8_t swing_pct)
{
    int pct = swing_pct < 50 ? 50 : swing_pct > 75 ? 75 : swing_pct;
    return pct == 67 ? 667 : pct * 10; /* two thirds, where a triplet falls */
}

int64_t sc_band_swing_tick(int64_t tick, int permille, uint8_t grid)
{
    if (permille == 500)
        return tick;
    int64_t pair = grid == 8 ? SC_PPQ : SC_PPQ / 2;
    int64_t half = pair / 2;
    int64_t x = tick % pair;
    if (x < 0)
        x += pair;
    int64_t base = tick - x;
    /* One division per result: rounding the two terms apart could pull a late tick of the
     * pair one tick before its straight position. */
    if (x < half)
        return base + x * permille / 500;
    return base + (pair * permille + 2 * (x - half) * (1000 - permille)) / 1000;
}

int64_t sc_band_triplet_tick(int64_t tick, int permille)
{
    const int64_t last = SC_PPQ * 2 / 3;
    int64_t x = tick % SC_PPQ;
    if (x < 0)
        x += SC_PPQ;
    const int64_t base = tick - x;
    if (x < last)
        return base + x * permille * 3 / 2000;
    return base + (SC_PPQ * permille + 3 * (x - last) * (1000 - permille)) / 1000;
}

int sc_band_swing_eased(double bpm)
{
    static const int at[4][2] = { { 140, 667 }, { 176, 640 }, { 200, 620 }, { 220, 600 } };
    if (bpm <= at[0][0])
        return at[0][1];
    for (int i = 1; i < 4; ++i)
        if (bpm < at[i][0])
            return at[i][1] + (int)((at[i][0] - bpm) * (at[i - 1][1] - at[i][1]) /
                                    (at[i][0] - at[i - 1][0]));
    return at[3][1];
}

void sc_band_swing_note(int64_t *tick, int32_t *length, int permille, uint8_t grid)
{
    int64_t end = sc_band_swing_tick(*tick + *length, permille, grid);
    *tick = sc_band_swing_tick(*tick, permille, grid);
    *length = end > *tick ? (int32_t)(end - *tick) : 1;
}

int32_t sc_band_lean_frames(int timing_ms, uint32_t sample_rate)
{
    return sc_band_us_frames(timing_ms * 1000, sample_rate);
}

int32_t sc_band_us_frames(int32_t us, uint32_t sample_rate)
{
    int64_t n = (int64_t)us * (int64_t)sample_rate;
    return (int32_t)((n >= 0 ? n + 500000 : n - 500000) / 1000000);
}
