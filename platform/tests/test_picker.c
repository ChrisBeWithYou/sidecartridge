/* The press grammar, the band picker's state, the binding table and the output put back at
 * exit. Plain C, no SDL. */
#include "bindings.h"
#include "font.h"
#include "keys_shape.h"
#include "motion.h"
#include "picker.h"
#include "chip_order.h"
#include "style_order.h"
#include "press.h"
#include "route.h"
#include "stage_model.h"

#include <ctype.h>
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

/* ---- Press sequences ------------------------------------------------------------- */

typedef struct step { int ms, button, down; } step;

/* Replays a sequence and writes what it meant, for example "L1+ L1- L1!" for a tap and
 * "Up+/L1" for a press inside the L1 layer. */
static const char *replay(int tap_ms, const step *q, int n)
{
    static char text[256];
    press_state s;
    size_t len = 0;
    text[0] = '\0';
    press_init(&s, tap_ms);
    for (int i = 0; i < n; ++i) {
        press out[2];
        int k = press_feed(&s, q[i].button, q[i].down, 5000000u + (uint64_t)q[i].ms * 1000u, out);
        for (int j = 0; j < k; ++j) {
            static const char *const names[BTN_COUNT] = { "Up", "Down", "Left", "Right", "N", "E",
                                                          "S", "W", "L1", "L2", "R1", "R2",
                                                          "Start", "Select" };
            len += (size_t)snprintf(text + len, sizeof text - len, "%s%s%c", len ? " " : "",
                                    names[out[j].button], "+-!"[out[j].kind]);
            if (out[j].layer != PRESS_NO_LAYER)
                len += (size_t)snprintf(text + len, sizeof text - len, "/%s",
                                        out[j].layer == PRESS_SPENT ? "-" : names[out[j].layer]);
        }
    }
    CHECK(s.held != 0 || (s.first == PRESS_NO_LAYER && s.clean == 0)); /* nothing sticks */
    return text;
}

#define REPLAY(want, ...)                                                         \
    do {                                                                          \
        static const step q_[] = { __VA_ARGS__ };                                 \
        const char *got_ = replay(PRESS_TAP_MS, q_, (int)(sizeof q_ / sizeof q_[0])); \
        ++checks;                                                                 \
        if (strcmp(got_, want) != 0) {                                            \
            ++failures;                                                           \
            printf("%s:%d: wanted \"%s\", got \"%s\"\n", __FILE__, __LINE__, want, got_); \
        }                                                                         \
    } while (0)

static void test_press(void)
{
    /* a tap, and the same press just inside and just outside the window */
    REPLAY("L1+ L1- L1!", { 0, BTN_L1, 1 }, { 90, BTN_L1, 0 });
    REPLAY("L1+ L1- L1!", { 0, BTN_L1, 1 }, { 249, BTN_L1, 0 });
    REPLAY("L1+ L1-", { 0, BTN_L1, 1 }, { 250, BTN_L1, 0 });
    /* a long look at nothing: no tap, and the next tap works */
    REPLAY("L1+ L1- L1+ L1- L1!", { 0, BTN_L1, 1 }, { 900, BTN_L1, 0 }, { 1000, BTN_L1, 1 },
           { 1080, BTN_L1, 0 });

    /* hold and a button: it belongs to the layer at once, however fast, and there is no tap */
    REPLAY("L1+ Up+/L1 Up-/L1 L1-", { 0, BTN_L1, 1 }, { 5, BTN_UP, 1 }, { 60, BTN_UP, 0 },
           { 100, BTN_L1, 0 });
    REPLAY("L1+ Up+/L1 Up-/L1 S+/L1 S-/L1 L1-", { 0, BTN_L1, 1 }, { 400, BTN_UP, 1 },
           { 460, BTN_UP, 0 }, { 600, BTN_SOUTH, 1 }, { 640, BTN_SOUTH, 0 }, { 700, BTN_L1, 0 });
    /* release order: the shoulder first; the button still ends in the layer it began in */
    REPLAY("R1+ S+/R1 R1- S-/R1", { 0, BTN_R1, 1 }, { 40, BTN_SOUTH, 1 }, { 80, BTN_R1, 0 },
           { 200, BTN_SOUTH, 0 });

    /* a button, then the shoulder: the button keeps its plain meaning, its release too, and
     * the shoulder can still be a tap, since nothing went down while it was held */
    REPLAY("S+ L1+ S- L1-", { 0, BTN_SOUTH, 1 }, { 100, BTN_L1, 1 }, { 500, BTN_SOUTH, 0 },
           { 600, BTN_L1, 0 });
    REPLAY("S+ L1+ L1- L1! S-", { 0, BTN_SOUTH, 1 }, { 100, BTN_L1, 1 }, { 180, BTN_L1, 0 },
           { 400, BTN_SOUTH, 0 });
    REPLAY("S+ L1+ S- L1- L1!", { 0, BTN_SOUTH, 1 }, { 100, BTN_L1, 1 }, { 140, BTN_SOUTH, 0 },
           { 180, BTN_L1, 0 });

    /* both shoulders, in every order of release: never a tap; the first keeps the layer and
     * hands it over when it goes */
    REPLAY("L1+ R1+/L1 R1-/L1 L1-", { 0, BTN_L1, 1 }, { 20, BTN_R1, 1 }, { 60, BTN_R1, 0 },
           { 90, BTN_L1, 0 });
    REPLAY("L1+ R1+/L1 L1- R1-/L1", { 0, BTN_L1, 1 }, { 20, BTN_R1, 1 }, { 60, BTN_L1, 0 },
           { 90, BTN_R1, 0 });
    REPLAY("L1+ R1+/L1 N+/L1 L1- W+/R1 N-/L1 W-/R1 R1-/L1", { 0, BTN_L1, 1 }, { 20, BTN_R1, 1 },
           { 50, BTN_NORTH, 1 }, { 80, BTN_L1, 0 }, { 120, BTN_WEST, 1 }, { 140, BTN_NORTH, 0 },
           { 160, BTN_WEST, 0 }, { 200, BTN_R1, 0 });

    /* the melody first: L1 is its octave, never the mutes, and the notes go on in it */
    REPLAY("R1+ S+/R1 L1+/R1 W+/R1 S-/R1 L1-/R1 W-/R1 R1-", { 0, BTN_R1, 1 }, { 50, BTN_SOUTH, 1 },
           { 90, BTN_L1, 1 }, { 120, BTN_WEST, 1 }, { 150, BTN_SOUTH, 0 }, { 170, BTN_L1, 0 },
           { 180, BTN_WEST, 0 }, { 200, BTN_R1, 0 });
    REPLAY("R1+ L1+/R1 L1-/R1 R1-", { 0, BTN_R1, 1 }, { 30, BTN_L1, 1 }, { 60, BTN_L1, 0 },
           { 90, BTN_R1, 0 }); /* and no tap of either comes out of it */
    /* R1 let go first: the L1 still held opens no mutes until it is up and pressed again */
    REPLAY("R1+ L1+/R1 R1- S+/- S-/- L1-/R1 L1+ S+/L1 S-/L1 L1-", { 0, BTN_R1, 1 },
           { 30, BTN_L1, 1 }, { 200, BTN_R1, 0 }, { 230, BTN_SOUTH, 1 }, { 260, BTN_SOUTH, 0 },
           { 300, BTN_L1, 0 }, { 400, BTN_L1, 1 }, { 430, BTN_SOUTH, 1 }, { 460, BTN_SOUTH, 0 },
           { 500, BTN_L1, 0 });
    /* both taps */
    REPLAY("R1+ R1- R1! L1+ L1- L1!", { 0, BTN_R1, 1 }, { 90, BTN_R1, 0 }, { 150, BTN_L1, 1 },
           { 240, BTN_L1, 0 });

    /* Select combinations are never taps, whichever goes down first */
    REPLAY("Select+ L1+ L1- Select-", { 0, BTN_SELECT, 1 }, { 60, BTN_L1, 1 }, { 100, BTN_L1, 0 },
           { 140, BTN_SELECT, 0 });
    REPLAY("L1+ Select+/L1 Select-/L1 L1-", { 0, BTN_L1, 1 }, { 30, BTN_SELECT, 1 },
           { 60, BTN_SELECT, 0 }, { 90, BTN_L1, 0 });

    REPLAY("R1+ Select+/R1 Select-/R1 S+/R1 S-/R1 R1-", { 0, BTN_R1, 1 }, { 30, BTN_SELECT, 1 },
           { 60, BTN_SELECT, 0 }, { 80, BTN_SOUTH, 1 }, { 95, BTN_SOUTH, 0 }, { 110, BTN_R1, 0 });
    REPLAY("Select+ R1+ S+/- S-/- R1- Select-", { 0, BTN_SELECT, 1 }, { 30, BTN_R1, 1 }, { 60, BTN_SOUTH, 1 },
           { 80, BTN_SOUTH, 0 }, { 95, BTN_R1, 0 }, { 110, BTN_SELECT, 0 });

    /* L2 has a tap too, however slow, and only with nothing pressed meanwhile; a button on its way
     * up when it goes down does not matter. Inside a layer or with Select it is only a button. */
    REPLAY("L2+ L2- L2!", { 0, BTN_L2, 1 }, { 60, BTN_L2, 0 });
    REPLAY("L2+ L2- L2!", { 0, BTN_L2, 1 }, { 480, BTN_L2, 0 });
    REPLAY("Right+ L2+ Right- L2- L2!", { 0, BTN_RIGHT, 1 }, { 40, BTN_L2, 1 }, { 60, BTN_RIGHT, 0 },
           { 120, BTN_L2, 0 });
    REPLAY("L2+ W+ L2- W-", { 0, BTN_L2, 1 }, { 40, BTN_WEST, 1 }, { 90, BTN_L2, 0 }, { 120, BTN_WEST, 0 });
    REPLAY("R1+ L2+/R1 L2-/R1 R1-", { 0, BTN_R1, 1 }, { 40, BTN_L2, 1 }, { 90, BTN_L2, 0 },
           { 120, BTN_R1, 0 });
    REPLAY("Select+ L2+ L2- Select-", { 0, BTN_SELECT, 1 }, { 40, BTN_L2, 1 }, { 90, BTN_L2, 0 },
           { 120, BTN_SELECT, 0 });
    REPLAY("L2+ L1+ L1- L1! L2-", { 0, BTN_L2, 1 }, { 40, BTN_L1, 1 }, { 90, BTN_L1, 0 }, { 120, BTN_L2, 0 });

    /* the same button from two sources is one press; a stray release means nothing */
    REPLAY("L1+ L1- L1!", { 0, BTN_L1, 1 }, { 10, BTN_L1, 1 }, { 50, BTN_L1, 0 },
           { 60, BTN_L1, 0 });

    /* the window is a setting, within reason */
    static const step slow[] = { { 0, BTN_L1, 1 }, { 380, BTN_L1, 0 } };
    CHECK(!strcmp(replay(400, slow, 2), "L1+ L1- L1!"));
    CHECK(!strcmp(replay(300, slow, 2), "L1+ L1-"));
    press_state s;
    press_init(&s, 0);
    CHECK(s.tap_us == PRESS_TAP_MIN_MS * 1000u);
    press_init(&s, 9999);
    CHECK(s.tap_us == PRESS_TAP_MAX_MS * 1000u);
}

static void test_layer_and_repeat(void)
{
    const uint32_t dirs = (1u << BTN_LEFT) | (1u << BTN_RIGHT);
    press_state s;
    press out[2];
    press_init(&s, 250);
    press_feed(&s, BTN_L1, 1, 1000000u, out);
    CHECK(!press_layer_open(&s, BTN_L1, 1100000u)); /* might still be a tap */
    CHECK(press_layer_open(&s, BTN_L1, 1250000u) && !press_layer_open(&s, BTN_R1, 1250000u));
    press_feed(&s, BTN_LEFT, 1, 1100000u, out);
    CHECK(press_layer_open(&s, BTN_L1, 1100000u)); /* a second button settles it */
    CHECK(press_repeat(&s, dirs, 9000000u) == -1); /* mutes never repeat */
    press_feed(&s, BTN_LEFT, 0, 1200000u, out);
    press_feed(&s, BTN_L1, 0, 1300000u, out);

    press_feed(&s, BTN_RIGHT, 1, 2000000u, out);
    CHECK(press_repeat(&s, dirs, 2000000u + PRESS_REPEAT_FIRST_US - 1u) == -1);
    CHECK(press_repeat(&s, dirs, 2000000u + PRESS_REPEAT_FIRST_US) == BTN_RIGHT);
    CHECK(press_repeat(&s, dirs, 2000000u + PRESS_REPEAT_FIRST_US + 1000u) == -1);
    CHECK(press_repeat(&s, 1u << BTN_UP, 9000000u) == -1);
    CHECK(press_repeat(&s, dirs, 9000000u) == BTN_RIGHT);
    CHECK(press_repeat(&s, dirs, 9000001u) == -1); /* one step after a stall, not ten */
    press_feed(&s, BTN_RIGHT, 0, 9100000u, out);
    CHECK(press_repeat(&s, dirs, 9999999u) == -1);
}

