/* When a chord held on the low keys is read, and what replaces what. Plain C, no SDL. */
#include "chord_hand.h"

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

#define MS 1000u

static midi_keys k;
static chord_hand h;
static hand_beat beat;
static uint64_t pressed;

static void fresh(void)
{
    memset(&k, 0, sizeof k);
    memset(&h, 0, sizeof h);
    memset(&beat, 0, sizeof beat);
}

static hand_news step(double ms)
{
    pressed = 12345;
    return chord_hand_step(&h, &k, 0, SC_MODE_MAJOR, &beat, (uint64_t)(ms * MS), &pressed);
}

static hand_news key(double ms, int on, int note)
{
    midi_event e;
    midi_note out[MIDI_NOTES_MAX];
    memset(&e, 0, sizeof e);
    e.t_us = (uint64_t)(ms * MS);
    e.keyboard = 1;
    e.kind = (uint8_t)(on < 0 ? MIDI_GONE : on ? MIDI_ON : MIDI_OFF);
    e.note = (uint8_t)note;
    e.velocity = 90;
    const hand_news before = step(ms);
    midi_keys_event(&k, &e, 3, 0, out);
    return before ? before : step(ms);
}

static double due(void) { return (double)chord_hand_due(&h, &k, &beat) / MS; }

/* The chord that is held, by the name it has in C. */
static int is(const char *want)
{
    char name[SC_SYMBOL_MAX];
    sc_chord c;
    memset(&c, 0, sizeof c);
    memcpy(c.h, h.now.h, sizeof c.h);
    sc_chord_symbol(&c, h.now.key_root, h.now.key_mode, SC_SYMBOL_FULL, name, NULL);
    if (h.held && !strcmp(name, want))
        return 1;
    printf("held %d: %s, not %s\n", h.held, name, want);
    return 0;
}

static void test_waits(void)
{
    fresh();
    CHECK(due() == 0.0 && step(5) == HAND_SAME);
    CHECK(key(100, 1, 50) == HAND_SAME); /* one key is a chord, after 50 ms */
    CHECK(due() == 150.0);
    CHECK(step(149.9) == HAND_SAME);
    CHECK(step(150) == HAND_HOLD && is("Dm") && pressed == 100 * MS);
    CHECK(step(150) == HAND_SAME && due() == 0.0);
    CHECK(key(300, 0, 50) == HAND_RELEASE && step(301) == HAND_SAME);
    /* three, rolled: 25 ms after the last, and played when the first was */
    key(400, 1, 48);
    key(430, 1, 52);
    CHECK(due() == 455.0);
    key(450, 1, 55);
    CHECK(due() == 475.0 && step(474) == HAND_SAME);
    CHECK(step(475) == HAND_HOLD && is("C") && pressed == 400 * MS);
    /* on top */
    key(600, 1, 59);
    CHECK(step(625) == HAND_HOLD && is("Cmaj7") && pressed == 600 * MS);
    /* lifting renames nothing, and only the last finger lets go */
    CHECK(key(700, 0, 48) == HAND_SAME && step(800) == HAND_SAME && is("Cmaj7"));
    key(810, 0, 52);
    key(820, 0, 55);
    CHECK(key(830, 0, 59) == HAND_RELEASE);
    /* a stab: whole, and let go at once */
    key(900, 1, 53);
    key(901, 1, 57);
    key(902, 1, 60 - 12);
    key(910, 0, 53);
    key(910, 0, 57);
    key(910, 0, 48);
    CHECK(step(927) == HAND_HOLD && is("F") && step(927) == HAND_RELEASE);
}

