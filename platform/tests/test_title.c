/* The start screen: places, letters, timeline and what buttons do on it. Plain C, no SDL. */
#include "title_shape.h"
#include "chip_order.h"
#include "app.h"
#include "stage_model.h"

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

static const int sizes[][2] = { { 640, 480 }, { 720, 480 }, { 720, 720 }, { 1280, 720 }, { 1024, 768 } };
#define SIZES ((int)(sizeof sizes / sizeof sizes[0]))

static int inside(const title_rect *a, const title_rect *b)
{
    return a->x >= b->x && a->y >= b->y && a->x + a->w <= b->x + b->w && a->y + a->h <= b->y + b->h;
}

static void test_layout(void)
{
    title_layout l;
    title_layout_compute(&l, 640, 480);
    CHECK(l.plate.x == 64 && l.plate.y == 32 && l.window.x == 176 && l.window.y == 64 && l.window.w == 288);
    CHECK(l.name_x == 100 && l.name_y == 360 && l.contact_y == 436 && l.chip_x == 80 && l.chip_y == 40);
    title_layout_compute(&l, 720, 480);
    CHECK(l.plate.x == 104 && l.plate.y == 32 && l.name_x == 140);
    title_layout_compute(&l, 720, 720);
    CHECK(l.window.x == 144 && l.window.y == 112 && l.window.w == 432 && l.name_x == 30 && l.name_y == 552);
    CHECK(l.contact_y == 676 && l.unit == 12);
    for (int z = 0; z < SIZES; ++z) {
        const int w = sizes[z][0], h = sizes[z][1];
        stage_layout s;
        title_layout_compute(&l, w, h);
        stage_layout_compute(&s, w, h, 6);
        const title_rect screen = { 0, 0, w, h - 18 }; /* clear of the hint bar */
        const title_rect name = { l.name_x, l.name_y, TITLE_UNITS_W * l.unit, TITLE_UNITS_H * l.unit };
        const title_rect row = { l.contact_x, l.contact_y, (TITLE_CONTACTS - 1) * l.contact_pitch + l.contact_w, l.contact_h };
        CHECK(inside(&l.plate, &screen) && inside(&l.window, &l.plate) && inside(&name, &l.plate) && inside(&row, &l.plate));
        CHECK(l.window.y + l.window.h + TITLE_FRAME <= name.y && name.y + name.h <= row.y);
        CHECK(l.chip_y + 14 <= l.window.y - TITLE_FRAME);
        /* the choices side by side in the middle, under the plate, with room for a hint on each side */
        title_state t;
        title_init(&t, 1, MOTION_FULL);
        for (int k = 0; k < 4; ++k) {
            title_offer(&t, k & 1, k >> 1);
            const int n = 3 + (k & 1) + (k >> 1);
            const title_rect a = title_menu_place(&t, &l, 0), b = title_menu_place(&t, &l, n - 1);
            CHECK(a.y >= l.plate.y + l.plate.h && a.y + a.h <= h && a.x >= TITLE_HINT_W && b.x + b.w <= w - TITLE_HINT_W);
            CHECK(a.x + b.x + b.w == w);
            for (int i = 1; i < n; ++i) {
                const title_rect c = title_menu_place(&t, &l, i - 1), d = title_menu_place(&t, &l, i);
                CHECK(d.x == c.x + c.w && d.w > 0);
            }
        }
        /* the window is around the Stage's flower, and all of it fits, seeds included */
        CHECK(2 * l.window.x + l.window.w == (int)(2.0f * s.cx) && 2 * l.window.y + l.window.h == (int)(2.0f * s.cy));
        CHECK(0.9f * s.scale * 1.03f * 152.0f <= 0.5f * (float)l.window.w);
    }
}