/* Up held from 1 s on and asked every `frame` us until it has been held for `held`: the steps. */
static int run_for(uint64_t frame, uint64_t held)
{
    const uint32_t dirs = (1u << BTN_UP) | (1u << BTN_DOWN);
    press_state s;
    press out[2];
    int n = 0, b = -1;
    press_init(&s, 250);
    press_feed(&s, BTN_UP, 1, 1000000u, out);
    for (uint64_t t = frame; t < held; t += frame)
        n += press_run(&s, dirs, 1000000u + t, &b);
    n += press_run(&s, dirs, 1000000u + held, &b);
    CHECK(n == 0 || b == BTN_UP);
    press_feed(&s, BTN_UP, 0, 1000000u + held, out);
    CHECK(press_run(&s, dirs, 1000000u + held + 50000u, &b) == 0); /* let go: over at once */
    return n;
}

static void test_run(void)
{
    const uint32_t dirs = (1u << BTN_UP) | (1u << BTN_DOWN);
    CHECK(press_run_steps(0) == 0 && press_run_steps(PRESS_RUN_FIRST_US - 1u) == 0);
    CHECK(press_run_steps(PRESS_RUN_FIRST_US) == 1);
    int was = 0;
    for (uint64_t t = 0; t < 4000000u; t += 1000u) { /* never two at once: it can stop on any number */
        const int n = press_run_steps(t);
        CHECK(n == was || n == was + 1);
        was = n;
    }
    CHECK(press_run_steps(650000u) - press_run_steps(400000u) == 2); /* about 8 a second at first */
    CHECK(press_run_steps(2500000u) - press_run_steps(1500000u) == 30);
    CHECK(press_run_steps(3500000u) - press_run_steps(2500000u) == 30);

    static const uint64_t holds[] = { 200000u, 400000u, 900000u, 1500000u, 3000000u };
    for (int i = 0; i < 5; ++i) { /* the same at 30, 60 and 165 frames a second */
        const int n = press_run_steps(holds[i]);
        CHECK(run_for(33333u, holds[i]) == n && run_for(16667u, holds[i]) == n && run_for(6061u, holds[i]) == n);
    }

    press_state s;
    press out[2];
    int b = -1;
    press_init(&s, 250);
    press_feed(&s, BTN_DOWN, 1, 1000000u, out);
    CHECK(press_run(&s, dirs, 9000000u, &b) == 0); /* a stall counts for little: no leap */
    CHECK(press_run(&s, 1u << BTN_LEFT, 9100000u, &b) == 0);
    press_feed(&s, BTN_UP, 1, 9150000u, out); /* both: nothing, and nothing when one is let go */
    for (uint64_t t = 9200000u; t < 11000000u; t += 50000u)
        CHECK(press_run(&s, dirs, t, &b) == 0);
    press_feed(&s, BTN_DOWN, 0, 11000000u, out);
    for (uint64_t t = 11050000u; t < 13000000u; t += 50000u)
        CHECK(press_run(&s, dirs, t, &b) == 0);
    press_feed(&s, BTN_UP, 0, 13000000u, out);

    press_feed(&s, BTN_L1, 1, 14000000u, out); /* inside a shoulder's hold it is another button */
    press_feed(&s, BTN_UP, 1, 14100000u, out);
    for (uint64_t t = 14150000u; t < 16000000u; t += 50000u)
        CHECK(press_run(&s, dirs, t, &b) == 0);
}

static void test_long_press(void)
{
    press_state s;
    press out[2];
    press_init(&s, 250);
    press_feed(&s, BTN_SELECT, 1, 1000000u, out);
    CHECK(!press_long(&s, BTN_SELECT, 1000000u + PRESS_LONG_US - 1u));
    CHECK(!press_long(&s, BTN_START, 1000000u + PRESS_LONG_US));
    CHECK(press_long(&s, BTN_SELECT, 1000000u + PRESS_LONG_US));
    CHECK(!press_long(&s, BTN_SELECT, 9000000u)); /* once per press */
    press_feed(&s, BTN_SELECT, 0, 9100000u, out);
    CHECK(!press_long(&s, BTN_SELECT, 9999999u));

    /* a combination is not a long press, not even after the other button is let go */
    press_feed(&s, BTN_SELECT, 1, 10000000u, out);
    press_feed(&s, BTN_START, 1, 10100000u, out);
    press_feed(&s, BTN_START, 0, 10200000u, out);
    CHECK(!press_long(&s, BTN_SELECT, 12000000u));
    press_feed(&s, BTN_SELECT, 0, 12100000u, out);
    /* nor is Select pressed while something else is held */
    press_feed(&s, BTN_SOUTH, 1, 13000000u, out);
    press_feed(&s, BTN_SELECT, 1, 13100000u, out);
    CHECK(!press_long(&s, BTN_SELECT, 15000000u));
}

/* L2 is a tap or a long press, never both and never neither. */
static void test_hold_or_tap(void)
{
    press_state s;
    press out[2];
    press_init(&s, 250);
    press_feed(&s, BTN_L2, 1, 1000000u, out);
    CHECK(!press_long(&s, BTN_L2, 1000000u + PRESS_LONG_US - 1u));
    CHECK(press_long(&s, BTN_L2, 1000000u + PRESS_LONG_US));
    for (uint64_t t = 1600000u; t < 5000000u; t += 100000u)
        CHECK(!press_long(&s, BTN_L2, t)); /* once, however long it is held */
    CHECK(press_feed(&s, BTN_L2, 0, 5000000u, out) == 1); /* and its release is no tap */
    /* let go before anybody asked: still a tap */
    press_feed(&s, BTN_L2, 1, 6000000u, out);
    CHECK(press_feed(&s, BTN_L2, 0, 6000000u + PRESS_LONG_US + 10000u, out) == 2 && out[1].kind == PRESS_TAP);
    CHECK(!press_long(&s, BTN_L2, 9000000u));
    /* something pressed meanwhile: neither; a button that was going up: either */
    press_feed(&s, BTN_L2, 1, 10000000u, out);
    press_feed(&s, BTN_WEST, 1, 10100000u, out);
    press_feed(&s, BTN_WEST, 0, 10200000u, out);
    CHECK(!press_long(&s, BTN_L2, 12000000u) && press_feed(&s, BTN_L2, 0, 12000000u, out) == 1);
    press_feed(&s, BTN_RIGHT, 1, 13000000u, out);
    press_feed(&s, BTN_L2, 1, 13010000u, out);
    press_feed(&s, BTN_RIGHT, 0, 13030000u, out);
    CHECK(press_long(&s, BTN_L2, 13010000u + PRESS_LONG_US));
    press_feed(&s, BTN_L2, 0, 14000000u, out);
    /* inside the melody's hold it is an octave for as long as it likes */
    press_feed(&s, BTN_R1, 1, 15000000u, out);
    press_feed(&s, BTN_L2, 1, 15100000u, out);
    CHECK(!press_long(&s, BTN_L2, 17000000u) && press_feed(&s, BTN_L2, 0, 17000000u, out) == 1);
}

/* ---- Mutes ----------------------------------------------------------------------- */

typedef struct ring { int room, sent; uint32_t on; } ring;

static int into(void *to, int seat, int on)
{
    ring *r = to;
    if (r->room == 0)
        return 0;
    --r->room;
    ++r->sent;
    r->on = (r->on & ~(1u << seat)) | ((uint32_t)on << seat);
    return 1;
}

/* A song's mutes arrive, off as well as on, also when the queue has no room for all of them at once. */
static void test_mutes_sent(void)
{
    for (int room = 0; room <= SC_MAX_SEATS; ++room) {
        ring r = { room, 0, 0xFFu };
        uint32_t left = 0xFFu;
        mutes_send(&left, 0x25u, into, &r);
        CHECK(r.sent == room && left == (0xFFu & ~((1u << room) - 1u)));
        r.room = 100;
        mutes_send(&left, 0x25u, into, &r);
        CHECK(!left && r.sent == SC_MAX_SEATS && r.on == 0x25u);
        mutes_send(&left, 0u, into, &r);
        CHECK(r.sent == SC_MAX_SEATS); /* nothing twice */
    }
}

/* ---- Picker ---------------------------------------------------------------------- */

static void test_rows(void)
{
    picker p;
    picker_request r;
    picker_init(&p);
    CHECK(!p.open && p.row == ROW_CHIP);
    picker_toggle(&p, 10.0);
    CHECK(p.open && p.t_open == 10.0 && p.row == ROW_CHIP);

    /* down through all six and round to the first, and up the other way */
    static const int down[7] = { ROW_STYLE, ROW_CHORDS, ROW_PLAYERS, ROW_EFFECTS, ROW_SONG, ROW_CHIP, ROW_STYLE };
    for (int i = 0; i < 7; ++i) {
        int was = p.row;
        picker_move_row(&p, 1, 20.0 + i);
        CHECK(p.row == down[i] && p.from == was && p.t_row == 20.0 + i);
    }
    picker_move_row(&p, -1, 30.0);
    picker_move_row(&p, -1, 31.0);
    CHECK(p.row == ROW_SONG); /* the song on top of the chip */
    /* there Left and Right only choose what South would do */
    r.type = REQ_NONE;
    CHECK(p.act == SONG_OPEN && picker_change(&p, -1, 32.0, &r) == 0 && p.act == SONG_ACTS - 1);
    for (int i = 0; i < SONG_ACTS; ++i) {
        CHECK(picker_change(&p, 1, 33.0, &r) == 0 && p.act == i && r.type == REQ_NONE);
        CHECK(song_act_about(i)[0]);
        /* side by side on the narrowest page, the words well apart, and all of it on wider ones */
        for (int w = 640 - 132; w <= 720 - 132; w += 80) {
            int x, wide, before = 0, was = 0;
            song_act_place(i, w, &x, &wide);
            if (i)
                song_act_place(i - 1, w, &before, &was);
            CHECK(i ? x == before + was : x >= 0 && x < SONG_ACTS);
            CHECK(x + wide <= w && wide >= font_measure(FONT_UI_M, song_act_name(i)) + 18);
        }
    }
    CHECK(!strcmp(song_act_name(SONG_ACTS - 1), "TITLE")); /* the last one, a step to the left of the first */
    picker_move_row(&p, -1, 34.0);
    CHECK(p.row == ROW_EFFECTS); /* one step up from the top */

    /* each row changes its own thing, in the direction pressed; the request does not move it */
    static const struct { int row, type; } want[3] = {
        { ROW_CHIP, REQ_ENGINE }, { ROW_STYLE, REQ_STYLE }, { ROW_CHORDS, REQ_CHORDS }
    };
    for (int i = 0; i < 3; ++i)
        for (int dir = -1; dir <= 1; dir += 2) {
            p.row = want[i].row;
            memset(&r, 0xFF, sizeof r);
            CHECK(picker_change(&p, dir, 50.0, &r) == 1);
            CHECK(r.type == want[i].type && r.dir == dir);
            CHECK(p.row == want[i].row && p.nudge == dir && p.t_nudge == 50.0);
            CHECK(picker_sit(&p, dir, 50.0, &r) == 0); /* the face buttons are the players row's */
            CHECK(picker_effect(&p, dir, 50.0, &r) == 0);
            CHECK(picker_sound(&p, REQ_SOUND, 50.0, &r) == 0 && picker_sound(&p, REQ_CHIP, 50.0, &r) == 0);
        }

    /* how much the band plays is the STYLE row's too, and only there */
    for (int row = 0; row < ROW_COUNT; ++row)
        for (int dir = -1; dir <= 1; dir += 2) {
            p.row = row;
            memset(&r, 0, sizeof r);
            CHECK(picker_busy(&p, dir, &r) == (row == ROW_STYLE));
            CHECK(row == ROW_STYLE ? r.type == REQ_DENSITY && r.dir == dir : r.type == REQ_NONE);
        }

    for (int row = 0; row < ROW_COUNT; ++row) { /* and so is the feel */
        p.row = row;
        memset(&r, 0, sizeof r);
        CHECK(picker_feel(&p, &r) == (row == ROW_STYLE) && r.type == (row == ROW_STYLE ? REQ_FEEL : REQ_NONE));
    }

    /* on the players row Left and Right only point, round at both ends */
    p.row = ROW_PLAYERS;
    p.chair = 0;
    r.type = REQ_NONE;
    CHECK(picker_change(&p, -1, 60.0, &r) == 0 && r.type == REQ_NONE && p.chair == 7);
    CHECK(picker_change(&p, 1, 61.0, &r) == 0 && p.chair == 0);
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        CHECK(picker_sit(&p, i & 1 ? 1 : -1, 70.0, &r) == 1);
        CHECK(r.type == REQ_PLAYER && r.dir == (i & 1 ? 1 : -1) && r.seat == stage_chair_seat(i));
        CHECK(p.chair == i && p.who.len <= T_S); /* the chair stays put, the wheel turns */
        for (int type = REQ_SOUND; type <= REQ_STYLE_SOUND; ++type) {
            CHECK(picker_sound(&p, type, 70.5, &r) == 1);
            CHECK(r.type == type && r.seat == stage_chair_seat(i) && p.chair == i);
            CHECK(r.dir == (type == REQ_STYLE_SOUND || type == REQ_FAMILY_PREV ? -1 : 1) && p.sound.dir == r.dir);
        }
        CHECK(picker_effect(&p, 1, 70.8, &r) == 0);
        picker_change(&p, 1, 71.0, &r);
    }

    /* on the effects row they point too, and the faces change what they point at */
    p.row = ROW_EFFECTS;
    CHECK(p.fx == FX_SPACE);
    for (int i = 0; i < FX_STOPS; ++i) {
        CHECK(picker_sit(&p, 1, 80.0, &r) == 0 && picker_sound(&p, REQ_SOUND, 80.0, &r) == 0);
        for (int dir = -1; dir <= 1; ++dir) {
            CHECK(picker_effect(&p, dir, 80.0, &r) == 1);
            CHECK(r.type == REQ_FX && r.seat == i && r.dir == dir && p.fx == i && p.t_amount == 80.0);
        }
        picker_effect_refused(&p); /* at its end: the word stays put, the end is shown */
        CHECK(p.t_end == 80.0 && p.t_amount < 0.0 && !label_slide_at(&p.amount, 81.0, 40.0, &(double){ 0 }, &(double){ 0 }));
        CHECK(picker_change(&p, 1, 81.0, &r) == 0 && p.fx == (i + 1) % FX_STOPS);
    }
    CHECK(picker_change(&p, -1, 82.0, &r) == 0 && p.fx == FX_STOPS - 1);
}

