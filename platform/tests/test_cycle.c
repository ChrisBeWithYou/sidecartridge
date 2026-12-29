/* The cycle material's geometry: the plasma, its palette, the bands and the road. No SDL. */
#include "cycle_shape.h"

#include <math.h>
#include <stdio.h>

static int checks, failures;

#define CHECK(c)                                                                  \
    do {                                                                          \
        ++checks;                                                                 \
        if (!(c)) {                                                               \
            ++failures;                                                           \
            printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);          \
        }                                                                         \
    } while (0)

/* Every colour has a part of the picture, neighbours are close in the palette, and it is not a chessboard. */
static void test_plasma(void)
{
    int seen[CYCLE_COLOURS] = { 0 }, runs = 0;
    for (int y = 0; y < 18; ++y)
        for (int x = 0; x < 40; ++x) {
            const int c = cycle_plasma(x, y, 40);
            CHECK(c >= 0 && c < CYCLE_COLOURS);
            ++seen[c];
            runs += x == 0 || cycle_plasma(x - 1, y, 40) != c;
        }
    for (int c = 0; c < CYCLE_COLOURS; ++c)
        CHECK(seen[c] > 10);
    CHECK(runs < 600);
    (void)cycle_plasma(3, 3, 0);
}

static void test_tone(void)
{
    for (int colours = CYCLE_BANDS; colours <= CYCLE_COLOURS; colours += CYCLE_COLOURS - CYCLE_BANDS)
        for (int on = -30; on < 30; ++on) {
            float top = 0.0f, low = 1.0f;
            for (int i = 0; i < colours; ++i) {
                const float t = cycle_tone(i, on, colours), next = cycle_tone(i + 1, on, colours);
                CHECK(t >= 0.0f && t <= 1.0f && fabsf(t - next) < 1.01f / (float)(colours / 2));
                CHECK(t == cycle_tone(i + 1, on + 1, colours)); /* moving on is all it does */
                CHECK(t == cycle_tone(i, on + colours, colours));
                top = fmaxf(top, t);
                low = fminf(low, t);
            }
            CHECK(top == 1.0f && low == 0.0f);
        }
}

static void test_bands(void)
{
    static const float square[8] = { 10, 20, 50, 20, 50, 60, 10, 60 };
    float p[8], q[8];
    cycle_inset(square, 4, 30.0f, 40.0f, 0, p);
    for (int i = 0; i < 8; ++i)
        CHECK(p[i] == square[i]);
    for (int b = 1; b < CYCLE_BANDS; ++b) {
        cycle_inset(square, 4, 30.0f, 40.0f, b, q);
        for (int i = 0; i < 4; ++i)
            CHECK(fabsf(q[2 * i] - 30.0f) < fabsf(p[2 * i] - 30.0f) && fabsf(q[2 * i] - 30.0f) > 1.0f);
        for (int i = 0; i < 8; ++i)
            p[i] = q[i];
    }
}

static void test_road(void)
{
    CHECK(cycle_row(0, 14) == 0.0f && cycle_row(14, 14) == 1.0f && cycle_row(3, 0) == 0.0f);
    for (int k = 1; k < 14; ++k)
        CHECK(cycle_row(k + 1, 14) - cycle_row(k, 14) > cycle_row(k, 14) - cycle_row(k - 1, 14) - 1e-6f);
}

int main(void)
{
    test_plasma();
    test_tone();
    test_bands();
    test_road();
    printf("test_cycle: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