static void test_letters(void)
{
    int rects = 0, edges = 0, lights = 0, cells = 0;
    for (int i = 0; i < TITLE_LETTERS; ++i) {
        title_rect r[TITLE_RECTS_MAX];
        title_edge e[TITLE_EDGES_MAX];
        uint8_t on[TITLE_UNITS_H + 2][TITLE_UNITS_W + 2]; /* with an empty rim */
        const int n = title_letter_rects(i, r), m = title_letter_edges(i, e);
        memset(on, 0, sizeof on);
        CHECK(n > 0 && n < TITLE_RECTS_MAX && m >= 4 && m < TITLE_EDGES_MAX);
        for (int k = 0; k < n; ++k)
            for (int y = 0; y < r[k].h; ++y)
                for (int x = 0; x < r[k].w; ++x) {
                    CHECK(r[k].x >= 0 && r[k].x + x < TITLE_UNITS_W && r[k].y + y < TITLE_UNITS_H);
                    CHECK(!on[r[k].y + y + 1][r[k].x + x + 1]); /* covered once */
                    on[r[k].y + y + 1][r[k].x + x + 1] = 1;
                    ++cells;
                }
        if (title_letter_light(i)) {
            ++lights;
            CHECK(n == 2 && r[0].y == 0 && r[0].w == 1 && r[0].h == 1 && r[1].h == 5);
            on[1][r[0].x + 1] = 0;
        }
        /* the outline is as long as the border of the cells, and closed: four more turns away than in */
        int length = 0, want = 0, turns = 0;
        for (int k = 0; k < m; ++k) {
            length += e[k].x1 - e[k].x0 + e[k].y1 - e[k].y0;
            turns += e[k].turn0 + e[k].turn1;
        }
        for (int y = 1; y <= TITLE_UNITS_H; ++y)
            for (int x = 1; x <= TITLE_UNITS_W; ++x)
                if (on[y][x])
                    want += !on[y - 1][x] + !on[y + 1][x] + !on[y][x - 1] + !on[y][x + 1];
        CHECK(length == want && length > 0 && turns >= 0);
        rects += n;
        edges += m;
    }
    CHECK(lights == 2 && title_letter_light(1) && title_letter_light(9) && cells == 134);
    CHECK(rects <= 90 && edges <= 180); /* what the budget was reckoned with */
    printf("letters: %d rectangles, %d edges, %d units\n", rects, edges, cells);
    CHECK(title_letter_rects(-1, NULL) == 0 && title_letter_edges(TITLE_LETTERS, NULL) == 0);
}

static title_state begun(int motion, int looks)
{
    title_state s;
    title_init(&s, 1, motion);
    s.looks = looks;
    CHECK(!title_tick(&s, 1000.0));
    return s;
}

static title_pose at(const title_state *s, int z, double t)
{
    title_layout l;
    title_pose q;
    title_layout_compute(&l, sizes[z][0], sizes[z][1]);
    title_pose_at(s, &l, 1000.0 + t, &q);
    return q;
}

static int complete(const title_pose *q)
{
    int ok = q->cover && q->flower && q->contacts == TITLE_CONTACTS && q->lights && !q->flash;
    for (int i = 0; i < TITLE_LETTERS; ++i)
        ok &= q->letter[i] == 1.0;
    return ok;
}

static void test_arrival(void)
{
    title_state s = begun(MOTION_FULL, 3);
    for (int z = 0; z < SIZES; ++z) {
        title_layout l;
        title_layout_compute(&l, sizes[z][0], sizes[z][1]);
        title_pose q = at(&s, z, 0.0);
        CHECK(q.plate.y + q.plate.h == 0 && q.look == 0 && !q.flower && !q.contacts); /* above the screen */
        int was = q.plate.y;
        for (double t = 0.0; t <= 250.0; t += 10.0) { /* falls and never rises */
            q = at(&s, z, t);
            CHECK(q.plate.y >= was && q.window.y - q.plate.y == l.window.y - l.plate.y);
            was = q.plate.y;
        }
        CHECK(at(&s, z, 265.0).plate.y == l.plate.y + 4 && at(&s, z, 282.0).plate.y == l.plate.y);
        q = at(&s, z, TITLE_DONE_MS);
        CHECK(complete(&q) && q.look == 2 && !memcmp(&q.plate, &l.plate, sizeof q.plate));
        CHECK(!memcmp(&q.window, &l.window, sizeof q.window));
    }
    CHECK(!at(&s, 0, 281.0).flower && at(&s, 0, 282.0).flower && s.flower_at == 1282.0);
    CHECK(at(&s, 0, 283.0).contacts == 1 && at(&s, 0, 346.0).contacts == 9 && !at(&s, 0, 409.0).lights);
    CHECK(at(&s, 0, 410.0).contacts == 16 && at(&s, 0, 410.0).lights);
    const title_pose q = at(&s, 0, 400.0);
    for (int i = 1; i < TITLE_LETTERS; ++i)
        CHECK(q.letter[i] <= q.letter[i - 1]);
    const title_pose rising = at(&s, 0, 621.0), risen = at(&s, 0, 622.0);
    CHECK(rising.letter[12] < 1.0 && risen.letter[12] == 1.0);
    /* the looks on the way to the loaded chip's */
    CHECK(at(&s, 0, 601.0).look == 0 && at(&s, 0, 601.0).wave_at < 0.0);
    CHECK(at(&s, 0, 602.0).look == 1 && at(&s, 0, 602.0).wave_at == 1602.0);
    CHECK(at(&s, 0, 762.0).look == 2 && at(&s, 0, 762.0).wave_at == 1762.0);
    s.looks = 2;
    CHECK(at(&s, 0, 900.0).look == 1 && at(&s, 0, 900.0).wave_at == 1602.0);
    s.looks = 1;
    CHECK(at(&s, 0, 900.0).look == 0 && at(&s, 0, 900.0).wave_at < 0.0);
    /* calm and off: finished at once, in the loaded chip's look */
    for (int m = MOTION_OFF; m <= MOTION_CALM; ++m) {
        title_state c = begun(m, 3);
        const title_pose first = at(&c, 0, 0.0), late = at(&c, 0, 5000.0);
        CHECK(complete(&first) && first.look == 2 && first.wave_at < 0.0 && !memcmp(&first, &late, sizeof first));
    }
}

