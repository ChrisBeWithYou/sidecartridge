/* MIDI keyboards without a keyboard: messages, what the keys mean, and which ports are listened to.
 * Plain C, no SDL. */
#include "midi_event.h"
#include "midi_keys.h"
#include "midi_ports.h"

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

/* ---- Messages ------------------------------------------------------------------------ */

static int is(const midi_event *e, int kind, int note, int velocity)
{
    return e->kind == kind && e->note == note && e->velocity == velocity;
}

/* Parses bytes and returns how many events came; the last in *e. */
static int feed(midi_parser *p, const uint8_t *b, int n, midi_event *e)
{
    int got = 0;
    midi_event x;
    memset(&x, 0, sizeof x);
    for (int i = 0; i < n; ++i)
        if (midi_parse(p, b[i], &x)) {
            *e = x;
            ++got;
        }
    return got;
}
#define FEED(...) feed(&p, (const uint8_t[]){ __VA_ARGS__ }, (int)sizeof((const uint8_t[]){ __VA_ARGS__ }), &e)

static void test_messages(void)
{
    midi_event e;
    memset(&e, 0, sizeof e);
    CHECK(midi_message(0x90, 60, 100, &e) && is(&e, MIDI_ON, 60, 100));
    CHECK(midi_message(0x90, 60, 0, &e) && is(&e, MIDI_OFF, 60, 0));
    CHECK(midi_message(0x80, 60, 64, &e) && is(&e, MIDI_OFF, 60, 0));
    CHECK(midi_message(0x9F, 0, 1, &e) && is(&e, MIDI_ON, 0, 1)); /* any channel */
    CHECK(!midi_message(0x99, 60, 100, &e)); /* but the tenth */
    CHECK(!midi_message(0x89, 60, 0, &e));
    CHECK(!midi_message(0xB9, 123, 0, &e));
    CHECK(midi_message(0xB0, 64, 63, &e) && is(&e, MIDI_PEDAL, 0, 0));
    CHECK(midi_message(0xB0, 64, 64, &e) && is(&e, MIDI_PEDAL, 0, 1));
    CHECK(midi_message(0xB0, 120, 0, &e) && e.kind == MIDI_LET_GO);
    CHECK(midi_message(0xB3, 123, 0, &e) && e.kind == MIDI_LET_GO);
    static const uint8_t none[] = { 0xA0, 0xC0, 0xD0, 0xE0, 0xF0, 0xF8, 0xFE, 0xFF };
    for (size_t i = 0; i < sizeof none; ++i)
        CHECK(!midi_message(none[i], 64, 127, &e));
    for (uint8_t c = 0; c < 128; ++c)
        CHECK(midi_message(0xB0, c, 127, &e) == (c == 64 || c == 120 || c == 123));
}

static void test_parser(void)
{
    midi_parser p;
    midi_event e;
    memset(&p, 0, sizeof p);
    memset(&e, 0, sizeof e);
    CHECK(FEED(60, 100) == 0); /* the end of something that began before */
    CHECK(FEED(0x90, 60, 100) == 1 && is(&e, MIDI_ON, 60, 100));
    CHECK(FEED(64, 90, 67, 80) == 2 && is(&e, MIDI_ON, 67, 80)); /* running status */
    CHECK(FEED(60, 0) == 1 && is(&e, MIDI_OFF, 60, 0));
    CHECK(FEED(0xF8, 62, 0xFE, 0xF8, 70, 0xFE) == 1 && is(&e, MIDI_ON, 62, 70)); /* clock inside */
    CHECK(FEED(0x90, 0xF8, 65, 71) == 1 && is(&e, MIDI_ON, 65, 71));
    CHECK(FEED(0xF0, 1, 2, 3, 4, 0xF7) == 0); /* system-exclusive, and no running status after it */
    CHECK(FEED(60, 100) == 0);
    CHECK(FEED(0xC0, 5, 6, 7) == 0);
    CHECK(FEED(0xD0, 5, 6, 0x90, 61, 9) == 1 && is(&e, MIDI_ON, 61, 9));
    CHECK(FEED(0x90, 60, 0x80, 60, 0) == 1 && is(&e, MIDI_OFF, 60, 0)); /* a message cut short */
    CHECK(FEED(0xE0, 0, 64, 0xB0, 1, 127, 64, 127) == 1 && is(&e, MIDI_PEDAL, 0, 1));
    CHECK(FEED(0xF2, 60, 100) == 0);
}