/* A song without a style has no place among them, and one press leads to a real one. */
static void test_no_style(void)
{
    const int n = sc_style_count();
    char a[32] = "x", b[32];
    place_text(-1, n, a, sizeof a);
    CHECK(!a[0]);
    CHECK(style_place(-1) == -1 && style_step(-1, 1) == style_at(0) && style_step(-1, -1) == style_at(n - 1));
    for (int i = 0; i < n; ++i) {
        CHECK(style_step(style_at(i), 1) == style_at((i + 1) % n) && style_step(style_step(i, 1), -1) == i);
        place_text(i, n, a, sizeof a);
        snprintf(b, sizeof b, "%d OF %d", i + 1, n);
        CHECK(!strcmp(a, b));
        /* on the narrowest strip the name, the busy marks and the count stand apart (overlay.c) */
        char name[48];
        size_t k = 0;
        for (const char *s = sc_style_label(i); *s && *s != '/' && k + 1 < sizeof name; ++s)
            name[k++] = (char)(*s >= 'a' && *s <= 'z' ? *s - 32 : *s);
        name[k] = '\0';
        const int large = font_measure(FONT_UI_L, name) <= 280;
        CHECK(font_measure(large ? FONT_UI_L : FONT_UI_M, name) <= 280 && font_measure(FONT_UI_M, b) <= 94);
    }
}

/* ---- The order of the styles --------------------------------------------------------- */

static int style_of(const char *id)
{
    for (int i = 0; i < sc_style_count(); ++i)
        if (!strcmp(sc_style_id(i), id))
            return i;
    return -1;
}

static int family_of(const style_order *o, int style)
{
    return o->family[style_order_place(o, style)];
}

/* Steps and jumps over any order: what holds for the core's has to hold for a longer one. */
static void check_order(const style_order *o)
{
    int first[STYLES_FAMILIES], families = 0;
    for (int i = 0; i < o->count; ++i) {
        CHECK(style_order_place(o, o->style[i]) == i); /* each is there once */
        if (!i || o->family[i] != o->family[i - 1]) {
            CHECK(!i || o->family[i] > o->family[i - 1]); /* a family is in one piece */
            first[families++] = o->style[i];
        }
    }
    CHECK(style_order_jump(o, -1, 1) == first[0] && style_order_jump(o, -1, -1) == first[families - 1]);
    for (int i = 0, f = 0; i < o->count; ++i) {
        while (f + 1 < families && style_order_place(o, first[f + 1]) <= i)
            ++f;
        CHECK(style_order_jump(o, o->style[i], 1) == first[(f + 1) % families]);
        CHECK(style_order_jump(o, o->style[i], -1) == first[(f + families - 1) % families]);
    }
}

static const char *made_up[STYLE_ORDER_MAX];
static const char *made_up_id(int style) { return made_up[style]; }

static void test_style_order(void)
{
    const int n = sc_style_count(), soul = style_of("soul");
    static style_order o;
    int lines = 0, seen = 0, missing = 0, at = soul;
    char a[32];

    for (; style_order_line(lines); ++lines)
        for (int i = 0; i < lines; ++i)
            CHECK(strcmp(style_order_line(i), style_order_line(lines)));
    CHECK(n <= STYLE_ORDER_MAX && lines <= STYLE_ORDER_MAX);
    style_order_make(&o, n, sc_style_id);
    CHECK(o.count == n);
    check_order(&o);
    for (int i = 0; i < n; ++i)
        if (family_of(&o, i) == STYLES_MORE) {
            printf("no line in style_order.c for the style %s\n", sc_style_id(i));
            ++missing;
        }
    CHECK(!missing);

    /* once round, every style once */
    do {
        at = style_step(at, 1);
        ++seen;
    } while (at != soul && seen <= n);
    CHECK(seen == n);

    /* START's band is the first of all; its neighbours */
    CHECK(soul >= 0 && style_place(soul) == 0 && style_at(0) == soul && style_at(-1) == style_at(n - 1));
    CHECK(style_step(soul, 1) == style_of("gospel") && style_step(soul, -1) == style_of("reggae"));
    style_family_text(soul, a, sizeof a);
    CHECK(!strncmp(a, "SOUL 1 OF ", 10));
    style_family_text(-1, a, sizeof a);
    CHECK(!a[0]);

    /* all that the table knows, and two it does not: those are the last, and in reach */
    for (int i = 0; i < lines; ++i)
        made_up[i] = style_order_line(lines - 1 - i);
    made_up[lines] = "nobody_wrote_this";
    made_up[lines + 1] = "nor_this";
    style_order_make(&o, lines + 2, made_up_id);
    CHECK(o.count == lines + 2 && o.style[lines] == lines && o.style[lines + 1] == lines + 1);
    CHECK(family_of(&o, lines) == STYLES_MORE && family_of(&o, lines - 1) == STYLES_SOUL);
    check_order(&o);
    CHECK(style_order_jump(&o, lines - 1, -1) == lines); /* from soul */

    /* a core with two of them: the others are passed over */
    made_up[0] = "jazz";
    made_up[1] = "soul";
    style_order_make(&o, 2, made_up_id);
    CHECK(o.count == 2 && o.style[0] == 1 && o.style[1] == 0 && family_of(&o, 0) == STYLES_JAZZ);
    check_order(&o);
    style_order_make(&o, 0, made_up_id);
    CHECK(o.count == 0 && style_order_jump(&o, 0, 1) == -1);

    /* the row says which family it is beside its own name, with two digits in both numbers */
    static const int sizes[4][2] = { { 640, 480 }, { 720, 480 }, { 720, 720 }, { 960, 540 } };
    for (int z = 0; z < 4; ++z)
        for (int f = 0; f < STYLES_FAMILIES; ++f) {
            picker p;
            picker_box q[ROW_COUNT];
            picker_init(&p);
            p.row = p.from = ROW_STYLE;
            picker_layout(&p, sizes[z][0], sizes[z][1], 9000.0, 1, q);
            const int w = q[ROW_STYLE].w - 100, h = q[ROW_STYLE].h - 6; /* inside() and disc_r() of overlay.c */
            const int r = h / 2 - 8 > w * 9 / 40 ? w * 9 / 40 : h / 2 - 8, room = w - 2 * r - 28;
            snprintf(a, sizeof a, "%s 10 OF 10", style_family_name(f));
            CHECK(style_family_name(f)[0] && font_measure(FONT_UI_M, "STYLE") + 20 + font_measure(FONT_UI_M, a) <= room);
        }
    CHECK(font_measure(FONT_UI_M, "49 OF 49") <= 94); /* and the strip how many there are */
}

/* L2 and R2 on the STYLE row ask for a family; anywhere else they are not the picker's. */
static void test_style_jump(void)
{
    picker p;
    picker_request r;
    picker_init(&p);
    for (int row = 0; row < ROW_COUNT; ++row)
        for (int dir = -1; dir <= 1; dir += 2) {
            p.row = row;
            p.nudge = 0;
            const int asked = picker_jump(&p, dir, 50.0, &r);
            CHECK(asked == (row == ROW_STYLE) && p.nudge == (asked ? dir : 0));
            CHECK(!asked || (r.type == REQ_STYLE_FAMILY && r.dir == dir && p.t_nudge == 50.0));
        }
}

static void test_reopen(void)
{
    picker p;
    picker_request r;
    for (int row = 0; row < ROW_COUNT; ++row) {
        picker_init(&p);
        picker_toggle(&p, 0.0);
        while (p.row != row)
            picker_move_row(&p, 1, 5.0);
        p.row = ROW_PLAYERS; /* a chair chosen on the way */
        for (int i = 0; i < 3; ++i)
            picker_change(&p, 1, 6.0, &r);
        p.row = row;
        picker_toggle(&p, 100.0);
        CHECK(!p.open && p.t_open == 100.0);
        picker_toggle(&p, 900.0);
        CHECK(p.open && p.row == row && p.from == row && p.chair == 3);
        picker_box now[ROW_COUNT], settled[ROW_COUNT]; /* and it does not glide there */
        picker_layout(&p, 640, 480, 900.0, 0, now);
        picker_layout(&p, 640, 480, 9000.0, 0, settled);
        CHECK(!memcmp(now, settled, sizeof now));
    }
}

static void test_row_layout(void)
{
    static const int sizes[3][2] = { { 640, 480 }, { 720, 480 }, { 720, 720 } };
    picker p;
    for (int z = 0; z < 3; ++z)
        for (int row = 0; row < ROW_COUNT; ++row)
            for (double t = 0.0; t <= 200.0; t += 20.0) {
                const int w = sizes[z][0], h = sizes[z][1];
                picker_box q[ROW_COUNT];
                picker_init(&p);
                p.open = 1;
                p.row = row;
                p.from = (row + 1) % ROW_COUNT;
                p.t_row = 0.0;
                picker_layout(&p, w, h, t, 0, q);
                int ok = q[0].y >= 8, small = 0;
                for (int i = 0; i < ROW_COUNT; ++i) {
                    ok &= q[i].x == 16 && q[i].w == w - 32 && q[i].h >= 36; /* a line of the large face */
                    ok &= i == 0 || q[i].y >= q[i - 1].y + q[i - 1].h + 4;
                    small += i != row && 3 * q[i].h < q[row].h;
                }
                /* clear of the hint bar, or of the players where they stand below */
                ok &= q[ROW_COUNT - 1].y + q[ROW_COUNT - 1].h <= h - (picker_shows_players(h) ? 40 + 88 : 20);
                /* what is said for a moment stands in the bar's place, so it covers no row */
                ok &= q[ROW_COUNT - 1].y + q[ROW_COUNT - 1].h <= h - HINT_BAR_H;
                CHECK(ok);
                if (t >= T_M)
                    CHECK(small == ROW_COUNT - 1); /* one row stands out */
                picker_box s[ROW_COUNT];
                picker_layout(&p, w, h, t, 1, s);
                CHECK(s[row].h >= 248); /* all eight chairs with their words */
                CHECK(s[row].h > 200); /* without motion it is there at once */
            }
}

/* ---- Bindings: input, hints and help are the same table ---------------------------- */

/* The place an action has among the hints that fit, 0 = none. */
static int hinted_at(int ctx, int w, int playing, int action)
{
    int wide;
    for (int i = hint_count(ctx, w, playing, 1, &wide); i > 0; --i)
        if (binding_hint(ctx, i)->action == action)
            return i;
    return 0;
}

static int melody_button_of(int k)
{
    return (k >= BTN_UP && k <= BTN_RIGHT) || (k >= BTN_NORTH && k <= BTN_WEST);
}

