/* The order of the chips; see chip_order.h. */
#include "chip_order.h"

#include "sc/sc.h"

static const unsigned char order[SC_ENGINE_COUNT] = {
    SC_ENGINE_SID,  /* 1982 */
    SC_ENGINE_CHIP, /* 1983 */
    SC_ENGINE_QUAD, /* 1989, but of the 8-bit generation */
    SC_ENGINE_OPL,  /* 1985 */
    SC_ENGINE_FM,   /* 1988 */
    SC_ENGINE_SAMPLER, /* 1990 */
    SC_ENGINE_DISC, /* 1994 */
    SC_ENGINE_CART, /* 1996 */
    SC_ENGINE_WAVE  /* today: always last */
};

int chip_at(int place)
{
    const int n = SC_ENGINE_COUNT;
    return order[(place % n + n) % n];
}

int chip_place(int engine)
{
    for (int i = 0; i < SC_ENGINE_COUNT; ++i)
        if (order[i] == engine)
            return i;
    return 0;
}

int chip_step(int engine, int by)
{
    return chip_at(chip_place(engine) + by);
}