static void test_line(void)
{
    uint8_t b[MIDI_LINE_BYTES];
    CHECK(midi_line("90 3C 64", b) == 3 && b[0] == 0x90 && b[1] == 60 && b[2] == 100);
    CHECK(midi_line("  90 3c 64 3e 64 \r\n", b) == 5 && b[3] == 62);
    CHECK(midi_line("90 3C 64 # middle C", b) == 3);
    CHECK(midi_line("gone", b) == 0 && midi_line("gone # bye\n", b) == 0);
    /* what else a line of a script can say */
    static const char *const other[] = { "", "# 90", "Up", "Down", "L1", "East+", "shot 90.bmp", "size 640x480",
                                         "reset", "goner", "903C64", "90 3", "3C 64", "90 3C 6G" };
    for (size_t i = 0; i < sizeof other / sizeof other[0]; ++i)
        CHECK(midi_line(other[i], b) == -1);
    char many[4 * MIDI_LINE_BYTES] = "";
    for (int i = 0; i < MIDI_LINE_BYTES + 1; ++i)
        memcpy(many + 3 * i, "90 ", 4);
    CHECK(midi_line(many, b) == -1);
}

/* ---- Keys ---------------------------------------------------------------------------- */

static midi_keys k;
static midi_note out[MIDI_NOTES_MAX];

static int key(uint64_t ms, int keyboard, int kind, int note, int velocity)
{
    midi_event e;
    memset(&e, 0, sizeof e);
    e.t_us = ms * 1000u;
    e.keyboard = (uint16_t)keyboard;
    e.kind = (uint8_t)kind;
    e.note = (uint8_t)note;
    e.velocity = (uint8_t)velocity;
    return midi_keys_event(&k, &e, 3, 0, out);
}

static int said(int i, int on, int pitch)
{
    return out[i].on == on && out[i].pitch == pitch && out[i].seat == 3;
}

static void test_melody(void)
{
    memset(&k, 0, sizeof k);
    CHECK(key(0, 1, MIDI_ON, 60, 127) == 1 && said(0, 1, 60) && out[0].velocity == 65535);
    CHECK(midi_keys_sounds(&k, 3, 60) && !midi_keys_sounds(&k, 2, 60) && !midi_keys_sounds(&k, 3, 61));
    CHECK(key(1, 1, MIDI_ON, 72, 1) == 1 && out[0].velocity > 16000 && out[0].velocity < 17000);
    CHECK(key(2, 1, MIDI_OFF, 60, 0) == 1 && said(0, 0, 60));
    CHECK(key(2, 1, MIDI_OFF, 60, 0) == 0); /* twice */
    CHECK(key(2, 2, MIDI_OFF, 72, 0) == 0); /* not its key */
    CHECK(key(3, 1, MIDI_ON, 72, 90) == 2 && said(0, 0, 72) && said(1, 1, 72)); /* struck again */
    /* the same key on two keyboards: it ends with the second */
    CHECK(key(4, 2, MIDI_ON, 72, 90) == 1);
    CHECK(key(5, 1, MIDI_OFF, 72, 0) == 0);
    CHECK(key(6, 2, MIDI_OFF, 72, 0) == 1 && said(0, 0, 72));
    /* a seventh ends the oldest */
    for (int i = 0; i < MIDI_MELODY; ++i)
        CHECK(key(10, 1, MIDI_ON, 60 + i, 90) == 1);
    CHECK(key(11, 1, MIDI_ON, 80, 90) == 2 && said(0, 0, 60) && said(1, 1, 80));
    CHECK(key(11, 1, MIDI_OFF, 60, 0) == 0);
    CHECK(key(12, 1, MIDI_LET_GO, 0, 0) == MIDI_MELODY);
    CHECK(!midi_keys_sounds(&k, 3, 80));
    /* a note ends where it began, whatever the octave and the seat are by then */
    midi_event e;
    memset(&e, 0, sizeof e);
    e.keyboard = 1;
    e.kind = MIDI_ON;
    e.note = 62;
    e.velocity = 90;
    CHECK(midi_keys_event(&k, &e, 5, 1, out) == 1 && out[0].pitch == 74 && out[0].seat == 5);
    CHECK(key(20, 1, MIDI_OFF, 62, 0) == 1 && out[0].pitch == 74 && out[0].seat == 5 && !out[0].on);
    e.note = 127;
    CHECK(midi_keys_event(&k, &e, 5, 1, out) == 0); /* above the highest note */
    /* the split */
    CHECK(key(21, 1, MIDI_ON, 59, 90) == 0);
    e.kind = MIDI_ON;
    e.keyboard = 0;
    CHECK(midi_keys_event(&k, &e, 5, 0, out) == 0);
}

