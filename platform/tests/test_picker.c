/* The press grammar and the band picker's state. Plain C, no SDL. */
#include "motion.h"
#include "picker.h"
#include "press.h"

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
                                        names[out[j].layer]);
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
    REPLAY("L1+ R1+ R1- L1-", { 0, BTN_L1, 1 }, { 20, BTN_R1, 1 }, { 60, BTN_R1, 0 },
           { 90, BTN_L1, 0 });
    REPLAY("L1+ R1+ L1- R1-", { 0, BTN_L1, 1 }, { 20, BTN_R1, 1 }, { 60, BTN_L1, 0 },
           { 90, BTN_R1, 0 });
    REPLAY("L1+ R1+ N+/L1 L1- W+/R1 N-/L1 W-/R1 R1-", { 0, BTN_L1, 1 }, { 20, BTN_R1, 1 },
           { 50, BTN_NORTH, 1 }, { 80, BTN_L1, 0 }, { 120, BTN_WEST, 1 }, { 140, BTN_NORTH, 0 },
           { 160, BTN_WEST, 0 }, { 200, BTN_R1, 0 });

    /* Select combinations are never taps, whichever goes down first */
    REPLAY("Select+ L1+ L1- Select-", { 0, BTN_SELECT, 1 }, { 60, BTN_L1, 1 }, { 100, BTN_L1, 0 },
           { 140, BTN_SELECT, 0 });
    REPLAY("L1+ Select+/L1 Select-/L1 L1-", { 0, BTN_L1, 1 }, { 30, BTN_SELECT, 1 },
           { 60, BTN_SELECT, 0 }, { 90, BTN_L1, 0 });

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

/* ---- Picker ---------------------------------------------------------------------- */

static void test_pages(void)
{
    picker p;
    picker_init(&p);
    CHECK(p.page == PAGE_NONE);
    picker_back(&p, 5.0);
    CHECK(p.page == PAGE_NONE && p.t_page < 0.0); /* nothing to go back from */
    picker_goto(&p, PAGE_CART, 10.0);
    CHECK(p.page == PAGE_CART && p.from == PAGE_NONE && p.t_page == 10.0);
    picker_goto(&p, PAGE_CRATE, 20.0);
    picker_back(&p, 30.0);
    CHECK(p.page == PAGE_CHAIRS && p.from == PAGE_CRATE);
    picker_back(&p, 40.0);
    picker_back(&p, 50.0);
    CHECK(p.page == PAGE_NONE && p.from == PAGE_CART);

    p.chair = 0;
    picker_move_chair(&p, -1);
    CHECK(p.chair == 7);
    picker_move_chair(&p, 1);
    CHECK(p.chair == 0);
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

int main(void)
{
    test_press();
    test_layer_and_repeat();
    test_pages();
    test_slide();
    test_roles_and_mutes();
    test_post_window();
    printf("test_picker: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
