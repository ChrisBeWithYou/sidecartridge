/* A full queue: notes still end and the held chord is still let go. Plain C, no SDL. */
#include "late_cmds.h"

#include <stdio.h>
#include <stdlib.h>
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

static float x[2 * 256];
static sc_stats st;

static void render(sc_engine *e, int blocks)
{
    while (blocks--)
        sc_engine_render(e, x, 256);
    sc_engine_stats(e, &st);
}

static sc_cmd of(uint8_t type, uint8_t pitch)
{
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = type;
    if (type == SC_CMD_NOTE_ON || type == SC_CMD_NOTE_OFF) {
        c.u.live.seat = SC_SEAT_LEAD;
        c.u.live.pitch = pitch;
        c.u.live.velocity = type == SC_CMD_NOTE_ON ? 50000 : 0;
    }
    return c;
}

static void fill(sc_engine *e)
{
    const sc_cmd c = of(SC_CMD_NOTE_OFF, 1); /* ends nothing */
    while (sc_engine_post(e, &c)) {}
}

int main(void)
{
    static sc_song song;
    static late_cmds l;
    const sc_config cfg = { 48000, 256 };
    const size_t need = sc_engine_size(&cfg);
    void *mem = malloc(need);
    sc_engine *e = mem ? sc_engine_init(mem, need, &cfg) : NULL;
    if (!e)
        return 2;
    sc_song_demo(&song);
    sc_song_compile(&song);
    sc_cmd c = of(SC_CMD_SONG, 0);
    c.u.song = &song;
    CHECK(late_post(&l, e, &c));
    render(e, 2);

    /* a note whose end finds no room */
    c = of(SC_CMD_NOTE_ON, 72);
    CHECK(late_post(&l, e, &c) && l.n == 0);
    render(e, 20);
    CHECK(st.voices_active > 0);
    fill(e);
    c = of(SC_CMD_NOTE_OFF, 72);
    CHECK(late_post(&l, e, &c) && l.n == 1);
    c = of(SC_CMD_NOTE_ON, 74);
    CHECK(!late_post(&l, e, &c) && l.n == 1); /* a start does not wait */
    late_flush(&l, e);
    CHECK(l.n == 1);
    render(e, 1);
    late_flush(&l, e);
    CHECK(l.n == 0);
    render(e, 1200);
    CHECK(st.voices_active == 0);

    /* a chord let go, and one held after that: the last word counts, in its place among the notes */
    c = of(SC_CMD_HOLD_CHORD, 0);
    CHECK(late_post(&l, e, &c));
    render(e, 1);
    CHECK(st.chord_down);
    fill(e);
    c = of(SC_CMD_RELEASE_CHORD, 0);
    CHECK(late_post(&l, e, &c) && l.n == 1);
    render(e, 1);
    CHECK(st.chord_down);
    late_flush(&l, e);
    render(e, 1);
    CHECK(!st.chord_down && l.n == 0);
    fill(e);
    c = of(SC_CMD_HOLD_CHORD, 0);
    CHECK(late_post(&l, e, &c));
    c = of(SC_CMD_NOTE_OFF, 72);
    CHECK(late_post(&l, e, &c));
    c = of(SC_CMD_RELEASE_CHORD, 0);
    CHECK(late_post(&l, e, &c) && l.n == 2 && l.cmd[0].type == SC_CMD_NOTE_OFF);

    /* what waits goes in before what comes */
    render(e, 1);
    c = of(SC_CMD_HOLD_CHORD, 0);
    CHECK(late_post(&l, e, &c) && l.n == 0);
    render(e, 1);
    CHECK(st.chord_down);

    /* no room here either */
    fill(e);
    c = of(SC_CMD_NOTE_OFF, 60);
    for (int i = 0; i < 3 * LATE_CMDS; ++i)
        CHECK(late_post(&l, e, &c));
    CHECK(l.n == 1); /* one end is enough for a note */
    for (int i = 0; i < LATE_CMDS; ++i) {
        c = of(SC_CMD_NOTE_OFF, (uint8_t)i);
        CHECK(late_post(&l, e, &c));
    }
    c.u.live.seat = SC_SEAT_ARP;
    CHECK(!late_post(&l, e, &c) && l.n == LATE_CMDS);
    c = of(SC_CMD_HOLD_CHORD, 0); /* but there is for the chord */
    CHECK(late_post(&l, e, &c));
    c = of(SC_CMD_RELEASE_CHORD, 0);
    CHECK(late_post(&l, e, &c) && l.n == LATE_CMDS + 1);
    render(e, 1);
    late_flush(&l, e);
    render(e, 1);
    CHECK(l.n == 0 && !st.chord_down);

    free(mem);
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