/* Only the Stage is to be seen, on every size. */
static int whole(const title_state *s, double t)
{
    int ok = 1;
    for (int z = 0; z < SIZES; ++z) {
        const title_pose q = at(s, z, t);
        const title_rect screen = { 0, 0, sizes[z][0], sizes[z][1] };
        ok &= !memcmp(&q.window, &screen, sizeof screen) && q.grow == 1.0f && !q.cover && !q.flash;
        ok &= q.look == s->looks - 1 && q.wave_at < 0.0 && q.name_y >= sizes[z][1] && q.contact_y >= sizes[z][1];
        ok &= q.chip_y + 14 <= 0 && q.plate.x < 0 && q.plate.y < 0; /* the cut corner is gone to the right */
        ok &= q.plate.x + q.plate.w - TITLE_NOTCH >= sizes[z][0] && q.plate.y + q.plate.h >= sizes[z][1];
    }
    return ok;
}

static void test_press(void)
{
    /* the band is heard after 20 ms */
    title_state s = begun(MOTION_FULL, 2);
    uint32_t held = 1u << BTN_SOUTH;
    title_tick(&s, 3000.0);
    CHECK(title_button(&s, BTN_SOUTH, 1, 3000.0, &held) == TITLE_BEGIN && held == 0 && s.phase == TITLE_LEAVING);
    CHECK(!title_tick(&s, 3010.0) && at(&s, 0, 2010.0).flash && at(&s, 0, 2010.0).grow < 0.91f);
    title_beat(&s, 3020.0);
    CHECK(title_tick(&s, 3024.0) && !title_tick(&s, 3040.0) && s.t_go == 3020.0); /* said once */
    for (int z = 0; z < SIZES; ++z) {
        title_layout l;
        title_layout_compute(&l, sizes[z][0], sizes[z][1]);
        title_rect was = l.window;
        for (double t = 2020.0; t <= 2270.0; t += 10.0) {
            const title_pose q = at(&s, z, t);
            CHECK(inside(&was, &q.window) && q.look == 1);
            CHECK(q.name_y - l.name_y == q.window.y + q.window.h - l.window.y - l.window.h);
            CHECK(q.contact_y - l.contact_y == q.name_y - l.name_y && q.chip_y - l.chip_y == q.window.y - l.window.y);
            was = q.window;
        }
        /* at the end nothing of the cartridge is left, and the flower is the Stage's own */
        const title_pose q = at(&s, z, 2270.0);
        CHECK(q.window.x == 0 && q.window.y == 0 && q.window.w == l.w && q.window.h == l.h && q.grow == 1.0f);
        CHECK(q.name_y >= l.h && q.contact_y >= l.h && q.chip_y + 14 <= 0);
    }
    CHECK(!title_tick(&s, 3269.0) && s.phase == TITLE_LEAVING && !title_tick(&s, 3270.0) && s.phase == TITLE_GONE);
    CHECK(whole(&s, 2270.0)); /* the frame on which it ends must not show it again */
    /* the press belonged to the start screen, so its release does too; the next one is the Stage's */
    held = 1u << BTN_SOUTH | 1u << BTN_L1;
    CHECK(title_button(&s, BTN_L1, 1, 3300.0, &held) == TITLE_PASS && held == 1u << BTN_L1);
    held = 0;
    CHECK(title_button(&s, BTN_SOUTH, 0, 3400.0, &held) == TITLE_ATE);
    CHECK(title_button(&s, BTN_SOUTH, 1, 3500.0, &held) == TITLE_PASS && title_button(&s, BTN_SOUTH, 0, 3600.0, &held) == TITLE_PASS);

    /* the first note comes before the beat it falls on; the window opens on that beat all the same */
    sc_ui_event e;
    memset(&e, 0, sizeof e);
    s = begun(MOTION_FULL, 1);
    title_button(&s, BTN_SOUTH, 1, 3000.0, &held);
    e.type = SC_UI_NOTE_ON;
    title_event(&s, &e, 3020.0);
    CHECK(s.heard && s.t_go < 0.0);
    e.type = SC_UI_BEAT;
    title_event(&s, &e, 3020.0);
    CHECK(s.t_go == 3020.0 && title_tick(&s, 3024.0));
    title_event(&s, &e, 3520.0);
    CHECK(s.t_go == 3020.0); /* later beats change nothing */

    /* nobody is heard: the window opens all the same */
    s = begun(MOTION_CALM, 1);
    title_button(&s, BTN_START, 1, 1005.0, &held);
    CHECK(!s.early && !title_tick(&s, 1104.0) && title_tick(&s, 1105.0) && s.t_go == 1105.0);

    /* before it sat: the cartridge drops on from where it was, over the bare Stage */
    for (double t = 0.0; t < 282.0; t += 40.0) {
        s = begun(MOTION_FULL, 3);
        const title_pose before = at(&s, 0, t);
        CHECK(title_button(&s, BTN_L2, 1, 1000.0 + t, &held) == TITLE_BEGIN && s.early);
        title_pose q = at(&s, 0, t);
        CHECK(q.plate.y == before.plate.y && !q.cover && q.flower && q.look == 2 && q.grow == 1.0f && q.wave_at < 0.0);
        CHECK(s.flower_at == 1000.0 + t);
        q = at(&s, 0, t + 100.0);
        CHECK(q.plate.y >= 480);
        CHECK(title_tick(&s, 1100.0 + t) && !title_tick(&s, 1101.0 + t) && s.phase == TITLE_GONE);
        CHECK(whole(&s, t + 101.0));
    }

    /* before even the first frame, which must not put the flower off */
    title_init(&s, 1, MOTION_FULL);
    CHECK(title_button(&s, BTN_L2, 1, 1010.0, &held) == TITLE_BEGIN && s.early);
    CHECK(!title_tick(&s, 1020.0) && s.flower_at == 1010.0);
    CHECK(at(&s, 0, 20.0).flower && !at(&s, 0, 20.0).cover);
    CHECK(title_tick(&s, 1110.0) && !title_tick(&s, 1111.0) && s.phase == TITLE_GONE);

    /* no motion: a cut; no start screen: nothing is taken */
    s = begun(MOTION_OFF, 1);
    CHECK(title_button(&s, BTN_SOUTH, 1, 1500.0, &held) == TITLE_BEGIN && s.phase == TITLE_GONE);
    title_init(&s, 0, MOTION_FULL);
    CHECK(title_button(&s, BTN_UP, 1, 1500.0, &held) == TITLE_PASS && !title_tick(&s, 1500.0));

    /* a second button while the window opens is the Stage's */
    s = begun(MOTION_FULL, 1);
    held = 1u << BTN_SELECT;
    CHECK(title_button(&s, BTN_SELECT, 1, 2500.0, &held) == TITLE_BEGIN);
    held = 1u << BTN_SELECT | 1u << BTN_START;
    CHECK(title_button(&s, BTN_START, 1, 2550.0, &held) == TITLE_PASS && held == 1u << BTN_START);
}