static void test_bindings(void)
{
    /* the test readout is out of reach until the debug setting puts Select's tap in the table; on the
     * Chords screen and its detail view that tap is theirs and opens or closes the detail */
    for (int c = 0; c < CTX_COUNT; ++c) {
        const ui_binding *s = binding_find(c, KEY_TAP | BTN_SELECT, -1);
        /* from the two screens that only an option opens, that tap leads to the Stage */
        const int art = c == CTX_DEMO || c == CTX_BLOOM;
        CHECK(art ? s && s->action == ACT_STAGE && s->hint
                  : !s || ((c == CTX_CHORDS || c == CTX_DETAIL) && s->action != ACT_SCREEN));
        for (int k = 0; (s = binding_shown(c, k)) != NULL; ++k)
            CHECK(s->action != ACT_SCREEN);
        for (int k = 1; (s = binding_hint(c, k)) != NULL; ++k)
            CHECK(s->action != ACT_SCREEN);
    }
    bindings_debug(1);
    CHECK(binding_find(CTX_STAGE, KEY_TAP | BTN_SELECT, -1)->action == ACT_SCREEN);
    CHECK(binding_find(CTX_HUD, KEY_TAP | BTN_SELECT, -1)->action == ACT_SCREEN);

    /* the start screen: the D-pad chooses, any other button goes, and the way out */
    CHECK(binding_find(CTX_TITLE, KEY_ANY, -1)->action == ACT_BEGIN && binding_place(CTX_TITLE)[0]);
    CHECK(binding_hint(CTX_TITLE, 1)->action == ACT_CHOOSE && binding_hint(CTX_TITLE, 3)->action == ACT_BEGIN);
    CHECK(binding_hint(CTX_TITLE, 2)->action == ACT_PLUG_PREV && !binding_hint(CTX_TITLE, 4));
    CHECK(binding_find(CTX_TITLE, BTN_R1, -1)->action == ACT_PLUG_NEXT);
    CHECK(binding_find(CTX_TITLE, BTN_START, BTN_MENU)->action == ACT_QUIT);
    for (int b = 0; b < BTN_COUNT; ++b)
        CHECK(!binding_find(CTX_TITLE, b, -1) == (b > BTN_RIGHT && b != BTN_L1 && b != BTN_R1) && !binding_find(CTX_TITLE, KEY_TAP | b, -1));

    /* R1 held, Select switches the melody's layout wherever it is played, a live print included. The other
     * way round it is the way to the chords, and with a Select held first the shoulder is no layer. */
    for (int c = CTX_STAGE; c <= CTX_PRINTING; ++c) {
        const ui_binding *f = binding_find(c, BTN_SELECT, BTN_R1);
        CHECK(!f == !binding_find(c, BTN_SOUTH, BTN_R1) && (!f || f->action == ACT_FREEZE));
        CHECK(!binding_find(c, BTN_SELECT, BTN_L1) && !binding_find(c, BTN_SELECT, -1));
    }
    const ui_binding *freeze = binding_find(CTX_STAGE, BTN_SELECT, BTN_R1);
    CHECK(!strcmp(binding_label(freeze, 1, 1), "freeze scale") && !strcmp(binding_label(freeze, 0, 3), "follow chord"));

    /* in the detail view Select and North make all parts of a letter alike, and the hint names the letter */
    const ui_binding *alike = binding_find(CTX_DETAIL, BTN_NORTH, BTN_SELECT);
    CHECK(alike && alike->action == ACT_COPY_PART && binding_find(CTX_DETAIL, BTN_NORTH, -1)->action == ACT_COPY);
    CHECK(!strcmp(binding_label(alike, 0, 7), "all alike") && !strcmp(binding_label(alike, 0, 7 | BAND_PART(1)), "all A") &&
          !strcmp(binding_label(alike, 1, BAND_PART(3)), "all C"));
    int layer = 0, room = 0;
    for (const ui_binding *b; (b = binding_layer(CTX_DETAIL, BTN_SELECT, layer)) != NULL; ++layer)
        room += keys_measure(b->show, KEYS_S) + 5 + font_measure(FONT_UI_M, binding_label(b, 0, 0)) + 20;
    CHECK(layer >= 5 && room <= 640);

    /* a live print: Start ends it whatever shoulder is held, R1 plays as on the Stage, no other button
     * does anything, and the way out is the usual one */
    for (int with = -1; with <= PRESS_SPENT; ++with)
        for (int k = 0; k < 256; ++k) {
            const ui_binding *p = binding_find(CTX_PRINTING, k, with), *s = binding_find(CTX_STAGE, k, with);
            const int stop = k == BTN_START && (with == -1 || with == BTN_R1 || with == BTN_L1);
            const int played = with == BTN_R1 && (melody_button_of(k) || k == BTN_L1 || k == BTN_L2 || k == BTN_SELECT);
            const int quit = k == BTN_START && with == BTN_MENU;
            CHECK(stop ? p && p->action == ACT_PRINT_STOP : played || quit ? p && p == s : !p);
            CHECK(binding_printing(k, with, 0) == (p ? p->action : ACT_NONE));
            CHECK(binding_printing(k, with, 1) == ACT_PRINT_STOP); /* over: any button, R1 held or not */
        }
    CHECK(binding_hint(CTX_PRINTING, 1)->action == ACT_PRINT_STOP && binding_layer(CTX_PRINTING, BTN_R1, 1));
    CHECK(binding_place(CTX_PRINTING)[0]);

    for (int c = 0; c < CTX_PRINTING; ++c) { /* a print has no help page */
        /* whatever does something is on the help page: with its own picture, or with that of
         * an entry of the same context and hold whose picture has its button lit */
        for (int i = 0; i < binding_count(); ++i) {
            const ui_binding *b = &ui_bindings[i];
            if (!((b->where >> c) & 1u))
                continue;
            CHECK(b->hold == BTN_MENU || binding_find(c, b->key, b->hold) == b); /* none is hidden */
            int told = 0;
            const ui_binding *s;
            for (int k = 0; (s = binding_shown(c, k)) != NULL; ++k)
                told |= (s->hold == b->hold || /* these two work whatever is held */
                         ((b->action == ACT_PLAY || b->action == ACT_FILL) && s->action == b->action)) &&
                        ((s->show >> KEY_BUTTON(b->key)) & 1u) && (s->key & KEY_LONG) == (b->key & KEY_LONG);
            CHECK(told);
        }
        /* and every lit button does something */
        const ui_binding *s;
        int n = 0;
        for (; (s = binding_shown(c, n)) != NULL; ++n) {
            CHECK(s->label && strlen(s->label) <= 12);
            if (s->help) { /* it has two lines of 148 pixels beside the button on the help page */
                const char *rest = s->help;
                for (int line = 0; line < 2 && *rest; ++line)
                    rest += font_line(FONT_UI_M, rest, 148) + (rest[font_line(FONT_UI_M, rest, 148)] == ' ');
                if (*rest)
                    printf("too long for help: %s\n", s->help);
                CHECK(!*rest);
            }
            for (int k = 0; k < BTN_COUNT; ++k)
                if ((s->show >> k) & 1u)
                    CHECK(s->hold == BTN_MENU || binding_find(c, (s->key & 0xC0) | k, s->hold) ||
                          (!(s->key & KEY_LONG) && binding_find(c, k, s->hold))); /* a tap looks like a press */
        }
        CHECK(n >= 5 && n <= 24); /* two columns of twelve rows of two lines, set tight from eleven up */
        CHECK(binding_place(c)[0]);

        /* help opens everywhere, and the way there is in the hint bar */
        const ui_binding *h = binding_find(c, KEY_LONG | BTN_SELECT, -1);
        CHECK(h && h->action == ACT_HELP);
        int last = 0, hinted = 0;
        for (int k = 1; (s = binding_hint(c, k)) != NULL; ++k) {
            CHECK(s->hint > last); /* in order, no two on one place */
            last = s->hint;
            hinted |= s == h;
        }
        CHECK(hinted && !binding_hint(c, 99));
    }

    /* what must not fall off the end of the hint bar on the narrowest screen: the way to the chords, and help */
    for (int playing = 0; playing < 2; ++playing) {
        CHECK(hinted_at(CTX_STAGE, 640, playing, ACT_WRITE) == 1);
        CHECK(hinted_at(CTX_STAGE, 640, playing, ACT_PICKER) && hinted_at(CTX_STAGE, 640, playing, ACT_PRINT));
        CHECK(hinted_at(CTX_STAGE, 640, playing, ACT_HELP));
        CHECK(hinted_at(CTX_CHORDS, 640, playing, ACT_WRITE) == 1); /* and the ways back */
        CHECK(hinted_at(CTX_CHORDS, 640, playing, ACT_SLOT) && hinted_at(CTX_CHORDS, 640, playing, ACT_PART));
        CHECK(hinted_at(CTX_CHORDS, 640, playing, ACT_UNDO) && hinted_at(CTX_CHORDS, 640, playing, ACT_DETAIL));
        CHECK(hinted_at(CTX_DETAIL, 640, playing, ACT_DETAIL) && hinted_at(CTX_DETAIL, 640, playing, ACT_UNDO));
        CHECK(hinted_at(CTX_FLIP, 640, playing, ACT_PREV) && hinted_at(CTX_FLIP, 640, playing, ACT_LIST));
        CHECK(hinted_at(CTX_FLIP, 640, playing, ACT_WRITE) && hinted_at(CTX_FLIP, 640, playing, ACT_FLIP_BACK));
        CHECK(hinted_at(CTX_FLIP, 640, playing, ACT_HELP) && hinted_at(CTX_STYLE, 640, playing, ACT_BUSIER));
        CHECK(hinted_at(CTX_STYLE, 640, playing, ACT_PREV) && hinted_at(CTX_STYLE, 640, playing, ACT_STYLES_PREV));
        CHECK(hinted_at(CTX_STYLE, 640, playing, ACT_HELP) && hinted_at(CTX_STYLE, 640, playing, ACT_FEEL));
        CHECK(hinted_at(CTX_STYLE_ONE, 640, playing, ACT_HELP) && hinted_at(CTX_STYLE_ONE, 640, playing, ACT_BUSIER));
        CHECK(hinted_at(CTX_PLAYERS, 640, playing, ACT_FAMILY_PREV) && hinted_at(CTX_PLAYERS, 640, playing, ACT_HELP));
        CHECK(hinted_at(CTX_SONG, 640, playing, ACT_MUTE)); /* the Stage's has no room for it */
    }
    CHECK(binding_shown(CTX_STAGE, 0)->action == ACT_WRITE); /* first on the help page */
    for (int c = 0; c < CTX_TITLE; ++c)
        for (int w = 640; w <= 1280; w += 80) {
            int wide;
            CHECK(hint_count(c, w, 1, 1, &wide) > 0 && wide <= w - 8);
        }

    /* the shoulder rule: a tap of L1 is the picker, held it mutes, on the Stage and on every
     * row alike */
    for (int c = CTX_STAGE; c <= CTX_EFFECTS; ++c) {
        CHECK(binding_find(c, KEY_TAP | BTN_L1, -1)->action == ACT_PICKER);
        CHECK(!binding_find(c, BTN_L1, -1)); /* nothing on the press itself */
        CHECK(binding_find(c, BTN_R1, BTN_SELECT)->action == ACT_WRITE); /* to the chords */
        for (int seat = 0; seat < SC_MAX_SEATS; ++seat)
            CHECK(binding_find(c, picker_mute_button(seat), BTN_L1)->action == ACT_MUTE);
        CHECK(binding_find(c, BTN_START, -1)->action == ACT_PLAY);
        CHECK(binding_find(c, BTN_START, BTN_SELECT)->action == ACT_TAKE);
        /* the other shoulder: tapped the Print page, held the melody on the same eight */
        CHECK(binding_find(c, KEY_TAP | BTN_R1, -1)->action == ACT_PRINT);
        CHECK(!binding_find(c, BTN_R1, -1));
        for (int seat = 0; seat < SC_MAX_SEATS; ++seat)
            CHECK(binding_find(c, picker_mute_button(seat), BTN_R1)->action == ACT_MELODY);
        CHECK(binding_find(c, BTN_L1, BTN_R1)->action == ACT_OCTAVE);
        CHECK(binding_find(c, BTN_L2, BTN_R1)->action == ACT_OCTAVE);
        CHECK(!binding_find(c, BTN_R1, BTN_L1)); /* mutes first: R1 adds nothing */
        /* the Stage's fill is there whatever else is held; on the band page R2 is the next family where L2
         * is the one before, nothing on the other rows, and nothing with a shoulder. Home only with Select */
        const ui_binding *bare = binding_find(c, BTN_R2, -1);
        const int next = c == CTX_STAGE ? ACT_FILL : c == CTX_STYLE ? ACT_STYLES_NEXT : c == CTX_PLAYERS ? ACT_FAMILY_NEXT : ACT_NONE;
        CHECK(next == ACT_NONE ? !bare : bare && bare->action == next);
        for (int with = 0; with < BTN_COUNT; ++with) {
            const ui_binding *fill = binding_find(c, BTN_R2, with);
            CHECK(c == CTX_STAGE && (with == BTN_L1 || with == BTN_R1) ? fill && fill->action == ACT_FILL : !fill);
        }
        CHECK(binding_find(c, BTN_L1, BTN_SELECT)->action == ACT_HOME);
        /* L2 is about families wherever it does something: of styles, and with a hold beside it of sounds.
         * Select with West belongs to the sounds, on the players row alone */
        const ui_binding *family = binding_find(c, KEY_TAP | BTN_L2, -1), *back = binding_find(c, BTN_WEST, BTN_SELECT);
        CHECK(c == CTX_PLAYERS ? family && family->action == ACT_FAMILY_PREV : !family);
        const ui_binding *chip = binding_find(c, KEY_LONG | BTN_L2, -1);
        const ui_binding *down = binding_find(c, BTN_L2, -1); /* where a hold is possible, nothing on the press */
        CHECK(c == CTX_STYLE ? down && down->action == ACT_STYLES_PREV : !down);
        CHECK(c == CTX_PLAYERS ? chip && chip->action == ACT_CHIP : !chip);
        CHECK(c == CTX_PLAYERS ? back && back->action == ACT_STYLE_SOUND : !back);
        /* a spent shoulder does nothing at all */
        for (int k = 0; k < BTN_COUNT; ++k)
            CHECK(!binding_find(c, k, PRESS_SPENT));
        int n = 0;
        while (binding_layer(c, BTN_R1, n))
            CHECK(binding_layer(c, BTN_R1, n++)->hold == BTN_R1);
        CHECK(n == 3); /* the melody, its octaves and its two layouts */
    }
    CHECK(binding_find(CTX_PRINT, BTN_SOUTH, -1)->action == ACT_PRINT_GO);
    CHECK(binding_find(CTX_PRINT, BTN_EAST, -1)->action == ACT_PRINT);
    CHECK(binding_find(CTX_PRINT, KEY_TAP | BTN_R1, -1)->action == ACT_PRINT);
    CHECK(binding_find(CTX_PRINT, KEY_TAP | BTN_L1, -1)->action == ACT_PICKER);
    CHECK(!binding_find(CTX_PRINT, BTN_SOUTH, BTN_R1) && !binding_find(CTX_PRINT, BTN_SOUTH, BTN_L1));
    for (int c = CTX_SONG; c <= CTX_EFFECTS; ++c) {
        CHECK(binding_find(c, BTN_UP, -1)->action == ACT_ROW_PREV);
        CHECK(binding_find(c, BTN_DOWN, -1)->action == ACT_ROW_NEXT);
        CHECK(binding_find(c, BTN_LEFT, -1)->action == ACT_PREV);
        CHECK(binding_find(c, BTN_RIGHT, -1)->action == ACT_NEXT);
        CHECK(binding_find(c, BTN_EAST, -1)->action == ACT_PICKER);
        CHECK(binding_find(c, BTN_SOUTH, -1) != NULL);
    }
    /* the chip's own two change how the Stage shows the chord, and only there */
    CHECK(binding_find(CTX_CHIP, BTN_SOUTH, -1)->action == ACT_PICTURE_NEXT && binding_find(CTX_CHIP, BTN_NORTH, -1)->action == ACT_PICTURE_PREV);
    for (int c = CTX_SONG; c <= CTX_EFFECTS; ++c)
        CHECK(c == CTX_CHIP || (binding_find(c, BTN_SOUTH, -1)->action != ACT_PICTURE_NEXT));
    /* West is the next feel, and nothing at all where there is only one: no hint, no line on the help page */
    CHECK(binding_find(CTX_STYLE, BTN_WEST, -1)->action == ACT_FEEL && !binding_find(CTX_STYLE_ONE, BTN_WEST, -1));
    for (int with = -1; with <= PRESS_SPENT; ++with)
        for (int k = 0; k < 256; ++k)
            CHECK((k == BTN_WEST && with == -1) || binding_find(CTX_STYLE, k, with) == binding_find(CTX_STYLE_ONE, k, with));
    /* South is more and North is less, on the style as on the effects */
    CHECK(binding_find(CTX_STYLE, BTN_SOUTH, -1)->action == ACT_BUSIER && binding_find(CTX_STYLE, BTN_NORTH, -1)->action == ACT_CALMER);
    CHECK(binding_find(CTX_EFFECTS, BTN_NORTH, -1)->action == ACT_FX_LESS);
    CHECK(binding_find(CTX_FLIP, BTN_SOUTH, -1)->action == ACT_LIST && binding_find(CTX_FLIP, BTN_NORTH, -1)->action == ACT_WRITE);
    CHECK(binding_find(CTX_FLIP, BTN_WEST, -1)->action == ACT_FLIP_BACK && binding_find(CTX_STAGE, BTN_DOWN, BTN_SELECT)->action == ACT_FLIP);
    CHECK(binding_find(CTX_EFFECTS, BTN_SOUTH, -1)->action == ACT_FX_MORE);
    CHECK(binding_find(CTX_EFFECTS, BTN_NORTH, -1)->action == ACT_FX_LESS);
    CHECK(binding_find(CTX_EFFECTS, BTN_WEST, -1)->action == ACT_FX_STYLE);

    /* the Chords screen and its detail view: what means the same everywhere means it here */
    for (int c = CTX_CHORDS; c <= CTX_DETAIL; ++c) {
        CHECK(binding_find(c, KEY_TAP | BTN_L1, -1)->action == ACT_PICKER);
        CHECK(binding_find(c, KEY_TAP | BTN_R1, -1)->action == ACT_PRINT);
        CHECK(!binding_find(c, BTN_L1, -1) && !binding_find(c, BTN_R1, -1));
        for (int seat = 0; seat < SC_MAX_SEATS; ++seat) {
            CHECK(binding_find(c, picker_mute_button(seat), BTN_L1)->action == ACT_MUTE);
            CHECK(binding_find(c, picker_mute_button(seat), BTN_R1)->action == ACT_MELODY);
        }
        CHECK(binding_find(c, BTN_L1, BTN_R1)->action == ACT_OCTAVE && binding_find(c, BTN_L2, BTN_R1)->action == ACT_OCTAVE);
        for (int with = -1; with <= BTN_COUNT; ++with)
            if (with == -1 || with == BTN_L1 || with == BTN_R1)
                CHECK(binding_find(c, BTN_START, with)->action == ACT_PLAY);
        CHECK(binding_find(c, BTN_START, BTN_SELECT)->action == ACT_TAKE);
        CHECK(binding_find(c, BTN_L1, BTN_SELECT)->action == ACT_HOME);
        CHECK(binding_find(c, BTN_R1, BTN_SELECT)->action == ACT_WRITE);
        CHECK(binding_find(c, KEY_TAP | BTN_SELECT, -1)->action == ACT_DETAIL);
        /* the fill gives its own place to undo and keeps the one under the shoulders */
        CHECK(binding_find(c, BTN_R2, -1)->action == ACT_UNDO && binding_find(c, BTN_R2, BTN_SELECT)->action == ACT_REDO);
        CHECK(binding_find(c, BTN_R2, BTN_L2)->action == ACT_DELETE);
        CHECK(binding_find(c, BTN_R2, BTN_L1)->action == ACT_FILL && binding_find(c, BTN_R2, BTN_R1)->action == ACT_FILL);
        for (int k = 0; k < BTN_COUNT; ++k)
            CHECK(!binding_find(c, k, PRESS_SPENT));
    }
    CHECK(binding_find(CTX_STAGE, BTN_R1, BTN_SELECT)->action == ACT_WRITE);
    for (int f = BTN_NORTH; f <= BTN_WEST; ++f) {
        CHECK(binding_find(CTX_CHORDS, f, -1)->action == ACT_PLACE && binding_find(CTX_CHORDS, f, HOLD_DPAD)->action == ACT_PLACE);
        CHECK(binding_find(CTX_CHORDS, f, BTN_L2)->action == ACT_PLACE && binding_find(CTX_CHORDS, f, BTN_SELECT)->action == ACT_PLACE);
    }
    for (int d = BTN_UP; d <= BTN_RIGHT; ++d) {
        CHECK(binding_find(CTX_CHORDS, KEY_TAP | d, -1)->action == ACT_SLOT && !binding_find(CTX_CHORDS, d, -1));
        CHECK(binding_find(CTX_CHORDS, d, BTN_L2)->action == ACT_PART && !binding_find(CTX_CHORDS, d, BTN_SELECT));
        CHECK(binding_find(CTX_DETAIL, d, -1)->action == ACT_POINT);
    }

    const ui_binding *b = binding_find(CTX_STAGE, BTN_START, -1);
    CHECK(!strcmp(binding_label(b, 0, 0), "play") && !strcmp(binding_label(b, 1, 0), "stop"));
    char keys[24];
    binding_keys(binding_find(CTX_STAGE, KEY_LONG | BTN_SELECT, -1), keys, sizeof keys);
    CHECK(!strcmp(keys, "hold Select"));
    binding_keys(binding_find(CTX_STAGE, BTN_UP, BTN_L1), keys, sizeof keys);
    CHECK(!strcmp(keys, "L1+D-pad or faces"));
    binding_keys(binding_find(CTX_CHORDS, BTN_SOUTH, HOLD_DPAD), keys, sizeof keys);
    CHECK(!strcmp(keys, "D-pad+faces"));
    binding_keys(binding_find(CTX_HUD, BTN_L1, -1), keys, 4); /* cut off, never past the end */
    CHECK(!strcmp(keys, "L1/"));
}

