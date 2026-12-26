/* Small shared pieces: monotonic clock and button names. */
#include "app.h"

#include <SDL.h>

#include <limits.h>

static Uint64 clock_start, clock_freq;

void clock_init(void)
{
    clock_freq = SDL_GetPerformanceFrequency();
    clock_start = SDL_GetPerformanceCounter();
}

static int          sound_rate; /* 0: the wall clock. Written before the threads that read it start */
static uint64_t     sound_base;
static SDL_atomic_t sound_frames, sound_until[CLOCK_HOLDERS];

void clock_by_sound(int rate)
{
    sound_base = clock_us();
    for (int i = 0; i < CLOCK_HOLDERS; ++i)
        clock_let_go(i);
    SDL_AtomicSet(&sound_until[CLOCK_MAIN], 0);
    sound_rate = rate;
}

void clock_hold_at(int who, uint64_t t_us)
{
    const uint64_t us = t_us > sound_base ? t_us - sound_base : 0u;
    const uint64_t frame = (us * (uint64_t)sound_rate + 999999u) / 1000000u;
    SDL_AtomicSet(&sound_until[who], frame < INT_MAX ? (int)frame : INT_MAX);
}

void clock_let_go(int who)
{
    SDL_AtomicSet(&sound_until[who], INT_MAX);
}

int clock_held(void)
{
    if (!sound_rate)
        return 0;
    for (int i = 0; i < CLOCK_HOLDERS; ++i)
        if (SDL_AtomicGet(&sound_frames) >= SDL_AtomicGet(&sound_until[i]))
            return 1;
    return 0;
}

void clock_rendered(uint32_t frames)
{
    if (sound_rate)
        SDL_AtomicAdd(&sound_frames, (int)frames);
}

uint64_t clock_us(void)
{
    if (sound_rate)
        return sound_base + (uint64_t)SDL_AtomicGet(&sound_frames) * 1000000u / (uint64_t)sound_rate;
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
