/* The effects' pictures and their places in the row. Plain C, no SDL. */
#include "fx_shape.h"

#include <stdio.h>
#include <string.h>

static int checks, failures;

#define CHECK(c)                                                                  \
    do {                                                                          \
        ++checks;                                                                 \
        if (!(c)) {                                                               \
            ++failures;                                                           \
            printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);          \
        }                                                                         \
    } while (0)

/* Room for one to four effects, on every screen, with whole units and nothing past the row. */
static void test_layout(void)
{
    static const struct { int w, h, unit; } row[3] = { { 508, 242, 2 }, { 588, 242, 2 }, { 588, 342, 3 } };
    for (int z = 0; z < 3; ++z)
        for (int shown = 1; shown <= FX_PLACES; ++shown) {
            fx_places p;
            fx_layout(row[z].w, row[z].h, shown, &p);
            const int side = p.unit * FX_UNITS, last = p.panel_x[shown - 1] + p.panel_w;
            CHECK(p.unit == row[z].unit && side <= p.panel_w && p.panel_w % 2 == 0);
            CHECK(p.panel_x[0] >= 0 && last <= row[z].w);
            CHECK(p.panel_x[0] - (row[z].w - last) <= 1 && (row[z].w - last) - p.panel_x[0] <= 1); /* in the middle */
            for (int i = 1; i < shown; ++i)
                CHECK(p.panel_x[i] >= p.panel_x[i - 1] + p.panel_w + 6);
            CHECK(p.picture_x >= 0 && p.picture_y > p.panel_y && p.panel_y >= 28);
            CHECK(p.name_y >= p.picture_y + side && p.pips_y >= p.name_y + 16);
            CHECK(p.zero_x >= 3 && p.pips_x + (FX_STEPS - 1) * FX_PIP_PITCH + FX_PIP <= p.panel_w - 3);
            CHECK(p.pips_y + FX_PIP + 9 <= p.line_y && p.line_y + FX_LINE_H <= row[z].h);
        }
    for (int w = 640; w <= 720; w += 80) { /* four groups of 104 in a strip, clear of its name */
        CHECK(fx_strip_x(w, 0) >= 100);
        for (int i = 1; i < FX_PLACES; ++i)
            CHECK(fx_strip_x(w, i) >= fx_strip_x(w, i - 1) + 110);
        CHECK(fx_strip_x(w, FX_PLACES - 1) + 41 + 11 * FX_STEPS <= w - 32);
    }
}

static void test_space(void)
{
    for (int k = 0; k <= FX_STEPS; ++k) {
        const fx_square *q = &fx_space_shape[k];
        CHECK(q->x >= 0 && q->y >= 4 && q->x + q->size <= FX_UNITS && q->y + q->size <= FX_UNITS);
        CHECK(q->x % 2 == 0 && q->y % 2 == 0 && q->size % 2 == 0 && q->size > 0); /* on the coarse grid */
        if (k) { /* further off: smaller or as small, higher, to the right */
            CHECK(q->size <= q[-1].size && q->y < q[-1].y && q->x > q[-1].x);
        }
    }
    for (int i = 0; i < 3; ++i) {
        const fx_square *q = &fx_space_room[i];
        CHECK(q->x >= 0 && q->y >= 0 && q->x + q->size <= FX_UNITS && q->y + q->size <= FX_UNITS);
    }
    CHECK(fx_space_rooms(0, 0) == 1 && fx_space_rooms(1, 0) == 3 && fx_space_rooms(FX_STEPS, 0) == 3);
    for (int n = 0; n <= FX_STEPS; ++n) /* hardware mode: no room, and the echo comes back once */
        CHECK(fx_space_repeats(n, 0) == n && fx_space_repeats(n, 1) == (n > 0) && fx_space_rooms(n, 1) == 0);
    for (int on = 0; on < 2; ++on)
        for (int i = 0; i < 3; ++i) {
            const fx_square *q = &fx_hard_shape[on][i];
            CHECK(q->x >= 0 && q->x + q->size <= FX_UNITS && q->y >= 4 && q->y + q->size <= FX_FLOOR);
            CHECK(!i || q->x >= q[-1].x + q->size); /* side by side */
        }
    CHECK(fx_hard_shape[1][0].x == 0 && fx_hard_shape[1][2].x + fx_hard_shape[1][2].size == FX_UNITS);
    /* the thing sounds on the beat, each repeat a sixteenth after the one before */
    CHECK(fx_space_since(0.0, 0) == 0.0 && fx_space_since(4.0, 0) == 0.0 && fx_space_since(5.5, 0) == 1.5);
    CHECK(fx_space_since(1.0, 1) == 0.0 && fx_space_since(0.5, 1) == 3.5 && fx_space_since(15.5, 6) == 1.5);
}