/* ---- Output at exit --------------------------------------------------------------- */

static void test_route_home(void)
{
    static char names[ROUTE_MAX_OUTPUTS][ROUTE_NAME_MAX] = { "out.speaker", "out.hdmi" };
    CHECK(route_plan_home("out.speaker", "out.hdmi", names, 2) == ROUTE_HOME_SET);
    CHECK(route_plan_home("out.hdmi", "out.speaker", names, 2) == ROUTE_HOME_SET);
    CHECK(route_plan_home("out.speaker", "", names, 2) == ROUTE_HOME_SET);
    CHECK(route_plan_home("out.speaker", "out.speaker", names, 2) == ROUTE_HOME_ALREADY);
    CHECK(route_plan_home("out.usb-dac", "out.speaker", names, 2) == ROUTE_HOME_GONE);
    CHECK(route_plan_home("out.speaker", "out.hdmi", names, 0) == ROUTE_HOME_GONE);
    CHECK(route_plan_home("", "out.speaker", names, 2) == ROUTE_HOME_UNKNOWN);
    CHECK(route_plan_home(NULL, "out.speaker", names, 2) == ROUTE_HOME_UNKNOWN);
}

static void test_slide(void)
{
    label_slide s;
    double a, b;
    label_slide_reset(&s, 3);
    CHECK(!label_slide_at(&s, 0.0, 600.0, &a, &b) && a == 0.0 && b == 0.0 && s.to == 3);
    label_slide_go(&s, 4, 1, 1000.0);
    CHECK(s.from == 3 && s.to == 4 && s.len == T_L && s.len <= T_XL);
    CHECK(label_slide_at(&s, 1000.0, 600.0, &a, &b) && a == 0.0 && b == 600.0);
    CHECK(label_slide_at(&s, 1100.0, 600.0, &a, &b) && a < 0.0 && b > 0.0);
    CHECK(b - a > 599.9 && b - a < 600.1); /* the two never drift apart */
    CHECK(!label_slide_at(&s, 1250.0, 600.0, &a, &b));
    label_slide_go(&s, 3, -1, 2000.0);
    label_slide_go(&s, 2, -1, 2050.0); /* flipping fast: the quick length */
    CHECK(s.len == T_S && s.from == 3 && s.to == 2);
    CHECK(label_slide_at(&s, 2060.0, 600.0, &a, &b) && a > 0.0 && b < 0.0);
}

static void test_roles_and_mutes(void)
{
    /* every seat has its own button and back */
    uint32_t seen = 0;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        int b = picker_mute_button(i);
        CHECK(b >= 0 && picker_mute_seat(b) == i && !((seen >> b) & 1u));
        seen |= 1u << b;
    }
    CHECK(picker_mute_seat(BTN_START) == -1 && picker_mute_seat(BTN_R1) == -1);
    CHECK(picker_mute_button(-1) == -1 && picker_mute_button(8) == -1);
    sc_song s;
    sc_song_demo(&s);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        CHECK(picker_home_role(i) == s.seats[i].role);
    CHECK(s.seats[picker_mute_seat(BTN_UP)].role == SC_SEAT_CHORDS);
    CHECK(s.seats[picker_mute_seat(BTN_LEFT)].role == SC_SEAT_DRUMS);
    CHECK(s.seats[picker_mute_seat(BTN_DOWN)].role == SC_SEAT_BASS);
    CHECK(s.seats[picker_mute_seat(BTN_RIGHT)].role == SC_SEAT_SECTION);
    CHECK(s.seats[picker_mute_seat(BTN_WEST)].role == SC_SEAT_ARP);
    CHECK(s.seats[picker_mute_seat(BTN_SOUTH)].role == SC_SEAT_LEAD);

    /* nobody, the suggestion, then everyone else once, and round; down is the way back */
    for (int sug = 0; sug < SC_SEAT_ROLE_COUNT; ++sug) {
        int r = -1, all = 0;
        CHECK(picker_next_role(-1, sug, 1) == sug);
        CHECK(picker_next_role(sug, sug, -1) == -1);
        for (int k = 0; k < SC_SEAT_ROLE_COUNT; ++k) {
            int next = picker_next_role(r, sug, 1);
            CHECK(next >= 0 && picker_next_role(next, sug, -1) == r);
            all |= 1 << next;
            r = next;
        }
        CHECK(all == (1 << SC_SEAT_ROLE_COUNT) - 1);
        CHECK(picker_next_role(r, sug, 1) == -1);
    }
}

static void test_post_window(void)
{
    CHECK(!picker_post_window(2000.0) && picker_post_window(200.0));
    CHECK(!picker_post_window(60.0)); /* too late for this bar: it would block the next */
    /* a post made any time in the window is in before the engine looks ahead to the bar, and
     * the window is longer than a few frames, so none skips it */
    int in = 0;
    for (double ms = 1000.0; ms > 0.0; ms -= T_FRAME) {
        in += picker_post_window(ms);
        CHECK(!picker_post_window(ms) || ms > (double)SC_LOOKAHEAD_MS + 2.0 * T_FRAME);
    }
    CHECK(in >= 4);
}

/* ---- The shelf -------------------------------------------------------------------------- */

/* A seat as main.c dresses it. */
static sc_seat dressed(const sound_pick *p, int role, int engine, int style)
{
    sc_seat s;
    sc_seat_default(&s, (uint8_t)role);
    sound_pick_apply(p, &s, engine, style, 0);
    return s;
}

