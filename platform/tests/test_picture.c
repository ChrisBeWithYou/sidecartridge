/* The geometry of GATE and LEDGES: see picture_shape.h. */
#include "picture_shape.h"

#include <math.h>
#include <stdio.h>

static int checks, failures;

#define CHECK(c)                                                    \
    do {                                                            \
        ++checks;                                                   \
        if (!(c)) {                                                 \
            ++failures;                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);     \
        }                                                           \
    } while (0)

static int near_to(double a, double b) { return fabs(a - b) < 0.01; }

int main(void)
{
    static const uint8_t len[4] = { 16, 8, 8, 32 };
    static sc_song song;
    stage_position pos;
    picture_chord c[8];

    sc_song_demo(&song);
    song.chord_count = 4;
    for (int i = 0; i < 4; ++i) {
        song.chords[i].length_16ths = len[i];
        song.chords[i].push = 0;
    }
    sc_song_compile(&song);

    /* at every 16th: the chords follow each other without a gap, right round the loop */
    for (int t = 0; t < 64; ++t) {
        stage_position_at(&song, t * SC_TICKS_PER_16, &pos);
        const int n = picture_ahead(&song, &pos, 16.0 * SC_PPQ, c, 8);
        CHECK(n >= 2 && n <= 8);
        CHECK(c[0].slot == pos.chord && c[1].slot == pos.next && c[0].from <= 0.0 && c[0].to > 0.0);
        for (int i = 1; i < n; ++i) {
            CHECK(near_to(c[i].from, c[i - 1].to) && c[i].slot == (c[i - 1].slot + 1) % 4);
            CHECK(near_to(c[i].to - c[i].from, len[c[i].slot] * SC_TICKS_PER_16));
        }
        CHECK(n == 8 || c[n - 1].to >= 16.0 * SC_PPQ);
    }
    stage_position_at(NULL, 0.0, &pos);
    CHECK(picture_ahead(&song, &pos, 1e9, c, 8) == 0);

    /* a gate grows all the way and is there exactly on the change */
    CHECK(near_to(gate_radius(0.0), GATE_R) && near_to(gate_radius(1.0), GATE_R / 6.0));
    for (int i = 0; i < 100; ++i)
        CHECK(gate_radius(0.02 * i) > gate_radius(0.02 * (i + 1)));
    for (int n = 2; n <= 7; ++n)
        for (int i = 0; i < n; ++i) {
            float x, y;
            gate_corner(i, n, 100.0f, &x, &y);
            CHECK(near_to(sqrt((double)(x * x + y * y)), 100.0));
            if (n > 2 && i == 0)
                CHECK(near_to(x, 0.0) && near_to(y, -100.0));
            if (n == 2)
                CHECK(near_to(y, 0.0) && (i ? x > 0.0f : x < 0.0f));
        }

    /* a note has one height in a key, the key's own is the lowest */
    for (int key = 0; key < 12; ++key)
        for (int pc = 0; pc < 12; ++pc) {
            CHECK(near_to(ledge_y(pc, key), ledge_y(pc + 48, key)) && ledge_y(pc, key) <= LEDGE_LOW);
            CHECK(ledge_y(key, key) >= ledge_y(pc, key) && ledge_y(pc, key) > -60.0f);
        }
    CHECK(near_to(ledge_x(0.0, 100.0f), LEDGE_NOW));
    CHECK(near_to(ledge_x(4.0 * SC_PPQ, 100.0f) - LEDGE_NOW, LEDGE_BAR));
    CHECK(near_to(ledge_x(4.0 * SC_PPQ, 200.0f) - LEDGE_NOW, 0.75 * LEDGE_BAR));
    printf("test_picture: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