/* What stands there and what is pointed at, for every state of the card; who may press what. */
static void test_choices(void)
{
    static const struct { int last, saved, offers, first; } k[] = {
        { 0, 0, 1 << TITLE_START | 1 << TITLE_NEW | 1 << TITLE_EXIT, TITLE_START },    /* the first time */
        { 0, 1, 1 << TITLE_START | 1 << TITLE_LOAD | 1 << TITLE_NEW | 1 << TITLE_EXIT, TITLE_START }, /* the last one is lost */
        { 1, 1, (1 << TITLE_CHOICES) - 1, TITLE_CONTINUE },
        { 1, 0, 1 << TITLE_START | 1 << TITLE_CONTINUE | 1 << TITLE_NEW | 1 << TITLE_EXIT, TITLE_CONTINUE },
    };
    uint32_t held;
    for (int m = MOTION_OFF; m <= MOTION_FULL; ++m)
        for (size_t i = 0; i < sizeof k / sizeof k[0]; ++i) {
            title_state s = begun(m, 1);
            CHECK(s.choice == TITLE_START && s.offers == (1u << TITLE_START | 1u << TITLE_NEW | 1u << TITLE_EXIT)); /* until told */
            title_offer(&s, k[i].last, k[i].saved);
            CHECK((int)s.offers == k[i].offers && s.choice == k[i].first);
            /* any button but the D-pad takes what is pointed at, from the first frame on */
            for (int b = BTN_NORTH; b < BTN_COUNT; ++b) {
                if (b == BTN_L1 || b == BTN_R1)
                    continue; /* they plug in another chip */
                title_state c = s;
                held = 1u << b;
                CHECK(title_button(&c, b, 1, 1001.0, &held) == TITLE_BEGIN && c.choice == k[i].first && !held);
                CHECK(c.phase == (m == MOTION_OFF ? TITLE_GONE : TITLE_LEAVING));
                CHECK(title_button(&c, b, 0, 1050.0, &held) == TITLE_ATE); /* its release is this screen's too */
                CHECK(title_button(&c, b, 1, 1100.0, &held) == TITLE_PASS);
            }
            /* the D-pad goes round what is offered, in order, and stays on the screen */
            int seen = 0;
            for (int step = 0; step < TITLE_CHOICES; ++step) {
                const int was = s.choice;
                held = 1u << BTN_RIGHT;
                CHECK(title_button(&s, BTN_RIGHT, 1, 2000.0, &held) == TITLE_ATE && !held && s.phase == TITLE_SHOWN);
                CHECK(title_button(&s, BTN_RIGHT, 0, 2010.0, &held) == TITLE_ATE && (s.offers >> s.choice) & 1u);
                title_button(&s, BTN_LEFT, 1, 2020.0, &held);
                title_button(&s, BTN_LEFT, 0, 2030.0, &held);
                CHECK(s.choice == was);
                title_button(&s, step & 1 ? BTN_DOWN : BTN_RIGHT, 1, 2040.0, &held);
                title_button(&s, step & 1 ? BTN_DOWN : BTN_RIGHT, 0, 2050.0, &held);
                seen |= 1 << s.choice;
            }
            CHECK(seen == k[i].offers);
            /* EXIT stands last, a step to the left of the first, and the window does not open for it */
            s.choice = TITLE_START;
            title_button(&s, BTN_LEFT, 1, 2100.0, &held);
            title_button(&s, BTN_LEFT, 0, 2110.0, &held);
            CHECK(s.choice == TITLE_EXIT);
            CHECK(title_button(&s, BTN_EAST, 1, 2200.0, &held) == TITLE_ASK && s.phase == TITLE_SHOWN && s.choice == TITLE_EXIT);
            CHECK(title_button(&s, BTN_EAST, 0, 2250.0, &held) == TITLE_ATE && !title_tick(&s, 2300.0));
            /* LOAD opens the list and the screen waits behind it; a song picked there opens the window */
            if (!k[i].saved)
                continue;
            s.choice = TITLE_LOAD;
            CHECK(title_button(&s, BTN_SOUTH, 1, 3000.0, &held) == TITLE_ASK && s.phase == TITLE_SHOWN);
            CHECK(title_button(&s, BTN_SOUTH, 0, 3050.0, &held) == TITLE_ATE && !title_tick(&s, 3100.0));
            title_leave(&s, 4000.0, -1);
            CHECK(s.phase == (m == MOTION_OFF ? TITLE_GONE : TITLE_LEAVING) && s.t_press == 4000.0 && !s.early);
            title_leave(&s, 5000.0, -1);
            CHECK(s.t_press == 4000.0);
        }
}