static const sound_pick no_pick = { PICK_NONE, 0, PICK_NONE, PICK_NONE };

/* What is on it: on every chip, for every player and style. */
static void test_shelf(void)
{
    for (int e = 0; e < SC_ENGINE_COUNT; ++e)
        for (int role = 0; role < SC_SEAT_ROLE_COUNT; ++role)
            for (int style = -1; style < sc_style_count(); ++style) {
                shelf sh;
                uint8_t seen[256] = { 0 };
                int all = 0, bad = 0;
                shelf_make(&sh, e, role, style, 0);
                const sc_seat own = dressed(&no_pick, role, e, style);
                CHECK(sh.voice[0] == sc_seat_voice(&own)); /* the style's own comes first */
                CHECK(sh.start[0] == 0 && sh.start[sh.families] == sh.count && sh.count <= SHELF_MAX);
                CHECK(shelf_find(&sh, 255) == 0);
                for (int i = 0; i < sh.count; ++i) /* effect sounds are for prints */
                    bad += sh.voice[i] >= SC_VOICE_FX && sh.voice[i] < SC_VOICE_FX + 32;
                if (role == SC_SEAT_DRUMS)
                    CHECK(sh.families == 1 && sh.family[0] == SHELF_KITS &&
                          sh.count == 1 + (e == SC_ENGINE_WAVE ? SC_KIT_BANKED : SC_KIT_COUNT - (e == SC_ENGINE_SAMPLER || e == SC_ENGINE_DISC || e == SC_ENGINE_CART)));
                else
                    CHECK(sh.families == SC_FAMILY_COUNT && sh.family[0] == sc_voice_family_of(sh.voice[0]));
                for (int i = 0; i < sh.count; ++i) { /* each once, named, playable, among its own */
                    const int v = sh.voice[i], f = shelf_family(&sh, i);
                    sc_seat s = own;
                    const uint8_t code = (uint8_t)(v == SC_SEAT_DRUMS ? 0 : v < SC_SEAT_DRUMS ? v + 1 : v);
                    bad += seen[v]++ || !sc_voice_name((uint8_t)e, (uint8_t)v) || sh.family[f] != sc_voice_family_of((uint8_t)v);
                    bad += !sc_seat_set_voice(&s, code) || sc_seat_voice(&s) != v || shelf_find(&sh, v) != i;
                    bad += strlen(shelf_family_name(sh.family[f])) > 7;
                }
                CHECK(bad == 0);
                const int families = sh.families > 1 ? keys_measure((1u << BTN_L2) | (1u << BTN_R2), KEYS_S) + 5 : 0;
                for (int i = 0; i < sh.count; ++i) { /* and it fits: 372 pixels from name to edge */
                    const int f = shelf_family(&sh, i), n = sh.start[f + 1] - sh.start[f];
                    char at[24];
                    snprintf(at, sizeof at, "%s %d/%d", shelf_family_name(sh.family[f]), n, n);
                    bad += font_measure(FONT_UI_L, sc_voice_name((uint8_t)e, sh.voice[i])) + 8 + n * 8 > 372;
                    bad += families + font_measure(FONT_UI_M, at) + 14 +
                           font_measure(FONT_UI_M, "Select") + 8 + 3 + 16 + 5 + font_measure(FONT_UI_M, "back") > 372;
                    /* on another chip than the band, its name stands there and neither the count nor the buttons */
                    bad += font_measure(FONT_UI_M, sc_engine_label((uint8_t)e)) + 5 +
                           font_measure(FONT_UI_M, shelf_family_name(sh.family[f])) + 8 +
                           font_measure(FONT_UI_M, "Select") + 8 + 3 + 16 + 5 + font_measure(FONT_UI_M, "back") > 372;
                }
                CHECK(bad == 0);
                for (int v = 0; v < 256; ++v) /* and nothing the chip has is missing */
                    all += sc_voice_name((uint8_t)e, (uint8_t)v) && (sc_voice_family_of((uint8_t)v) < 0) == (role == SC_SEAT_DRUMS);
                CHECK(all == sh.count);
            }
}

/* West, L2 and R2, pressed on a seat as main.c does it, from every style's own sound. */
static void test_shelf_steps(void)
{
    for (int e = 0; e < SC_ENGINE_COUNT; ++e)
        for (int role = 0; role < SC_SEAT_ROLE_COUNT; ++role)
            for (int style = -1; style < sc_style_count(); ++style) {
                sound_pick p = no_pick;
                shelf sh;
                sc_seat s = dressed(&p, role, e, style);
                int bad = 0;
                shelf_make(&sh, e, role, style, 0);
                CHECK(sound_pick_change(&p, &s, e, style, 0, REQ_STYLE_SOUND) == 0); /* nothing to undo */
                for (int f = 0; f < sh.families; ++f) {
                    const int from = sh.start[f], n = sh.start[f + 1] - from;
                    bad += sc_seat_voice(&s) != sh.voice[from]; /* a family opens on its first */
                    for (int i = 1; i <= n; ++i) {              /* and goes round */
                        bad += n > 1 && !sound_pick_change(&p, &s, e, style, 0, REQ_SOUND);
                        s = dressed(&p, role, e, style);
                        bad += sc_seat_voice(&s) != sh.voice[from + i % n];
                        bad += (p.role == PICK_NONE) != (from + i % n == 0); /* the style's own is no pick */
                    }
                    bad += sound_pick_change(&p, &s, e, style, 0, REQ_FAMILY) != (sh.families > 1);
                    s = dressed(&p, role, e, style);
                }
                CHECK(bad == 0);
                CHECK(p.role == PICK_NONE && sc_seat_voice(&s) == sh.voice[0]); /* all the way round */

                /* and round the other way: each family from its first, wherever in the one after it was */
                for (int f = sh.families - 1; f >= 0; --f) {
                    bad += sound_pick_change(&p, &s, e, style, 0, REQ_FAMILY_PREV) != (sh.families > 1);
                    s = dressed(&p, role, e, style);
                    bad += sc_seat_voice(&s) != sh.voice[sh.start[f]] || (p.role == PICK_NONE) != (f == 0);
                    if (f > 0 && sound_pick_change(&p, &s, e, style, 0, REQ_SOUND))
                        s = dressed(&p, role, e, style);
                }
                CHECK(bad == 0);

                /* from the middle of another family straight back */
                (void)sound_pick_change(&p, &s, e, style, 0, REQ_FAMILY);
                s = dressed(&p, role, e, style);
                (void)sound_pick_change(&p, &s, e, style, 0, REQ_SOUND);
                CHECK(sound_pick_change(&p, &s, e, style, 0, REQ_STYLE_SOUND) == 1 && p.role == PICK_NONE);
                s = dressed(&p, role, e, style);
                CHECK(sc_seat_voice(&s) == sh.voice[0]);
            }
}

/* What a pick outlasts: a chip, not a style or another player. */
static void test_picks(void)
{
    const int soul = style_of("soul"), jazz = style_of("jazz");
    const sound_pick steel = { SC_SEAT_LEAD, (int8_t)soul, SC_VOICE_STEEL, PICK_NONE };
    sc_seat s = dressed(&no_pick, SC_SEAT_BASS, SC_ENGINE_FM, jazz);
    CHECK(soul >= 0 && jazz >= 0 && sc_seat_voice(&s) == SC_VOICE_UPRIGHT);
    s = dressed(&no_pick, SC_SEAT_DRUMS, SC_ENGINE_CHIP, jazz);
    CHECK(sc_seat_voice(&s) == SC_VOICE_KIT + SC_KIT_BRUSH);

    /* the instrument stays through the chips; one that lacks it plays its stand-in */
    s = dressed(&steel, SC_SEAT_LEAD, SC_ENGINE_FM, soul);
    CHECK(sc_seat_voice(&s) == SC_VOICE_STEEL && s.patch.engine == SC_ENGINE_FM);
    s = dressed(&steel, SC_SEAT_LEAD, SC_ENGINE_WAVE, soul);
    CHECK(s.patch.voice == SC_VOICE_STEEL && sc_seat_voice(&s) == SC_VOICE_NYLON && s.patch.engine == SC_ENGINE_WAVE);
    /* West goes on from what is heard */
    sound_pick p = steel;
    shelf sh;
    shelf_make(&sh, SC_ENGINE_WAVE, SC_SEAT_LEAD, soul, 0);
    CHECK(sound_pick_change(&p, &s, SC_ENGINE_WAVE, soul, 0, REQ_SOUND) == 1);
    CHECK(p.voice == sh.voice[shelf_next(&sh, shelf_find(&sh, SC_VOICE_NYLON))]);

    /* another style plays its own sound, and the pick is there again on the way back */
    s = dressed(&steel, SC_SEAT_LEAD, SC_ENGINE_FM, jazz);
    CHECK(sc_seat_voice(&s) == SC_VOICE_TRUMPET);
    s = dressed(&steel, SC_SEAT_DRUMS, SC_ENGINE_FM, soul); /* nor does a drummer take it over */
    CHECK(sc_seat_voice(&s) == SC_SEAT_DRUMS);
    s = dressed(&steel, SC_SEAT_LEAD, SC_ENGINE_FM, soul);
    CHECK(sc_seat_voice(&s) == SC_VOICE_STEEL);

    /* the Shape of a style's chord pattern outlasts a pick; without a style nothing is touched */
    const sound_pick organ = { SC_SEAT_CHORDS, (int8_t)soul, SC_VOICE_ORGAN, PICK_NONE };
    sc_seat_default(&s, SC_SEAT_CHORDS);
    s.patch.macros[SC_MACRO_SHAPE] = 0.77f;
    sound_pick_apply(&organ, &s, SC_ENGINE_FM, soul, 0);
    CHECK(s.patch.macros[SC_MACRO_SHAPE] == 0.77f && sc_seat_voice(&s) == SC_VOICE_ORGAN);
    sc_seat_default(&s, SC_SEAT_CHORDS);
    s.patch.macros[SC_MACRO_TONE] = 0.66f;
    sound_pick_apply(&no_pick, &s, SC_ENGINE_CHIP, -1, 0);
    CHECK(s.patch.macros[SC_MACRO_TONE] == 0.66f && s.patch.voice == 0);
}

/* The order of the chips in every list. An engine nobody gave a place would be missing from them. */
static void test_chip_order(void)
{
    static const int want[] = { SC_ENGINE_SID, SC_ENGINE_CHIP, SC_ENGINE_QUAD, SC_ENGINE_OPL, SC_ENGINE_FM, SC_ENGINE_SAMPLER, SC_ENGINE_DISC,
                                SC_ENGINE_CART,
                                SC_ENGINE_WAVE };
    int seen[SC_ENGINE_COUNT] = { 0 };
    for (int i = 0; i < SC_ENGINE_COUNT; ++i) {
        const int e = chip_at(i);
        CHECK(e >= 0 && e < SC_ENGINE_COUNT && !seen[e]);
        seen[e] = 1;
        CHECK(chip_place(e) == i);
        CHECK(chip_step(e, 1) == chip_at(i + 1) && chip_step(e, -1) == chip_at(i - 1) && chip_step(e, 0) == e);
        CHECK(chip_at(i + SC_ENGINE_COUNT) == e && chip_at(i - 3 * SC_ENGINE_COUNT) == e);
    }
    for (int e = 0; e < SC_ENGINE_COUNT; ++e)
        CHECK(seen[e]);
    CHECK(chip_at(-1) == SC_ENGINE_WAVE); /* always last */
    for (int i = 0; i < (int)(sizeof want / sizeof want[0]); ++i)
        CHECK(chip_at(i) == want[i]);
    CHECK(chip_place(-1) == 0 && chip_place(99) == 0);
}