static void test_replacing(void)
{
    fresh();
    key(0, 1, 48);
    key(0, 1, 52);
    key(0, 1, 55);
    CHECK(step(25) == HAND_HOLD && is("C"));
    /* a finger that is lifted and comes down again, or slips: one or two keys against a whole chord */
    key(100, 0, 52);
    key(110, 0, 55);
    key(120, 1, 50);
    CHECK(step(170) == HAND_SAME && is("C"));
    key(200, 0, 50);
    key(210, 1, 52); /* C E: two, with C still down */
    CHECK(step(260) == HAND_SAME && is("C"));
    key(300, 0, 48);
    key(300, 0, 52); /* everything up */
    CHECK(!h.held);
    key(310, 1, 57);
    CHECK(step(360) == HAND_HOLD && is("Am"));
    key(400, 1, 48); /* one key replaces nothing whole: Am from A, then A and C */
    CHECK(step(425) == HAND_SAME && is("Am"));
    key(450, 1, 52);
    CHECK(step(475) == HAND_SAME && h.status == SC_FIND_CHORD); /* the same chord, now a whole one */
    /* a new whole chord replaces it though a key of the old one stays */
    key(500, 0, 57);
    key(510, 1, 55);
    CHECK(step(535) == HAND_HOLD && is("C"));
    /* no chord: nothing changes */
    key(600, 1, 49);
    key(600, 1, 50);
    key(600, 1, 51);
    key(600, 1, 53);
    key(600, 1, 54);
    CHECK(step(625) == HAND_LOST && is("C") && h.lost);
    CHECK(key(700, -1, 0) == HAND_RELEASE && !h.lost); /* the plug */
}

static void test_window(void)
{
    /* beats at 1000, 1500, ...: the window is 90 ms, and a chord is read for them until 130 */
    fresh();
    beat.playing = 1;
    beat.at_us = 5000.0 * MS;
    beat.long_us = 500.0 * MS;
    /* a slow roll from just before the beat: at the end of the window three are there */
    key(1080, 1, 48);
    CHECK(due() == 1130.0);
    key(1095, 1, 52);
    key(1115, 1, 55);
    CHECK(due() == 1130.0);
    CHECK(step(1130) == HAND_HOLD && is("C") && pressed == 1080 * MS);
    CHECK(step(1131) == HAND_SAME && due() == 1140.0);
    key(1135, 1, 58); /* one more: corrects it, by its own time */
    CHECK(step(1160) == HAND_HOLD && is("C7") && pressed == 1135 * MS);
    key(1300, -1, 0);

    /* only two are there: they do not land, the whole chord takes the next beat */
    key(1580, 1, 57);
    key(1612, 1, 48);
    CHECK(due() == 1630.0);
    CHECK(step(1630) == HAND_SAME && !h.held && k.waiting);
    key(1632, 1, 52);
    CHECK(step(1657) == HAND_HOLD && is("Am") && pressed == 0);
    key(1700, -1, 0);

    /* one key that has settled in time lands */
    key(2060, 1, 50);
    CHECK(due() == 2110.0 && step(2110) == HAND_HOLD && is("Dm") && pressed == 2060 * MS);
    key(2200, -1, 0);
    /* one that has not is for the next beat */
    key(2585, 1, 50);
    CHECK(due() == 2630.0 && step(2630) == HAND_SAME && due() == 2635.0);
    CHECK(step(2635) == HAND_HOLD && pressed == 0);
    key(2700, -1, 0);
    /* later than the window: it was for the next beat all along, and its window is far away */
    key(3091, 1, 50);
    CHECK(due() == 3141.0 && step(3141) == HAND_HOLD && pressed == 3091 * MS);
    key(3200, -1, 0);
    /* fast: a quarter of a beat is shorter than 90 ms */
    beat.long_us = 200.0 * MS;
    key(4049, 1, 50);
    CHECK(due() == 4090.0);
    key(4060, -1, 0);
    CHECK(due() == 0.0 && step(4200) == HAND_SAME);
    /* stopped: no window */
    beat.playing = 0;
    key(5085, 1, 50);
    CHECK(due() == 5135.0);
}

int main(void)
{
    test_waits();
    test_replacing();
    test_window();
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