/* A start screen with five chips that has been up for a while. */
static title_state with_chips(int motion, int first, int last)
{
    title_state s;
    title_init(&s, 1, motion);
    title_chips(&s, first, first);
    title_offer(&s, last, last);
    title_tick(&s, 1000.0);
    return s;
}

static void step(title_state *s, int button, double at)
{
    uint32_t held = 1u << button;
    CHECK(title_button(s, button, 1, at, &held) == TITLE_ATE && !held && s->phase == TITLE_SHOWN);
    CHECK(title_button(s, button, 0, at + 30.0, &held) == TITLE_ATE);
}

/* Left, gone, and back again: nothing of the last time is left, and it arrives as the first time. */
static void test_again(void)
{
    uint32_t held = 0;
    for (int m = MOTION_OFF; m <= MOTION_FULL; ++m) {
        title_state s = with_chips(m, 1, 1), first;
        for (int k = 0; k < 10; ++k) {
            const double t = 1000.0 + 20000.0 * k;
            title_init(&s, 1, m);
            title_chips(&s, 1, 1);
            title_offer(&s, 1, 1);
            CHECK(s.phase == TITLE_SHOWN && s.choice == TITLE_CONTINUE && s.t0 < 0.0 && !title_tick(&s, t));
            for (double d = 0.0; d < 2.5 * TITLE_CYCLE_MS; d += 250.0) { /* the picture and the timer */
                title_pose a, b;
                title_layout l;
                title_layout_compute(&l, 640, 480);
                if (!k)
                    first = s;
                title_pose_at(&first, &l, 1000.0 + d, &a);
                title_pose_at(&s, &l, t + d, &b);
                CHECK(a.plate.y == b.plate.y && a.chip == b.chip && a.contacts == b.contacts && a.flower == b.flower &&
                      a.look == b.look && a.letter[TITLE_LETTERS - 1] == b.letter[TITLE_LETTERS - 1]);
            }
            step(&s, BTN_R1, t + 14000.0);
            CHECK(title_button(&s, BTN_SOUTH, 1, t + 15000.0, &held) == TITLE_BEGIN && s.chip == 1);
            for (double d = 15000.0; d < 17000.0; d += 16.0)
                title_tick(&s, t + d);
            CHECK(s.phase == TITLE_GONE);
        }
    }
}