/* L2 held: one player on another chip, from every chip, player and style. */
static void test_stray(void)
{
    for (int e = 0; e < SC_ENGINE_COUNT; ++e)
        for (int role = 0; role < SC_SEAT_ROLE_COUNT; ++role)
            for (int style = -1; style < sc_style_count(); ++style) {
                sound_pick p = no_pick;
                const sc_seat own = dressed(&p, role, e, style);
                sc_seat s = own;
                int bad = 0;
                for (int k = 1; k <= SC_ENGINE_COUNT; ++k) { /* in the order of the lists, and round */
                    CHECK(sound_pick_change(&p, &s, e, style, 0, REQ_CHIP) == 1);
                    s = dressed(&p, role, e, style);
                    bad += s.patch.engine != chip_step(e, k);
                    bad += s.patch.voice != own.patch.voice; /* the instrument goes along */
                    bad += !sc_voice_name(s.patch.engine, sc_seat_voice(&s));
                    bad += (p.role == PICK_NONE) != (k == SC_ENGINE_COUNT); /* the band's is no pick */
                }
                bad += memcmp(&s, &own, sizeof s) != 0; /* nothing is left of the trip */
                CHECK(bad == 0);

                /* there it has that chip's shelf, all the way round, without falling back */
                (void)sound_pick_change(&p, &s, e, style, 0, REQ_CHIP);
                s = dressed(&p, role, e, style);
                const int chip = s.patch.engine;
                shelf sh;
                shelf_make(&sh, chip, role, style, 0);
                for (int f = 0; f < sh.families; ++f) {
                    const int from = sh.start[f], n = sh.start[f + 1] - from;
                    (void)sound_pick_change(&p, &s, e, style, 0, REQ_FAMILY);
                    s = dressed(&p, role, e, style);
                    for (int i = 0; i < n; ++i) {
                        const int at = shelf_find(&sh, sc_seat_voice(&s));
                        bad += !sound_pick_change(&p, &s, e, style, 0, REQ_SOUND);
                        s = dressed(&p, role, e, style);
                        bad += s.patch.engine != chip || sc_seat_voice(&s) != sh.voice[shelf_next(&sh, at)];
                    }
                }
                CHECK(bad == 0);
                CHECK(sound_pick_change(&p, &s, e, style, 0, REQ_STYLE_SOUND) == 1); /* back with the band */
                s = dressed(&p, role, e, style);
                CHECK(memcmp(&s, &own, sizeof s) == 0);
            }

    /* a sound picked by hand survives the trip; one that has become the style's own is none */
    const int soul = style_of("soul"), jazz = style_of("jazz");
    sound_pick p = { SC_SEAT_LEAD, (int8_t)soul, SC_VOICE_STEEL, PICK_NONE };
    sc_seat s = dressed(&p, SC_SEAT_LEAD, SC_ENGINE_FM, soul);
    for (int k = 0; k < SC_ENGINE_COUNT; ++k) {
        (void)sound_pick_change(&p, &s, SC_ENGINE_FM, soul, 0, REQ_CHIP);
        s = dressed(&p, SC_SEAT_LEAD, SC_ENGINE_FM, soul);
    }
    CHECK(p.role == SC_SEAT_LEAD && p.voice == SC_VOICE_STEEL && p.chip == PICK_NONE);

    /* sound and chip are kept for the style and the player they were picked for */
    p.chip = SC_ENGINE_WAVE;
    s = dressed(&p, SC_SEAT_LEAD, SC_ENGINE_FM, jazz);
    CHECK(s.patch.engine == SC_ENGINE_FM && sc_seat_voice(&s) == SC_VOICE_TRUMPET);
    s = dressed(&p, SC_SEAT_BASS, SC_ENGINE_FM, soul);
    CHECK(s.patch.engine == SC_ENGINE_FM);
    s = dressed(&p, SC_SEAT_LEAD, SC_ENGINE_FM, soul);
    CHECK(s.patch.engine == SC_ENGINE_WAVE && s.patch.voice == SC_VOICE_STEEL);

    /* a drummer strays with his kit */
    sound_pick kit = { SC_SEAT_DRUMS, (int8_t)soul, SC_VOICE_KIT + SC_KIT_HAND, PICK_NONE };
    s = dressed(&kit, SC_SEAT_DRUMS, SC_ENGINE_CHIP, soul);
    CHECK(sound_pick_change(&kit, &s, SC_ENGINE_CHIP, soul, 0, REQ_CHIP) == 1);
    s = dressed(&kit, SC_SEAT_DRUMS, SC_ENGINE_CHIP, soul);
    CHECK(s.patch.engine == SC_ENGINE_QUAD && sc_seat_voice(&s) == SC_VOICE_KIT + SC_KIT_HAND);

    /* another chip for the band takes everybody along, those of other styles too; sounds stay */
    sound_pick all[3] = { p, kit, { SC_SEAT_BASS, (int8_t)jazz, PICK_NONE, SC_ENGINE_SID } };
    sound_picks_join(all, 3);
    CHECK(all[0].chip == PICK_NONE && all[0].role == SC_SEAT_LEAD && all[0].voice == SC_VOICE_STEEL);
    CHECK(all[1].chip == PICK_NONE && all[1].role == SC_SEAT_DRUMS);
    CHECK(all[2].role == PICK_NONE);
    s = dressed(&all[0], SC_SEAT_LEAD, SC_ENGINE_QUAD, soul);
    CHECK(s.patch.engine == SC_ENGINE_QUAD);
}

/* L2 held all the way round, from a sound picked by hand: it is there again, with or without a
 * style. Only what sounds like the seat's own is no pick any more. */
static sc_seat round_trip(sound_pick *p, int role, int engine, int style)
{
    sc_seat s = dressed(p, role, engine, style);
    for (int k = 0; k < SC_ENGINE_COUNT; ++k) {
        CHECK(sound_pick_change(p, &s, engine, style, 0, REQ_CHIP) == 1);
        s = dressed(p, role, engine, style);
    }
    return s;
}

static void test_round_trip(void)
{
    /* the plain band's lead with a sound picked on the page */
    sound_pick p = { SC_SEAT_LEAD, -1, SC_VOICE_STEEL, PICK_NONE };
    sc_seat s = round_trip(&p, SC_SEAT_LEAD, SC_ENGINE_FM, -1);
    CHECK(p.role == SC_SEAT_LEAD && p.style == -1 && p.voice == SC_VOICE_STEEL && p.chip == PICK_NONE);
    CHECK(s.patch.engine == SC_ENGINE_FM && sc_seat_voice(&s) == SC_VOICE_STEEL);
    CHECK(sound_pick_change(&p, &s, SC_ENGINE_FM, -1, 0, REQ_STYLE_SOUND) == 1 && p.role == PICK_NONE);
    s = dressed(&p, SC_SEAT_LEAD, SC_ENGINE_FM, -1);
    CHECK(sc_seat_voice(&s) == SC_SEAT_LEAD);

    /* every sound of every shelf */
    for (int e = 0; e < SC_ENGINE_COUNT; ++e)
        for (int role = 0; role < SC_SEAT_ROLE_COUNT; ++role)
            for (int style = -1; style < sc_style_count(); ++style) {
                shelf sh;
                int bad = 0;
                shelf_make(&sh, e, role, style, 0);
                const sc_seat own = dressed(&no_pick, role, e, style);
                for (int i = 0; i < sh.count; ++i) {
                    const int v = sh.voice[i];
                    const uint8_t code = (uint8_t)(v == SC_SEAT_DRUMS ? 0 : v < SC_SEAT_DRUMS ? v + 1 : v);
                    p = (sound_pick){ (uint8_t)role, (int8_t)style, code, PICK_NONE };
                    const sc_seat before = dressed(&p, role, e, style);
                    s = round_trip(&p, role, e, style);
                    bad += sc_seat_voice(&s) != v || s.patch.engine != e;
                    bad += (p.role == PICK_NONE) != (i == 0); /* the first is the seat's own */
                    bad += memcmp(&s, i ? &before : &own, sizeof s) != 0;
                }
                CHECK(bad == 0);
            }
}

/* ---- Effects ----------------------------------------------------------------------------- */

/* What slides on the PLAYERS row stays between the buttons before it and what stands after it. */
static void slides_in(slide_room r, int wide, int before, int after)
{
    for (int dx = -SLIDE_SPAN; dx <= SLIDE_SPAN; dx += SLIDE_SPAN / 2) {
        int x0, x1;
        if (!slide_shown(r, PLAYER_VALUE_X, wide, dx, &x0, &x1))
            continue;
        CHECK(x0 > before && x1 < after);
        CHECK(dx || (x0 == PLAYER_VALUE_X && x1 == PLAYER_VALUE_X + wide)); /* nothing is cut at rest */
    }
}

static void test_slide_rooms(void)
{
    static const int row[] = { 508, 588 }; /* the row's inside on screens 640 and 720 wide */
    shelf sh;
    for (size_t z = 0; z < sizeof row / sizeof row[0]; ++z) {
        const int w = row[z];
        slides_in(player_who_room(w), font_measure(FONT_UI_L, "NOBODY"), PLAYER_KEYS_X + 28, w - PLAYER_NEXT_W);
        for (int engine = 0; engine < SC_ENGINE_COUNT; ++engine)
            for (int role = 0; role < SC_SEAT_ROLE_COUNT; ++role) {
                shelf_make(&sh, engine, role, 0, 0);
                for (int i = 0; i < sh.count; ++i) {
                    const int f = shelf_family(&sh, i), n = sh.start[f + 1] - sh.start[f];
                    slides_in(player_sound_room(w, n), font_measure(FONT_UI_L, sc_voice_name((uint8_t)engine, sh.voice[i])),
                              PLAYER_KEYS_X + 28, w - 10 - 8 * n);
                }
            }
    }
}

/* A style's song as main.c makes it. */
static void fx_song(sc_song *s, const uint8_t pick[FX_COUNT], int style)
{
    sc_song_demo(s);
    if (style >= 0)
        sc_song_apply_style(s, style, 0, 1, false);
    fx_apply(pick, s);
}

/* The switch at the end of the EFFECTS row, and what the row says of the others while it is on. */
static void test_hardware_switch(void)
{
    sc_song s;
    int seen[HARD_ALL + 1] = { 0 };
    for (int engine = 0; engine < SC_ENGINE_COUNT; ++engine)
        for (int mixed = 0; mixed < 2; ++mixed)
            for (int on = 0; on < 2; ++on) {
                const uint8_t pick[FX_COUNT] = { FX_FOLLOW, FX_FOLLOW, FX_FOLLOW };
                fx_song(&s, pick, 0);
                for (int i = 0; i < SC_MAX_SEATS; ++i)
                    s.seats[i].patch.engine = (uint8_t)engine;
                const int bass = sc_song_find_seat(&s, SC_SEAT_BASS), old = sc_engine_has_hardware((uint8_t)engine);
                if (mixed)
                    s.seats[bass].patch.engine = old ? SC_ENGINE_WAVE : SC_ENGINE_CHIP;
                s.hardware = (uint8_t)on;
                const int who = hard_who(&s, FX_NO_MELODY);
                seen[who] = 1;
                CHECK(who == (mixed ? HARD_SOME : old ? HARD_ALL : HARD_NONE));
                CHECK(hard_all(&s, FX_NO_MELODY) == (on && old && !mixed));
                CHECK(fx_heard(&s, FX_NO_MELODY, FX_SPACE) && fx_heard(&s, FX_NO_MELODY, FX_TONE) == !hard_all(&s, FX_NO_MELODY) && fx_heard(&s, FX_NO_MELODY, FX_PUMP) && fx_heard(&s, FX_NO_MELODY, FX_HARD) == (who != HARD_NONE));

                /* it turns one way at a time, and not at all where nobody has a use for it */
                for (int dir = -1; dir <= 1; ++dir) {
                    int h = on;
                    const int turns = who != HARD_NONE && dir == (on ? -1 : 1);
                    CHECK(hard_change(&h, who, dir) == turns && h == (turns ? !on : on));
                }
                /* the row does not promise a room or a filter nobody gets */
                CHECK(!strcmp(fx_about(&s, FX_NO_MELODY, FX_SPACE), "echo and a room") == (!on || who == HARD_NONE));
                CHECK(!strcmp(fx_about(&s, FX_NO_MELODY, FX_TONE), "filter and drive") == (!on || who == HARD_NONE));
                for (int e = 0; e < FX_STOPS; ++e) {
                    CHECK(fx_name(e)[0] && font_measure(FONT_UI_M, fx_name(e)) <= 116); /* its panel */
                    CHECK(font_measure(FONT_UI_M, fx_about(&s, FX_NO_MELODY, e)) <= 400);
                    for (int set = 0; set < 2; ++set) /* clear of the buttons beside it */
                        CHECK(font_measure(FONT_UI_M, fx_state(&s, FX_NO_MELODY, e, set, set - 1)) <= 380);
                }
                /* a change of it waits for the bar line on whatever sounds different */
                sc_song other = s;
                other.hardware = (uint8_t)!on;
                CHECK(!fx_waits(&s, FX_NO_MELODY, &s, FX_NO_MELODY, FX_HARD) && !fx_waits(&s, FX_NO_MELODY, &s, FX_NO_MELODY, FX_SPACE) && !fx_waits(&s, FX_NO_MELODY, &s, FX_NO_MELODY, FX_TONE));
                CHECK(fx_waits(&other, FX_NO_MELODY, &s, FX_NO_MELODY, FX_HARD) == 1 || who == HARD_NONE);
                CHECK(fx_waits(&other, FX_NO_MELODY, &s, FX_NO_MELODY, FX_SPACE) == (who != HARD_NONE) && fx_waits(&other, FX_NO_MELODY, &s, FX_NO_MELODY, FX_TONE) == (who != HARD_NONE));
                CHECK(!fx_waits(&other, FX_NO_MELODY, &s, FX_NO_MELODY, FX_PUMP) && !strcmp(fx_about(&other, FX_NO_MELODY, FX_PUMP), fx_about(&s, FX_NO_MELODY, FX_PUMP))); /* it goes on */
            }
    CHECK(seen[HARD_NONE] && seen[HARD_SOME] && seen[HARD_ALL]);

    /* an empty band has no use for it either; an amount set by hand is kept under it */
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s.seats[i].enabled = 0;
    CHECK(hard_who(&s, FX_NO_MELODY) == HARD_NONE);
    CHECK(hard_who(&s, SC_ENGINE_CHIP) == HARD_ALL && hard_who(&s, SC_ENGINE_WAVE) == HARD_NONE); /* the melody is heard */
    CHECK(binding_find(CTX_SWITCH, BTN_SOUTH, -1)->action == ACT_FX_MORE && binding_find(CTX_SWITCH, BTN_NORTH, -1)->action == ACT_FX_LESS);
    CHECK(!binding_find(CTX_SWITCH, BTN_WEST, -1)); /* no style has a say in it */
    /* the Print page plays the effect hits and nothing else; the rest of it is the same */
    const ui_binding *hear = binding_find(CTX_PRINT_FX, BTN_WEST, -1);
    CHECK(hear && hear->action == ACT_HEAR && !binding_find(CTX_PRINT, BTN_WEST, -1));
    CHECK(!strcmp(binding_label(hear, 1, 3), "hear") && !strcmp(binding_label(hear, 0, 4), "stop"));
    for (int with = -1; with <= PRESS_SPENT; ++with)
        for (int k = 0; k < 256; ++k)
            CHECK((k == BTN_WEST && with == -1) || binding_find(CTX_PRINT_FX, k, with) == binding_find(CTX_PRINT, k, with));
    CHECK(hinted_at(CTX_PRINT_FX, 640, 1, ACT_HEAR) && hinted_at(CTX_PRINT_FX, 640, 1, ACT_HELP) && hinted_at(CTX_PRINT_FX, 640, 1, ACT_PICKER));
    for (int k = 0; k < BTN_COUNT; ++k)
        for (int with = -1; with < BTN_COUNT; ++with)
            if (k != BTN_SOUTH && k != BTN_NORTH && k != BTN_WEST)
                CHECK(binding_find(CTX_SWITCH, k, with) == binding_find(CTX_EFFECTS, k, with));
}