static void test_pedal(void)
{
    memset(&k, 0, sizeof k);
    key(0, 1, MIDI_ON, 60, 90);
    CHECK(key(1, 1, MIDI_PEDAL, 0, 1) == 0);
    CHECK(key(2, 1, MIDI_OFF, 60, 0) == 0 && midi_keys_sounds(&k, 3, 60));
    CHECK(key(3, 1, MIDI_ON, 60, 90) == 2 && said(0, 0, 60) && said(1, 1, 60)); /* struck again, held */
    CHECK(key(4, 1, MIDI_ON, 64, 90) == 1);
    CHECK(key(5, 1, MIDI_OFF, 64, 0) == 0);
    CHECK(key(6, 2, MIDI_PEDAL, 0, 0) == 0); /* another keyboard's pedal */
    CHECK(key(7, 1, MIDI_PEDAL, 0, 0) == 1 && said(0, 0, 64)); /* the key that is down goes on */
    CHECK(key(8, 1, MIDI_OFF, 60, 0) == 1 && said(0, 0, 60));
    /* unplugged with the pedal down */
    key(9, 1, MIDI_PEDAL, 0, 1);
    key(9, 1, MIDI_ON, 65, 90);
    key(9, 1, MIDI_ON, 67, 90);
    key(9, 1, MIDI_OFF, 67, 0);
    CHECK(key(10, 1, MIDI_GONE, 0, 0) == 2);
    CHECK(key(11, 3, MIDI_ON, 65, 90) == 1);
    CHECK(key(12, 3, MIDI_OFF, 65, 0) == 1); /* a new one starts with its pedal up */
}

#define K(n) ((uint64_t)1 << (n))

static int chord(uint64_t ms, uint64_t *keys)
{
    *keys = 0;
    return (int)midi_keys_chord(&k, ms * 1000u, keys);
}