static void test_tone(void)
{
    int all[FX_STEPS + 1][FX_COLUMNS], gone[FX_STEPS + 1];
    for (int n = 0; n <= FX_STEPS; ++n) {
        int most = 0, lifted[FX_COLUMNS];
        gone[n] = fx_tone_heights(n, 0, all[n]);
        for (int i = 0; i < FX_COLUMNS; ++i) {
            CHECK(all[n][i] > 0 && all[n][i] <= FX_UNITS);
            most = all[n][i] > most ? all[n][i] : most;
            all[n][i] = (all[n][i] + 1) / 2 * 2; /* as the coarse looks draw it */
        }
        CHECK(n ? most > FX_LEVEL : most == FX_LEVEL); /* off: open and flat */
        for (int k = 0; k < n; ++k) {
            CHECK(memcmp(all[k], all[n], sizeof all[n]) != 0); /* each step is another picture */
            CHECK(gone[n] < gone[k]); /* and takes more from the right */
        }
        (void)fx_tone_heights(n, 2, lifted);
        int up = 0;
        for (int i = 0; i < FX_COLUMNS; ++i) {
            CHECK(lifted[i] <= FX_UNITS);
            up += lifted[i];
        }
        int rest = 0, plain[FX_COLUMNS];
        (void)fx_tone_heights(n, 0, plain);
        for (int i = 0; i < FX_COLUMNS; ++i)
            rest += plain[i];
        CHECK(n ? up > rest : up == rest); /* nothing to lift when it is off */
    }
}

static void test_pump(void)
{
    int all[FX_STEPS + 1][FX_COLUMNS];
    for (int n = 0; n <= FX_STEPS; ++n) {
        int low = FX_LEVEL;
        fx_pump_heights(n, all[n]);
        for (int i = 0; i < FX_COLUMNS; ++i) {
            CHECK(all[n][i] > 0 && all[n][i] <= FX_LEVEL && (n || all[n][i] == FX_LEVEL)); /* off: flat */
            low = all[n][i] < low ? all[n][i] : low;
            all[n][i] = (all[n][i] + 1) / 2 * 2; /* as the coarse looks draw it */
        }
        for (int k = 0; k < n; ++k)
            CHECK(memcmp(all[k], all[n], sizeof all[n]) != 0); /* each step is another picture */
        for (int k = 0; k < FX_KICKS; ++k) {
            const int x = fx_kick_x(k), on = fx_kick_y(n, 1.0), up = fx_kick_y(n, 0.0);
            CHECK(x >= 0 && x % 2 == 0 && x + FX_KICK <= FX_UNITS && up >= 0 && up < on && on % 2 == 0 && up % 2 == 0);
            for (int i = x / 2; i < (x + FX_KICK) / 2; ++i) /* on the beat it stands on the floor of the dip */
                CHECK(on + FX_KICK == FX_UNITS - all[n][i] && all[n][i] == (low + 1) / 2 * 2);
            CHECK(x == 0 || all[n][x / 2 - 1] == FX_LEVEL); /* it has come all the way back before each */
        }
    }
    CHECK(fx_kick_y(3, -1.0) == fx_kick_y(3, 0.0) && fx_kick_y(3, 2.0) == fx_kick_y(3, 1.0));
}

static void test_small(void)
{
    for (int e = 0; e < FX_STOPS; ++e) {
        int part[3] = { 0, 0, 0 }, edge = 0;
        for (int y = 0; y < FX_SMALL; ++y)
            for (int x = 0; x < FX_SMALL; ++x) {
                const int v = fx_small_at(e, x, y, 0), o = fx_small_at(e, x, y, 1);
                part[v]++;
                edge += o;
                CHECK(!o || v == 1);
            }
        CHECK(part[1] > 20 && part[2] > 5 && edge > 10 && edge < part[1]); /* on and off differ in shape */
    }
    CHECK(fx_small_at(-1, 0, 0, 0) == 0 && fx_small_at(FX_STOPS, 0, 13, 0) == 0 && fx_small_at(0, 14, 0, 0) == 0);
}

int main(void)
{
    test_layout();
    test_space();
    test_tone();
    test_pump();
    test_small();
    printf("test_fx: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