/* Every feel's name on the STYLE row at 640: on the open row in one line with its button and "4 OF 4", as a
 * strip beside the style's name. The measures are overlay.c's. */
static void test_feel_room(void)
{
    for (int style = 0; style < sc_style_count(); ++style) {
        const int n = sc_style_feel_count(style);
        char name[40], feel[24], place[16];
        size_t k = 0;
        for (const char *s = sc_style_label(style); *s && k + 1 < sizeof name; ++s)
            if (!((unsigned char)*s & 0x80) || ((unsigned char)*s & 0x40)) /* a letter with a mark counts as one */
                name[k++] = (unsigned char)*s & 0x80 ? 'N' : (char)toupper((unsigned char)*s);
        name[k] = '\0';
        CHECK(n >= 1);
        for (int f = 0; f < n; ++f)
            for (int next = 0; next < 2; ++next) {
                const char *s = sc_style_feel_name(style, f, next != 0);
                CHECK(s && s[0] && strlen(s) <= 12);
                for (k = 0; s[k]; ++k)
                    feel[k] = (char)toupper((unsigned char)s[k]);
                feel[k] = '\0';
                place_text(f, n, place, sizeof place);
                const int open = KEYS_S + 8 + font_measure(FONT_UI_M, feel) + 14 + font_measure(FONT_UI_M, place);
                int strip = font_measure(FONT_UI_M, name) + 8 + font_measure(FONT_UI_M, feel);
                char half[40];
                strcpy(half, name);
                if (strip > 284 && strstr(half, " / ")) { /* then the first half of a double name */
                    *strstr(half, " / ") = '\0';
                    strip = font_measure(FONT_UI_M, half) + 8 + font_measure(FONT_UI_M, feel);
                }
                if (open > 254 || strip > 284)
                    printf("no room: %s %s, %d and %d\n", name, feel, open, strip);
                CHECK(open <= 254 && strip <= 284);
            }
    }
}

/* No lead sits and the melody's player kept a chip of its own: it is heard, so it counts. */
static void test_hidden_melody(void)
{
    static sc_song s, off;
    const uint8_t pick[FX_COUNT] = { FX_FOLLOW, FX_STEPS, FX_FOLLOW };
    fx_song(&s, pick, 0);
    for (int engine = 0; engine < SC_ENGINE_COUNT; ++engine)
        for (int melody = 0; melody < SC_ENGINE_COUNT; ++melody) {
            for (int i = 0; i < SC_MAX_SEATS; ++i)
                s.seats[i].patch.engine = (uint8_t)engine;
            const int old = sc_engine_has_hardware((uint8_t)engine), sings = sc_engine_has_hardware((uint8_t)melody);
            const int who = hard_who(&s, melody);
            CHECK(who == (old && sings ? HARD_ALL : old || sings ? HARD_SOME : HARD_NONE));
            s.hardware = 1;
            CHECK(fx_heard(&s, melody, FX_TONE) == !(old && sings)); /* a new chip has its filter */
            CHECK(fx_heard(&s, melody, FX_HARD) == (old || sings));  /* an old one has its switch */
            CHECK(hard_all(&s, melody) == (old && sings));
            if (who == HARD_SOME)
                CHECK(!strcmp(fx_about(&s, melody, FX_TONE), "filter and drive for some"));
            off = s;
            off.hardware = 0;
            CHECK(!fx_waits(&s, melody, &s, melody, FX_TONE) && fx_waits(&off, melody, &s, melody, FX_HARD) == (who != HARD_NONE));
            /* the melody going to another kind of chip waits for the bar line too */
            CHECK(fx_waits(&s, melody, &s, engine, FX_TONE) == (old != sings));
        }
}

static void test_effects(void)
{
    static sc_song s, own;
    uint8_t pick[FX_COUNT];
    /* steps: there and back, and the style's mark for 0, 1, 50 and 100 */
    for (int n = 0; n <= FX_STEPS; ++n) {
        CHECK(fx_step_of(fx_amount_of(n)) == n && fx_word(n)[0]);
        for (int k = 0; k < n; ++k)
            CHECK(fx_amount_of(k) < fx_amount_of(n) && strcmp(fx_word(k), fx_word(n)));
        CHECK(font_measure(FONT_UI_L, fx_word(n)) <= 130);
    }
    CHECK(fx_amount_of(0) == 0 && fx_amount_of(FX_STEPS) == 100);
    CHECK(fx_step_of(0) == 0 && fx_step_of(1) == 1 && fx_step_of(50) == 3 && fx_step_of(100) == 6);

    int some = 0;
    for (int style = -1; style < sc_style_count(); ++style)
        for (int e = 0; e < FX_COUNT; ++e) {
            memset(pick, FX_FOLLOW, sizeof pick);
            fx_song(&own, pick, style);
            CHECK(own.space == 0 && own.tone == 0 && own.pump == 0); /* untouched: exactly the style's */
            const int home = fx_home(&own, e);
            CHECK(fx_now(&own, e) == home);
            some |= (home > 0) << e;
            /* every step is what the song says it is, and touches the other effects not at all */
            for (int n = 0; n <= FX_STEPS; ++n) {
                pick[e] = (uint8_t)n;
                fx_song(&s, pick, style);
                CHECK(fx_step_of(fx_now(&s, e)) == n && fx_home(&s, e) == home);
                for (int o = 0; o < FX_COUNT; ++o)
                    CHECK(o == e || (fx_now(&s, o) == fx_now(&own, o) && fx_value(&s, o) == 0));
            }
            /* from the style's step up to the end and down to the other, one at a time */
            memset(pick, FX_FOLLOW, sizeof pick);
            for (int n = fx_step_of(home); n < FX_STEPS; ++n)
                CHECK(fx_change(pick, e, 1, home) == 1 && pick[e] == n + 1);
            CHECK(fx_change(pick, e, 1, home) == 0); /* it does not go round */
            for (int n = pick[e] == FX_FOLLOW ? FX_STEPS : pick[e]; n > 0; --n)
                CHECK(fx_change(pick, e, -1, home) == 1 && pick[e] == n - 1);
            CHECK(fx_change(pick, e, -1, home) == 0);
            for (int o = 0; o < FX_COUNT; ++o)
                CHECK(o == e || pick[o] == FX_FOLLOW);
            /* West lets go, once, and the exact value is back */
            CHECK(fx_change(pick, e, 0, home) == 1 && pick[e] == FX_FOLLOW && fx_change(pick, e, 0, home) == 0);
            fx_song(&s, pick, style);
            CHECK(s.space == 0 && s.tone == 0 && s.pump == 0);
        }
    CHECK((some & (1 << FX_SPACE)) && (some & (1 << FX_TONE))); /* some style uses each; for PUMP see below */

    /* another style: what was set stays, the other goes along */
    const int wave = style_of("synthwave"), jazz = style_of("jazz");
    memset(pick, FX_FOLLOW, sizeof pick);
    pick[FX_SPACE] = 5;
    fx_song(&s, pick, wave);
    CHECK(fx_step_of(fx_now(&s, FX_SPACE)) == 5 && fx_now(&s, FX_TONE) == 45);
    fx_song(&s, pick, jazz);
    CHECK(fx_step_of(fx_now(&s, FX_SPACE)) == 5 && fx_now(&s, FX_TONE) == 0);
    /* set to the very step the style has, it is still yours */
    const int home = fx_home(&s, FX_SPACE), same = fx_step_of(home);
    pick[FX_SPACE] = (uint8_t)(same + 1);
    CHECK(fx_change(pick, FX_SPACE, -1, home) == 1 && pick[FX_SPACE] == same);
}

/* PUMP on a band that has some of its own, whether a style gives it yet or not: the home, every step, a real
 * none, and the way back. And what the row says of where the dips are. */
static void test_pump(void)
{
    static sc_song own, s;
    uint8_t pick[FX_COUNT];
    memset(pick, FX_FOLLOW, sizeof pick);
    fx_song(&own, pick, style_of("synthwave"));
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        own.seats[i].pump = own.seats[i].role == SC_SEAT_CHORDS ? 30 : own.seats[i].role == SC_SEAT_BASS ? 12 : 0;
    const int home = fx_home(&own, FX_PUMP);
    CHECK(home == 40 && fx_now(&own, FX_PUMP) == home && fx_step_of(home) == 2);
    for (int n = 0; n <= FX_STEPS; ++n) {
        s = own;
        pick[FX_PUMP] = (uint8_t)n;
        fx_apply(pick, &s);
        CHECK(fx_step_of(fx_now(&s, FX_PUMP)) == n && fx_home(&s, FX_PUMP) == home);
        CHECK((s.pump == -100) == (n == 0) && (s.pump == 100) == (n == FX_STEPS));
        CHECK(fx_waits(&s, FX_NO_MELODY, &own, FX_NO_MELODY, FX_PUMP) && !fx_waits(&s, FX_NO_MELODY, &own, FX_NO_MELODY, FX_TONE));
    }
    CHECK(fx_change(pick, FX_PUMP, 0, home) == 1);
    s = own;
    fx_apply(pick, &s);
    CHECK(s.pump == 0 && !fx_waits(&s, FX_NO_MELODY, &own, FX_NO_MELODY, FX_PUMP));

    const int drums = sc_song_find_seat(&s, SC_SEAT_DRUMS);
    CHECK(drums >= 0 && strstr(fx_about(&s, FX_NO_MELODY, FX_PUMP), "kick"));
    s.seats[drums].enabled = 0; /* sent home: his part still says where */
    CHECK(strstr(fx_about(&s, FX_NO_MELODY, FX_PUMP), "kick") != NULL);
    s.pump_four = 1;
    CHECK(strstr(fx_about(&s, FX_NO_MELODY, FX_PUMP), "every beat") != NULL);
    s.pump_four = 0;
    s.seats[drums].feel.pattern = 0;
    CHECK(strstr(fx_about(&s, FX_NO_MELODY, FX_PUMP), "every beat") != NULL && fx_waits(&s, FX_NO_MELODY, &own, FX_NO_MELODY, FX_PUMP));
}

/* A held fill button: plays the presses against a bar of 2 s at 60 frames a second. Returns the
 * bars asked for; `down` and `up` are ms from the start of a bar. */
static int fill_bars(double down, double up)
{
    int asked = 0, n = 0;
    for (double t = down; t < up; t += T_FRAME) {
        const double since = t - 2000.0 * (double)(int)(t / 2000.0);
        n += picker_fill_more(&asked, t - down, since, 2000.0 - since);
    }
    return n;
}

static void test_fill_hold(void)
{
    CHECK(fill_bars(500.0, 600.0) == 0);    /* a tap */
    CHECK(fill_bars(500.0, 1500.0) == 0);   /* let go well before the line */
    CHECK(fill_bars(500.0, 2100.0) == 1);   /* over the line: one more bar */
    CHECK(fill_bars(500.0, 3500.0) == 1);
    CHECK(fill_bars(500.0, 6100.0) == 3);   /* and one per line after that */
    CHECK(fill_bars(1950.0, 2040.0) == 0);  /* a short press across the line is still a tap */
    CHECK(fill_bars(2010.0, 2500.0) == 0);  /* pressed after the line: that fill runs to the next */
}

int main(void)
{
    test_press();
    test_layer_and_repeat();
    test_run();
    test_long_press();
    test_hold_or_tap();
    test_mutes_sent();
    test_rows();
    test_no_style();
    test_style_order();
    test_feel_room();
    test_style_jump();
    test_reopen();
    test_row_layout();
    test_bindings();
    test_route_home();
    test_slide();
    test_roles_and_mutes();
    test_post_window();
    test_shelf();
    test_shelf_steps();
    test_picks();
    test_chip_order();
    test_stray();
    test_round_trip();
    test_effects();
    test_pump();
    test_hardware_switch();
    test_hidden_melody();
    test_slide_rooms();
    test_fill_hold();
    printf("test_picker: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