static void test_chord_keys(void)
{
    uint64_t m;
    memset(&k, 0, sizeof k);
    CHECK(chord(0, &m) == MIDI_CHORD_SAME);
    /* one key waits longer */
    CHECK(key(100, 1, MIDI_ON, 48, 90) == 0);
    CHECK(k.waiting && midi_keys_peek(&k) == K(48));
    CHECK(chord(149, &m) == MIDI_CHORD_SAME);
    CHECK(chord(150, &m) == MIDI_CHORD_READ && m == K(48) && !k.waiting);
    CHECK(chord(151, &m) == MIDI_CHORD_SAME);
    /* more on top, rolled: the wait begins anew with each */
    key(200, 1, MIDI_ON, 52, 90);
    key(220, 1, MIDI_ON, 55, 90);
    CHECK(chord(244, &m) == MIDI_CHORD_SAME);
    CHECK(chord(245, &m) == MIDI_CHORD_READ && m == (K(48) | K(52) | K(55)));
    /* lifting changes nothing until nothing is held */
    key(300, 1, MIDI_OFF, 48, 0);
    key(300, 1, MIDI_OFF, 52, 0);
    CHECK(chord(400, &m) == MIDI_CHORD_SAME && midi_keys_peek(&k) == K(55));
    key(410, 1, MIDI_OFF, 55, 0);
    CHECK(chord(410, &m) == MIDI_CHORD_OVER);
    CHECK(chord(411, &m) == MIDI_CHORD_SAME);
    /* a stab shorter than the wait is whole, and over at once */
    key(500, 1, MIDI_ON, 45, 90);
    key(505, 1, MIDI_ON, 48, 90);
    key(510, 1, MIDI_OFF, 45, 0);
    key(515, 1, MIDI_OFF, 48, 0);
    CHECK(chord(529, &m) == MIDI_CHORD_SAME);
    CHECK(chord(530, &m) == MIDI_CHORD_READ && m == (K(45) | K(48)));
    CHECK(chord(530, &m) == MIDI_CHORD_OVER);
    /* what was let go after the wait does not count for the next chord */
    key(600, 1, MIDI_ON, 40, 90);
    CHECK(chord(650, &m) == MIDI_CHORD_READ);
    key(700, 1, MIDI_OFF, 40, 0);
    key(710, 1, MIDI_ON, 41, 90);
    CHECK(chord(760, &m) == MIDI_CHORD_READ && m == K(41));
    /* the pedal keeps the chord alive but adds no keys */
    key(800, 1, MIDI_PEDAL, 0, 1);
    key(810, 1, MIDI_OFF, 41, 0);
    CHECK(chord(900, &m) == MIDI_CHORD_SAME && midi_keys_peek(&k) == 0);
    key(910, 1, MIDI_ON, 43, 90);
    CHECK(chord(960, &m) == MIDI_CHORD_READ && m == K(43));
    key(970, 1, MIDI_OFF, 43, 0);
    key(980, 1, MIDI_PEDAL, 0, 0);
    CHECK(chord(980, &m) == MIDI_CHORD_OVER);
}

static void test_two_keyboards(void)
{
    uint64_t m;
    memset(&k, 0, sizeof k);
    key(0, 1, MIDI_ON, 48, 90);
    key(1, 2, MIDI_ON, 52, 90);
    CHECK(chord(26, &m) == MIDI_CHORD_READ && m == (K(48) | K(52)));
    key(30, 1, MIDI_GONE, 0, 0);
    CHECK(chord(30, &m) == MIDI_CHORD_SAME && midi_keys_peek(&k) == K(52));
    key(31, 2, MIDI_GONE, 0, 0);
    CHECK(chord(31, &m) == MIDI_CHORD_OVER);
    /* unplugged while the chord arrives: there is none */
    key(40, 3, MIDI_ON, 48, 90);
    key(41, 3, MIDI_GONE, 0, 0);
    CHECK(!k.waiting && chord(200, &m) == MIDI_CHORD_SAME);
    /* also when its keys were let go before that */
    key(210, 3, MIDI_ON, 48, 90);
    key(211, 3, MIDI_OFF, 48, 0);
    key(212, 3, MIDI_GONE, 0, 0);
    CHECK(!k.waiting && chord(280, &m) == MIDI_CHORD_SAME);
    /* each takes only its own strikes along, also of the same key */
    key(281, 6, MIDI_ON, 48, 90);
    key(282, 7, MIDI_ON, 48, 90);
    key(283, 7, MIDI_OFF, 48, 0);
    key(284, 7, MIDI_ON, 52, 90);
    key(285, 6, MIDI_GONE, 0, 0);
    CHECK(chord(289, &m) == MIDI_CHORD_SAME && midi_keys_peek(&k) == (K(48) | K(52)));
    key(290, 7, MIDI_LET_GO, 0, 0);
    CHECK(!k.waiting);
    /* everybody lets go: keyboard 0 */
    key(300, 4, MIDI_ON, 48, 90);
    key(300, 5, MIDI_ON, 70, 90);
    CHECK(chord(350, &m) == MIDI_CHORD_READ);
    CHECK(key(360, 0, MIDI_LET_GO, 0, 0) == 1 && said(0, 0, 70));
    CHECK(chord(360, &m) == MIDI_CHORD_OVER);
    /* keyboards that come and go for ever find room */
    for (int i = 10; i < 200; ++i) {
        CHECK(key(400, i, MIDI_ON, 60, 90) == 1);
        CHECK(key(400, i, MIDI_GONE, 0, 0) == 1);
    }
}

