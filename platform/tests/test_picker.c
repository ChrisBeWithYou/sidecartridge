/* The press grammar, the band picker's state, the binding table and the output put back at
 * exit. Plain C, no SDL. */
#include "bindings.h"
#include "motion.h"
#include "picker.h"
#include "press.h"
#include "route.h"
#include "stage_model.h"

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

/* ---- Picker ---------------------------------------------------------------------- */

static void test_rows(void)
{
    picker p;
    picker_request r;
    picker_init(&p);
    CHECK(!p.open && p.row == ROW_CHIP);
    picker_toggle(&p, 10.0);
    CHECK(p.open && p.t_open == 10.0 && p.row == ROW_CHIP);

    /* down through all four and round to the first, and up the other way */
    static const int down[5] = { ROW_STYLE, ROW_BUSY, ROW_PLAYERS, ROW_CHIP, ROW_STYLE };
    for (int i = 0; i < 5; ++i) {
        int was = p.row;
        picker_move_row(&p, 1, 20.0 + i);
        CHECK(p.row == down[i] && p.from == was && p.t_row == 20.0 + i);
    }
    picker_move_row(&p, -1, 30.0);
    picker_move_row(&p, -1, 31.0);
    CHECK(p.row == ROW_PLAYERS);

    /* each row changes its own thing, in the direction pressed; the request does not move it */
    static const struct { int row, type; } want[3] = {
        { ROW_CHIP, REQ_ENGINE }, { ROW_STYLE, REQ_STYLE }, { ROW_BUSY, REQ_DENSITY }
    };
    for (int i = 0; i < 3; ++i)
        for (int dir = -1; dir <= 1; dir += 2) {
            p.row = want[i].row;
            memset(&r, 0xFF, sizeof r);
            CHECK(picker_change(&p, dir, 50.0, &r) == 1);
            CHECK(r.type == want[i].type && r.dir == dir && r.seats == 0);
            CHECK(p.row == want[i].row && p.nudge == dir && p.t_nudge == 50.0);
            CHECK(picker_sit(&p, dir, 50.0, &r) == 0); /* South and North are the players row's */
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
        picker_change(&p, 1, 71.0, &r);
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
                    ok &= q[i].x == 16 && q[i].w == w - 32 && q[i].h >= 48; /* always readable */
                    ok &= i == 0 || q[i].y >= q[i - 1].y + q[i - 1].h + 4;
                    small += i != row && 3 * q[i].h < q[row].h;
                }
                /* clear of the hint bar, or of the players where they stand below */
                ok &= q[3].y + q[3].h <= h - (picker_shows_players(h) ? 40 + 88 : 20);
                CHECK(ok);
                if (t >= T_M)
                    CHECK(small == ROW_COUNT - 1); /* one row stands out */
                picker_box s[ROW_COUNT];
                picker_layout(&p, w, h, t, 1, s);
                CHECK(s[row].h > 200); /* without motion it is there at once */
            }
}

/* ---- Bindings: input, hints and help are the same table ---------------------------- */

static void test_bindings(void)
{
    for (int c = 0; c < CTX_COUNT; ++c) {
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
                told |= (s->hold == b->hold || (b->action == ACT_PLAY && s->action == ACT_PLAY)) &&
                        ((s->show >> KEY_BUTTON(b->key)) & 1u) && (s->key & 0xC0) == (b->key & 0xC0);
            CHECK(told);
        }
        /* and every lit button does something */
        const ui_binding *s;
        int n = 0;
        for (; (s = binding_shown(c, n)) != NULL; ++n) {
            CHECK(s->label && strlen(s->label) <= 12);
            CHECK(!s->help || strlen(s->help) <= 48);
            for (int k = 0; k < BTN_COUNT; ++k)
                if ((s->show >> k) & 1u)
                    CHECK(s->hold == BTN_MENU || binding_find(c, (s->key & 0xC0) | k, s->hold));
        }
        CHECK(n >= 5 && n <= 14); /* two columns of seven */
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

    /* the shoulder rule: a tap of L1 is the picker, held it mutes, on the Stage and on every
     * row alike */
    for (int c = CTX_STAGE; c <= CTX_PLAYERS; ++c) {
        CHECK(binding_find(c, KEY_TAP | BTN_L1, -1)->action == ACT_PICKER);
        CHECK(!binding_find(c, BTN_L1, -1)); /* nothing on the press itself */
        for (int seat = 0; seat < SC_MAX_SEATS; ++seat)
            CHECK(binding_find(c, picker_mute_button(seat), BTN_L1)->action == ACT_MUTE);
        CHECK(binding_find(c, BTN_START, -1)->action == ACT_PLAY);
        CHECK(binding_find(c, BTN_START, BTN_SELECT)->action == ACT_TAKE);
    }
    for (int c = CTX_CHIP; c <= CTX_PLAYERS; ++c) {
        CHECK(binding_find(c, BTN_UP, -1)->action == ACT_ROW_PREV);
        CHECK(binding_find(c, BTN_DOWN, -1)->action == ACT_ROW_NEXT);
        CHECK(binding_find(c, BTN_LEFT, -1)->action == ACT_PREV);
        CHECK(binding_find(c, BTN_RIGHT, -1)->action == ACT_NEXT);
        CHECK(binding_find(c, BTN_EAST, -1)->action == ACT_PICKER);
        CHECK(!binding_find(c, BTN_SOUTH, -1) == (c != CTX_PLAYERS));
    }

    const ui_binding *b = binding_find(CTX_STAGE, BTN_START, -1);
    CHECK(!strcmp(binding_label(b, 0, 0), "play") && !strcmp(binding_label(b, 1, 0), "stop"));
    char keys[24];
    binding_keys(binding_find(CTX_STAGE, KEY_LONG | BTN_SELECT, -1), keys, sizeof keys);
    CHECK(!strcmp(keys, "hold Select"));
    binding_keys(binding_find(CTX_STAGE, BTN_UP, BTN_L1), keys, sizeof keys);
    CHECK(!strcmp(keys, "L1+D-pad or faces"));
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

int main(void)
{
    test_press();
    test_layer_and_repeat();
    test_long_press();
    test_rows();
    test_reopen();
    test_row_layout();
    test_bindings();
    test_route_home();
    test_slide();
    test_roles_and_mutes();
    test_post_window();
    printf("test_picker: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
