/* Small shared pieces: monotonic clock and button names. */
#include "app.h"

#include <SDL.h>

static Uint64 clock_start, clock_freq;

void clock_init(void)
{
    clock_freq = SDL_GetPerformanceFrequency();
    clock_start = SDL_GetPerformanceCounter();
}

uint64_t clock_us(void)
{
    Uint64 d = SDL_GetPerformanceCounter() - clock_start;
    /* split to avoid overflow of d * 1e6 */
    return (uint64_t)(d / clock_freq) * 1000000u + (uint64_t)((d % clock_freq) * 1000000u / clock_freq);
}

const char *button_name(int b)
{
    static const char *names[BTN_COUNT] = {
        "Up", "Down", "Left", "Right",
        "North", "East", "South", "West",
        "L1", "L2", "R1", "R2",
        "Start", "Select"
    };
    return b >= 0 && b < BTN_COUNT ? names[b] : "?";
}