/* ---- Ports ----------------------------------------------------------------------------- */

static midi_found found(const char *key_, int audio, int a)
{
    midi_found f;
    memset(&f, 0, sizeof f);
    snprintf(f.key, sizeof f.key, "%s", key_);
    snprintf(f.name, sizeof f.name, "%s", key_);
    f.audio = audio;
    f.a = a;
    return f;
}

static void test_ports(void)
{
    static midi_ports p;
    midi_port_change c[2 * MIDI_PORTS_MAX];
    midi_found f[MIDI_PORTS_MAX + 2];
    memset(&p, 0, sizeof p);
    CHECK(midi_ports_look(&p, NULL, 0, c) == 0);
    f[0] = found("keys", 0, 0);
    f[1] = found("sampler", 1, 1);
    CHECK(midi_ports_look(&p, f, 2, c) == 2);
    CHECK(c[0].todo == PORT_TO_OPEN && !c[0].again && c[1].todo == PORT_LEFT_ALONE);
    midi_ports_opened(&p, c[0].slot);
    CHECK(p.port[c[0].slot].keyboard == 1);
    CHECK(midi_ports_look(&p, f, 2, c) == 0);
    /* another one before it: the same keyboard has another number */
    f[2] = f[0];
    f[2].a = 5;
    f[0] = found("pads", 0, 0);
    CHECK(midi_ports_look(&p, f, 3, c) == 1 && c[0].todo == PORT_TO_OPEN);
    midi_ports_refused(&p, c[0].slot);
    CHECK(midi_ports_any_refused(&p));
    CHECK(midi_ports_look(&p, f, 3, c) == 1 && c[0].todo == PORT_TO_OPEN && c[0].again);
    midi_ports_opened(&p, c[0].slot);
    CHECK(p.port[c[0].slot].keyboard == 2 && !midi_ports_any_refused(&p));
    /* unplugged, and back: another id */
    CHECK(midi_ports_look(&p, f, 2, c) == 1 && c[0].todo == PORT_TO_CLOSE && c[0].gone && c[0].keyboard == 1);
    CHECK(midi_ports_look(&p, f, 3, c) == 1 && c[0].todo == PORT_TO_OPEN);
    midi_ports_opened(&p, c[0].slot);
    CHECK(p.port[c[0].slot].keyboard == 3);
    /* its sound output shows up later than its keys */
    f[0].audio = 1;
    CHECK(midi_ports_look(&p, f, 3, c) == 2 && c[0].todo == PORT_TO_CLOSE && !c[0].gone && c[0].keyboard == 2);
    CHECK(c[1].todo == PORT_LEFT_ALONE);
    CHECK(midi_ports_look(&p, f, 3, c) == 0);
    CHECK(midi_ports_look(&p, NULL, 0, c) == 1 && c[0].keyboard == 3);

    memset(&p, 0, sizeof p); /* the switch */
    p.audio_too = 1;
    CHECK(midi_ports_look(&p, f, 3, c) == 3);
    for (int i = 0; i < 3; ++i)
        CHECK(c[i].todo == PORT_TO_OPEN);

    memset(&p, 0, sizeof p); /* more than there is room for, all changing at once */
    for (int i = 0; i < MIDI_PORTS_MAX + 2; ++i) {
        char name[16];
        snprintf(name, sizeof name, "a%d", i);
        f[i] = found(name, 0, i);
    }
    CHECK(midi_ports_look(&p, f, MIDI_PORTS_MAX + 2, c) == MIDI_PORTS_MAX);
    for (int i = 0; i < MIDI_PORTS_MAX; ++i) {
        midi_ports_opened(&p, c[i].slot);
        f[i].key[0] = 'b';
    }
    CHECK(midi_ports_look(&p, f, MIDI_PORTS_MAX, c) == 2 * MIDI_PORTS_MAX && c[0].todo == PORT_TO_CLOSE);
}

int main(void)
{
    test_messages();
    test_parser();
    test_line();
    test_melody();
    test_pedal();
    test_chord_keys();
    test_two_keyboards();
    test_ports();
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