/* The cartridges: by themselves, by hand, and which one the band gets. */
static void test_chips(void)
{
    uint32_t held = 0;
    for (int m = MOTION_OFF; m <= MOTION_FULL; ++m) {
        const double begin = 1000.0 + (m == MOTION_FULL ? TITLE_DONE_MS : 0.0);
        for (int first = 0; first < 5; ++first) {
            title_state s = with_chips(m, first, 0);
            for (int k = 0; k < 12; ++k) { /* round and round, whatever happened between */
                CHECK(title_chip(&s, begin + k * TITLE_CYCLE_MS + 1.0) == chip_step(first, k));
                CHECK(title_chip(&s, begin + (k + 1) * TITLE_CYCLE_MS - 1.0) == chip_step(first, k));
            }
            /* by hand: at once, both ways round, and then it stays */
            const double t = begin + 1.5 * TITLE_CYCLE_MS;
            step(&s, BTN_R1, t);
            CHECK(title_chip(&s, t) == chip_step(first, 2) && title_chip(&s, t + 1e6) == chip_step(first, 2));
            for (int k = 0; k < 6; ++k)
                step(&s, BTN_L1, t + 1000.0 * (k + 1));
            CHECK(title_chip(&s, t + 1e6) == chip_step(first, 2 - 6) && s.stopped);
        }
        for (int pick = TITLE_START; pick < TITLE_CHOICES; ++pick) {
            if (pick == TITLE_LOAD || pick == TITLE_EXIT)
                continue;
            /* START and NEW take what is shown, by hand or by the timer; CONTINUE the song's own */
            title_state s = with_chips(m, 1, 1);
            s.choice = pick;
            CHECK(title_button(&s, BTN_SOUTH, 1, begin + 2.2 * TITLE_CYCLE_MS, &held) == TITLE_BEGIN);
            CHECK(s.chip == (pick == TITLE_CONTINUE ? 1 : chip_step(1, 2)) && title_chip(&s, 1e7) == s.chip);
            s = with_chips(m, 1, 1);
            s.choice = pick;
            step(&s, BTN_L1, begin + 100.0);
            CHECK(title_button(&s, BTN_START, 1, begin + 900.0, &held) == TITLE_BEGIN);
            CHECK(s.chip == (pick == TITLE_CONTINUE ? 1 : chip_step(1, -1)));
        }
        /* the timer is just pulling one out: the band gets the one that is still seen, not the next. After R1
         * it gets the one that was asked for */
        for (int by_hand = 0; m == MOTION_FULL && by_hand < 2; ++by_hand)
            for (double t = 0.0; t < 2.0 * TITLE_OUT_MS; t += 10.0) {
                title_state o = with_chips(m, 1, 0);
                title_layout l;
                title_pose q;
                const double now = begin + TITLE_CYCLE_MS + t;
                if (by_hand)
                    step(&o, BTN_R1, now - t + 1.0);
                title_layout_compute(&l, 640, 480);
                title_pose_at(&o, &l, now, &q);
                CHECK(title_button(&o, BTN_SOUTH, 1, now + 1.0, &held) == TITLE_BEGIN);
                CHECK(o.chip == (by_hand ? chip_step(1, 2) : t + 1.0 < TITLE_OUT_MS ? q.chip : chip_step(1, 1)));
                CHECK(title_chip(&o, now + 1000.0) == o.chip);
            }
        title_state s = with_chips(m, 2, 1); /* back from a band that is not kept: CONTINUE is another song */
        title_chips(&s, 2, 4);
        CHECK(title_chip(&s, begin + 1.0) == 2);
        CHECK(title_button(&s, BTN_SOUTH, 1, begin + 10.0, &held) == TITLE_BEGIN && s.chip == 4);
        s = with_chips(m, 2, 1); /* a song from the list brings its own */
        title_leave(&s, begin + 3.3 * TITLE_CYCLE_MS, 4);
        CHECK(s.chip == 4);
    }

    /* the swap: out at the top, another in, and it sits; the wave sets out from there */
    const int next = chip_step(0, 1);
    const double at0 = TITLE_DONE_MS + TITLE_CYCLE_MS;
    title_state s = with_chips(MOTION_FULL, 0, 0);
    for (int z = 0; z < SIZES; ++z) {
        title_layout l;
        title_layout_compute(&l, sizes[z][0], sizes[z][1]);
        CHECK(!memcmp(&l.plate, &(title_rect){ at(&s, z, at0 - 1.0).plate.x, at(&s, z, at0 - 1.0).plate.y, l.plate.w, l.plate.h }, sizeof l.plate));
        int was = l.plate.y;
        for (double t = 0.0; t < TITLE_OUT_MS; t += 10.0) {
            const title_pose q = at(&s, z, at0 + t);
            CHECK(q.chip == 0 && q.plate.y <= was && q.cover && !q.contacts && !q.lights);
            was = q.plate.y;
        }
        CHECK(at(&s, z, at0 + TITLE_OUT_MS).plate.y == -l.plate.h);
        for (double t = TITLE_OUT_MS; t < TITLE_OUT_MS + TITLE_IN_MS; t += 10.0) {
            const title_pose q = at(&s, z, at0 + t);
            CHECK(q.chip == next && q.plate.y >= was - l.h && q.window.y - q.plate.y == l.window.y - l.plate.y);
        }
        CHECK(at(&s, z, at0 + 210.0).plate.y == l.plate.y + 4 && at(&s, z, at0 + TITLE_SWAP_MS).plate.y == l.plate.y);
        const title_pose q = at(&s, z, at0 + 400.0);
        CHECK(complete(&q) && q.chip == next && q.wave_at == 1000.0 + at0 + TITLE_SWAP_MS); /* over in 0.4 s */
    }

    /* a rhythm on R1 faster than the swap: every press counts and the cartridge never jumps */
    s = with_chips(MOTION_FULL, 0, 0);
    for (int k = 0; k < 9; ++k) {
        const double t = 3000.0 + 60.0 * k + 17.0 * (k & 1);
        const title_pose before = at(&s, 0, t);
        step(&s, BTN_R1, 1000.0 + t);
        const title_pose after = at(&s, 0, t);
        CHECK(abs(after.plate.y - before.plate.y) <= 1 && title_chip(&s, 1000.0 + t) == chip_step(0, k + 1));
    }

    /* CONTINUE from another chip: the song's cartridge goes in first, then the window opens */
    s = with_chips(MOTION_FULL, 1, 1);
    const double go = 1000.0 + TITLE_DONE_MS + 1.5 * TITLE_CYCLE_MS;
    title_button(&s, BTN_SOUTH, 1, go, &held);
    title_beat(&s, go + 20.0);
    CHECK(s.t_go == go + TITLE_SWAP_MS && at(&s, 0, go - 1000.0 + 50.0).chip == chip_step(1, 1) && at(&s, 0, go - 1000.0 + 150.0).chip == 1);
    CHECK(title_tick(&s, go + 21.0) && !title_tick(&s, go + TITLE_SWAP_MS + TITLE_OPEN_MS - 1.0) && s.phase == TITLE_LEAVING);
    title_tick(&s, go + TITLE_SWAP_MS + TITLE_OPEN_MS);
    CHECK(s.phase == TITLE_GONE);
    /* on its own chip nothing is swapped and nothing waits */
    s = with_chips(MOTION_FULL, 1, 1);
    title_button(&s, BTN_SOUTH, 1, 4000.0, &held);
    title_beat(&s, 4020.0);
    CHECK(s.t_go == 4020.0 && s.t_swap < 0.0);

    /* while it still falls there is nothing to pull out: another one falls */
    s = with_chips(MOTION_FULL, 1, 0);
    step(&s, BTN_R1, 1100.0);
    CHECK(at(&s, 0, 101.0).chip == chip_step(1, 1) && s.t_swap < 0.0 && at(&s, 0, 101.0).plate.y < 32);
    /* no motion: it is there on the next frame */
    s = with_chips(MOTION_OFF, 1, 0);
    step(&s, BTN_R1, 2000.0);
    const title_pose cut = at(&s, 0, 1000.0);
    CHECK(complete(&cut) && cut.chip == chip_step(1, 1) && cut.wave_at < 0.0);
    /* nonsense from outside */
    title_chips(&s, 99, 99);
    CHECK(s.chip == chip_at(0) && s.own == s.chip);

    /* a first launch: from the 8-bit chip through the newer ones, and round to the oldest */
    static const int first_time[6] = { SC_ENGINE_CHIP, SC_ENGINE_QUAD, SC_ENGINE_FM, SC_ENGINE_WAVE, SC_ENGINE_SID,
                                       SC_ENGINE_CHIP };
    s = with_chips(MOTION_FULL, SC_ENGINE_CHIP, 0);
    for (int k = 0; k < 6; ++k)
        CHECK(title_chip(&s, 1000.0 + TITLE_DONE_MS + (k + 0.5) * TITLE_CYCLE_MS) == first_time[k]);
}

static void test_rest(void)
{
    title_state s = begun(MOTION_FULL, 3);
    uint32_t held = 0;
    CHECK(title_notes(&s, 1281.0) == 0 && title_notes(&s, 1282.0) == 1 && title_notes(&s, 1350.0) == 3);
    CHECK(title_notes(&s, 1470.0) == 12 && title_notes(&s, 1583.0) == 0);
    title_button(&s, BTN_SOUTH, 1, 1350.0, &held);
    CHECK(title_notes(&s, 1350.0) == 0);

    s = begun(MOTION_FULL, 3);
    for (int i = 0; i < 40; ++i)
        title_cost(&s, i % TITLE_SLOW_FRAMES == 0 ? 3.0 : 20.0, 14.0);
    CHECK(!s.slow);
    for (int i = 0; i < TITLE_SLOW_FRAMES; ++i)
        title_cost(&s, 20.0, 14.0);
    CHECK(s.slow && at(&s, 0, 700.0).look == 1 && at(&s, 0, 700.0).wave_at < 0.0);
}

int main(void)
{
    test_layout();
    test_letters();
    test_arrival();
    test_press();
    test_choices();
    test_again();
    test_chips();
    test_rest();
    printf("test_title: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
