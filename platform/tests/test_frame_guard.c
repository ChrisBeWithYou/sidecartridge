/* The slow-frame guard: effects go after a slow stretch, come back after a calm one, and do not flicker. */
#include "frame_guard.h"

#include <stdio.h>

static int checks, failures;
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); } } while (0)

static int run(frame_guard *f, double ms, int frames)
{
    int changes = 0;
    for (int i = 0; i < frames; ++i)
        changes += frame_guard_step(f, ms, 14.0);
    return changes;
}

int main(void)
{
    frame_guard f = { 0, 0, 0, 0 };
    CHECK(run(&f, 20.0, GUARD_OVER - 1) == 0 && !f.reduced);
    CHECK(run(&f, 2.0, 1) == 0 && run(&f, 20.0, GUARD_OVER - 1) == 0 && !f.reduced); /* in a row */
    CHECK(run(&f, 20.0, 1) == 1 && f.reduced);
    CHECK(run(&f, 12.0, 5000) == 0 && f.reduced); /* within the budget, but not by enough */
    CHECK(run(&f, 2.0, GUARD_CALM - 1) == 0 && run(&f, 2.0, 1) == 1 && !f.reduced);
    int changes = 0; /* slow whenever the full picture is drawn: ten minutes at 60 frames a second */
    for (int i = 0; i < 36000; ++i)
        changes += frame_guard_step(&f, f.reduced ? 2.0 : 20.0, 14.0);
    CHECK(changes >= 4 && changes <= 18);
    CHECK(f.wait == GUARD_LONG);
    printf("test_frame_guard: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
