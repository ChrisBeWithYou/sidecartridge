/* The start screen's places, letters and timeline. See title_shape.h. No SDL. */
#include "title_shape.h"
#include "chip_order.h"
#include "app.h"
#include "motion.h"
#include "stage_model.h"

#include <stdio.h>
#include <string.h>

#define NEVER (-1.0)

/* ---- Places ---------------------------------------------------------------------- */

static title_rect rect(int x, int y, int w, int h)
{
    const title_rect r = { x, y, w, h };
    return r;
}

void title_layout_compute(title_layout *l, int w, int h)
{
    const int tall = w >= 720 && h >= 720;
    const int ox = (w - (tall ? 720 : 640)) / 2, oy = (h - (tall ? 720 : 480)) / 2;
    memset(l, 0, sizeof *l);
    l->w = w;
    l->h = h;
    if (tall) {
        l->plate = rect(ox + 16, oy + 64, 688, 632);
        l->window = rect(ox + 144, oy + 112, 432, 432);
        l->unit = 12;
        l->name_x = ox + 30;
        l->name_y = oy + 552;
        l->contact_w = 24;
        l->contact_h = 20;
        l->contact_pitch = 36;
    } else {
        l->plate = rect(ox + 64, oy + 32, 512, 416);
        l->window = rect(ox + 176, oy + 64, 288, 288);
        l->unit = 8;
        l->name_x = ox + 100;
        l->name_y = oy + 360;
        l->contact_w = 16;
        l->contact_h = 12;
        l->contact_pitch = 24;
    }
    l->chip_x = l->plate.x + 16;
    l->chip_y = l->plate.y + 8;
    l->contact_x = w / 2 - ((TITLE_CONTACTS - 1) * l->contact_pitch + l->contact_w) / 2;
    l->contact_y = l->plate.y + l->plate.h - l->contact_h;
}

/* ---- The name -------------------------------------------------------------------- */

/* Drawn for this screen: the large faces have no lower case. A bar is an empty column. */
static const char *const grid[TITLE_UNITS_H] = {
    "....|#|...#|....|....|....|...|...|...|#|...#|....|....",
    "....|.|...#|....|....|....|...|#..|...|.|...#|....|....",
    ".###|#|.###|.##.|.###|###.|#.#|###|#.#|#|.###|.###|.##.",
    "#...|#|#..#|#..#|#...|...#|##.|#..|##.|#|#..#|#..#|#..#",
    ".##.|#|#..#|####|#...|.###|#..|#..|#..|#|#..#|#..#|####",
    "...#|#|#..#|#...|#...|#..#|#..|#..|#..|#|#..#|#..#|#...",
    "###.|#|.###|.###|.###|.###|#..|.##|#..|#|.###|.###|.###",
    "....|.|....|....|....|....|...|...|...|.|....|...#|....",
    "....|.|....|....|....|....|...|...|...|.|....|###.|....",
};
static const uint8_t from[TITLE_LETTERS + 1] = { 0, 5, 7, 12, 17, 22, 27, 31, 35, 39, 41, 46, 51, 56 };

static int filled(int letter, int x, int y)
{
    return x >= from[letter] && x < from[letter + 1] - 1 && y >= 0 && y < TITLE_UNITS_H &&
           grid[y][x] == '#';
}

int title_letter_light(int i)
{
    return i >= 0 && i < TITLE_LETTERS && from[i + 1] - from[i] == 2;
}

int title_letter_rects(int i, title_rect out[TITLE_RECTS_MAX])
{
    uint8_t done[TITLE_UNITS_H][TITLE_UNITS_W];
    int n = 0;
    if (i < 0 || i >= TITLE_LETTERS)
        return 0;
    memset(done, 0, sizeof done);
    for (int y = 0; y < TITLE_UNITS_H; ++y)
        for (int x = from[i]; x < from[i + 1] - 1; ++x) {
            int w = 0, h = 1, same = 1;
            while (filled(i, x + w, y) && !done[y][x + w])
                ++w;
            if (!w)
                continue;
            while (same) { /* down as long as the row below has the same piece */
                for (int k = 0; k < w; ++k)
                    same &= filled(i, x + k, y + h) && !done[y + h][x + k];
                if (same && (filled(i, x - 1, y + h) || filled(i, x + w, y + h)))
                    same = 0;
                h += same;
            }
            for (int r = 0; r < h; ++r)
                memset(&done[y + r][x], 1, (size_t)w);
            if (n < TITLE_RECTS_MAX)
                out[n++] = rect(x, y, w, h);
        }
    return n;
}

/* A piece of outline between cells of `letter` and the outside. (dx, dy) leads outwards. */
static int border(int letter, int x, int y, int dx, int dy)
{
    if (title_letter_light(letter) && y == 0)
        return 0;
    return filled(letter, x, y) && !filled(letter, x + dx, y + dy);
}

int title_letter_edges(int i, title_edge out[TITLE_EDGES_MAX])
{
    static const int8_t to[4][2] = { { 0, -1 }, { 0, 1 }, { -1, 0 }, { 1, 0 } };
    int n = 0;
    if (i < 0 || i >= TITLE_LETTERS)
        return 0;
    for (int side = TITLE_TOP; side <= TITLE_RIGHT; ++side) {
        const int dx = to[side][0], dy = to[side][1], along = dy != 0; /* 1: it runs to the right */
        const int sx = along, sy = !along;
        for (int y = 0; y < TITLE_UNITS_H; ++y)
            for (int x = from[i]; x < from[i + 1] - 1; ++x) {
                if (!border(i, x, y, dx, dy) || border(i, x - sx, y - sy, dx, dy))
                    continue;
                int k = 1;
                while (border(i, x + k * sx, y + k * sy, dx, dy))
                    ++k;
                title_edge e;
                e.side = side;
                e.x0 = x + (side == TITLE_RIGHT);
                e.y0 = y + (side == TITLE_BOTTOM);
                e.x1 = e.x0 + k * sx;
                e.y1 = e.y0 + k * sy;
                e.turn0 = filled(i, x - sx + dx, y - sy + dy) ? -1 : 1;
                e.turn1 = filled(i, x + k * sx + dx, y + k * sy + dy) ? -1 : 1;
                if (n < TITLE_EDGES_MAX)
                    out[n++] = e;
            }
    }
    return n;
}

/* ---- The state ------------------------------------------------------------------- */

void title_init(title_state *s, int on, int motion)
{
    memset(s, 0, sizeof *s);
    s->phase = on ? TITLE_SHOWN : TITLE_GONE;
    s->motion = motion;
    s->looks = 1;
    s->t_swap = s->turn_at = NEVER;
    title_offer(s, 0, 0);
    s->t0 = s->t_press = s->t_go = NEVER;
}

int title_tick(title_state *s, double now)
{
    if (s->phase == TITLE_GONE)
        return 0;
    if (s->t0 < 0.0) {
        s->t0 = now;
        if (!s->early) /* else the press has shown it already */
            s->flower_at = s->motion == MOTION_FULL ? now + TITLE_SEAT_MS : now;
    }
    if (s->phase != TITLE_LEAVING)
        return 0;
    if (s->t_go < 0.0) {
        if (now - s->t_press < TITLE_WAIT_MS)
            return 0;
        title_beat(s, s->t_press + TITLE_WAIT_MS); /* no band to wait for */
    }
    if (!s->told) {
        s->told = 1;
        return 1;
    }
    if (now >= (s->early ? s->t_press + TITLE_DROP_MS : s->t_go + TITLE_OPEN_MS))
        s->phase = TITLE_GONE;
    return 0;
}

void title_beat(title_state *s, double at)
{
    if (s->phase != TITLE_LEAVING || s->t_go >= 0.0)
        return;
    s->t_go = at > s->t_press ? at : s->t_press;
    if (s->t_swap >= 0.0 && s->t_go < s->t_swap + TITLE_SWAP_MS) /* the cartridge sits first */
        s->t_go = s->t_swap + TITLE_SWAP_MS;
}

/* ---- Chips ------------------------------------------------------------------------ */

void title_chips(title_state *s, int first, int own)
{
    s->home = s->chip = s->from = chip_step(first, 0);
    s->own = chip_step(own, 0);
    s->cycling = 1;
}

/* How often the timer has changed the chip, and when it began to count. */
static int cycles(const title_state *s, double now, double *since)
{
    *since = s->t0 + (s->motion == MOTION_FULL ? TITLE_DONE_MS : 0.0);
    return !s->cycling || s->music || s->stopped || s->t0 < 0.0 || now < *since ? 0 : (int)((now - *since) / TITLE_CYCLE_MS);
}

/* With music: the next one comes by itself, and it is less than `early` to its downbeat. */
static int turns(const title_state *s, double now, double early)
{
    return s->music && s->cycling && !s->stopped && s->turn_at >= 0.0 && now >= s->turn_at - early;
}

/* The swap that was last, under way or over. */
typedef struct swap { int from, to; double at; } swap;

static swap last_swap(const title_state *s, double now)
{
    double since;
    const int n = cycles(s, now, &since);
    swap w = { s->from, s->chip, s->t_swap };
    if (turns(s, now, s->motion == MOTION_FULL ? TITLE_SWAP_MS : 0.0)) {
        w.from = s->chip;
        w.to = chip_step(s->chip, 1);
        w.at = s->motion == MOTION_FULL ? s->turn_at - TITLE_SWAP_MS : NEVER;
    }
    if (n) {
        w.from = chip_step(s->chip, n - 1);
        w.to = chip_step(s->chip, n);
        w.at = s->motion == MOTION_FULL ? since + n * TITLE_CYCLE_MS : NEVER;
    }
    return w;
}

int title_chip(const title_state *s, double now)
{
    return last_swap(s, now).to;
}

void title_heard(title_state *s, int chip, double at, double bar_ms)
{
    if (s->phase != TITLE_SHOWN || s->stopped)
        return;
    if (chip != s->chip) {
        s->from = s->chip;
        s->chip = chip;
        s->t_swap = s->motion == MOTION_FULL && s->turn_at >= 0.0 ? s->turn_at - TITLE_SWAP_MS : NEVER;
    }
    s->turn_at = at + TITLE_LOOP_BARS * bar_ms;
}

void title_silent(title_state *s, double now)
{
    if (s->music) {
        const swap w = last_swap(s, now);
        s->from = w.from;
        s->chip = w.to;
        s->t_swap = w.at;
    }
    s->turn_at = NEVER;
}

int title_wants(const title_state *s, double now)
{
    return !s->music ? title_chip(s, now) : turns(s, now, TITLE_TURN_MS) ? chip_step(s->chip, 1) : s->chip;
}

double title_seat(const title_state *s)
{
    const double first = s->t0 + (s->motion == MOTION_FULL ? TITLE_SEAT_MS : 0.0), sits = s->t_swap + TITLE_SWAP_MS;
    return s->t0 < 0.0 ? NEVER : s->t_swap >= 0.0 && sits > first ? sits : first;
}

/* How far the cartridge is out, t ms into a swap: 0 in its place .. 1 above the screen. */
static double lift(double t)
{
    return t < TITLE_OUT_MS ? ease_in(t / TITLE_OUT_MS)
         : t < TITLE_OUT_MS + TITLE_IN_MS ? 1.0 - ease_in((t - TITLE_OUT_MS) / TITLE_IN_MS) : 0.0;
}

/* Another chip from now on. One that is still on its way in turns back from where it is. */
static void plug(title_state *s, int chip, double at)
{
    const swap w = last_swap(s, at);
    const double t = at - w.at;
    s->from = w.from;
    s->chip = w.to;
    s->t_swap = w.at;
    s->stopped = 1;
    if (chip == s->chip)
        return;
    if (s->motion != MOTION_FULL || s->t0 < 0.0 || at < s->t0 + TITLE_SEAT_MS) {
        s->t_swap = NEVER; /* nothing sits there yet, or nothing moves */
    } else if (w.at >= 0.0 && t < TITLE_OUT_MS) {
        s->chip = chip; /* the old one is on its way out as it is */
        return;
    } else {
        double a = 0.0, b = TITLE_OUT_MS;
        const double up = w.at >= 0.0 ? lift(t) : 0.0;
        for (int i = 0; i < 24; ++i) { /* where on its way out it would be just there */
            const double m = 0.5 * (a + b);
            if (lift(m) < up) a = m; else b = m;
        }
        s->t_swap = at - (up > 0.0 ? a : 0.0);
        s->from = s->chip;
    }
    s->chip = chip;
}

void title_offer(title_state *s, int last, int saved)
{
    s->offers = 1u << TITLE_START | 1u << TITLE_NEW | 1u << TITLE_EXIT | (last ? 1u << TITLE_CONTINUE : 0u) | (saved ? 1u << TITLE_LOAD : 0u);
    s->choice = last ? TITLE_CONTINUE : TITLE_START;
}

static void choose(title_state *s, int button)
{
    const int by = button == BTN_UP || button == BTN_LEFT ? TITLE_CHOICES - 1 : 1;
    do
        s->choice = (s->choice + by) % TITLE_CHOICES;
    while (!((s->offers >> s->choice) & 1u));
}

void title_leave(title_state *s, double at, int chip)
{
    if (s->phase != TITLE_SHOWN)
        return;
    if (chip < 0 && s->music) {
        chip = title_wants(s, at);
    } else if (chip < 0) {
        const swap w = last_swap(s, at);
        /* the timer has just begun to pull one out: it is still the one that was meant */
        chip = !s->stopped && w.at >= 0.0 && at < w.at + TITLE_OUT_MS ? w.from : w.to;
    }
    plug(s, chip, at);
    s->t_press = at;
    s->early = s->motion == MOTION_FULL && (s->t0 < 0.0 || at < s->t0 + TITLE_SEAT_MS);
    if (s->early)
        s->flower_at = at;
    s->phase = s->motion == MOTION_OFF ? TITLE_GONE : TITLE_LEAVING;
}

void title_event(title_state *s, const sc_ui_event *e, double at)
{
    if (s->t_press < 0.0)
        return;
    if (e->type == SC_UI_BEAT) /* it may come after the note that falls on it */
        title_beat(s, at);
    if (e->type == SC_UI_NOTE_ON && !s->heard && at >= s->t_press) {
        s->heard = 1;
        printf("title: the first note is heard %.1f ms after the button\n", at - s->t_press);
    }
}

title_press title_button(title_state *s, int button, int down, double at, uint32_t *held)
{
    const uint32_t bit = 1u << button;
    title_press what = TITLE_PASS;
    if (down && s->phase == TITLE_SHOWN) {
        s->eaten |= bit;
        if (button <= BTN_RIGHT) {
            choose(s, button);
            what = TITLE_ATE;
        } else if (button == BTN_L1 || button == BTN_R1) {
            plug(s, chip_step(title_chip(s, at), button == BTN_R1 ? 1 : -1), at);
            s->stepped = 1;
            what = TITLE_ATE;
        } else if (s->choice == TITLE_LOAD || s->choice == TITLE_EXIT) {
            what = TITLE_ASK;
        } else {
            title_leave(s, at, s->choice == TITLE_CONTINUE ? s->own : -1);
            what = TITLE_BEGIN;
        }
    } else if (s->eaten & bit) {
        if (!down)
            s->eaten &= ~bit;
        what = TITLE_ATE;
    }
    *held &= ~s->eaten;
    return what;
}

void title_cost(title_state *s, double ms, double budget)
{
    if (s->phase == TITLE_GONE || s->slow)
        return;
    s->over = ms > budget ? s->over + 1 : 0;
    s->slow = s->over >= TITLE_SLOW_FRAMES;
}

/* ---- The picture ------------------------------------------------------------------ */

static int to_pixel(double v)
{
    return (int)(v < 0.0 ? v - 0.5 : v + 0.5);
}

/* Everything under way at t ms from the first frame, before any press. */
static void arrive(const title_state *s, double t, title_pose *q)
{
    const int full = s->motion == MOTION_FULL;
    q->contacts = !full || t >= TITLE_SEAT_MS + 8.0 * TITLE_CONTACTS ? TITLE_CONTACTS
                  : t < TITLE_SEAT_MS ? 0 : 1 + (int)((t - TITLE_SEAT_MS) / 8.0);
    if (q->contacts > TITLE_CONTACTS)
        q->contacts = TITLE_CONTACTS;
    q->lights = !full || t >= TITLE_SEAT_MS + 8.0 * TITLE_CONTACTS;
    for (int i = 0; i < TITLE_LETTERS; ++i)
        q->letter[i] = full ? ease_out(motion_progress(t, TITLE_SEAT_MS + 20.0 * i, 100.0)) : 1.0;
    q->look = s->looks - 1;
    if (full) {
        q->look = t >= TITLE_WAVE2_MS ? 2 : t >= TITLE_WAVE1_MS ? 1 : 0;
        if (q->look > s->looks - 1)
            q->look = s->looks - 1;
        if (q->look && !s->slow)
            q->wave_at = s->t0 + (q->look == 2 ? TITLE_WAVE2_MS : TITLE_WAVE1_MS);
    }
}

void title_pose_at(const title_state *s, const title_layout *l, double now, title_pose *out)
{
    title_pose *q = out;
    const double t = s->t0 < 0.0 ? 0.0 : now - s->t0;
    memset(q, 0, sizeof *q);
    q->cover = 1;
    q->plate = l->plate;
    q->window = l->window;
    q->grow = 0.9f;
    q->wave_at = NEVER;
    arrive(s, t, q);
    q->flower = now >= s->flower_at;
    q->chip = s->motion == MOTION_FULL && s->phase == TITLE_SHOWN && !s->stepped && t < TITLE_DONE_MS ? -1 : title_chip(s, now);

    int left = 0, up = 0, right = 0, down = 0; /* how far each edge of the window has gone */
    int fall = 0;
    if (s->phase != TITLE_GONE && s->motion == MOTION_FULL && (!s->early || s->phase == TITLE_SHOWN) && t < TITLE_SEAT_MS)
        fall = t < TITLE_FALL_MS
                   ? -to_pixel((double)(l->plate.y + l->plate.h) * (1.0 - ease_in(t / TITLE_FALL_MS))) : 4;
    const swap w = last_swap(s, now);
    const double in = w.at >= 0.0 && now >= w.at && s->phase != TITLE_GONE ? now - w.at : 1e9; /* into a swap */
    if (in < TITLE_SWAP_MS)
        fall = in < TITLE_OUT_MS + TITLE_IN_MS ? -to_pixel((double)(l->plate.y + l->plate.h) * lift(in)) : 4;
    if (in < TITLE_OUT_MS)
        q->chip = w.from;
    if (in < TITLE_SWAP_MS + 8.0 * TITLE_CONTACTS) {
        const int lit = in < TITLE_SWAP_MS ? 0 : 1 + (int)((in - TITLE_SWAP_MS) / 8.0);
        q->contacts = in < TITLE_OUT_MS ? 0 : lit < TITLE_CONTACTS ? lit : TITLE_CONTACTS;
        q->lights = 0;
    }
    if (in < TITLE_CYCLE_MS && in >= TITLE_SWAP_MS && !s->slow)
        q->wave_at = w.at + TITLE_SWAP_MS;
    if (s->phase == TITLE_GONE) { /* its last frame: wide open, nothing of the cartridge left */
        q->look = s->looks - 1;
        q->cover = 0;
        q->grow = 1.0f;
        q->wave_at = NEVER;
        left = l->window.x;
        up = l->window.y;
        right = l->w - l->window.x - l->window.w;
        down = l->h - l->window.y - l->window.h;
    } else if (s->phase == TITLE_LEAVING) {
        q->look = s->looks - 1; /* from here on it is the Stage */
        q->flash = now - s->t_press < T_S && in >= TITLE_SWAP_MS;
        if (s->early) {
            const double was = s->t0 < 0.0 ? 0.0 : s->t_press - s->t0;
            const double at = was < TITLE_FALL_MS ? (double)(l->plate.y + l->plate.h) * (ease_in(was / TITLE_FALL_MS) - 1.0) : 4.0;
            const double u = ease_in(motion_progress(now, s->t_press, TITLE_DROP_MS));
            fall = to_pixel(motion_lerp(at, (double)(l->h - l->plate.y), u));
            q->cover = 0;
            q->grow = 1.0f;
            q->wave_at = NEVER;
        } else if (s->t_go >= 0.0) {
            const double u = ease_out(motion_progress(now, s->t_go, TITLE_OPEN_MS));
            left = to_pixel(u * (double)l->window.x);
            up = to_pixel(u * (double)l->window.y);
            right = to_pixel(u * (double)(l->w - l->window.x - l->window.w));
            down = to_pixel(u * (double)(l->h - l->window.y - l->window.h));
            q->grow = (float)motion_lerp(0.9, 1.0, u);
        }
    }
    q->plate = rect(l->plate.x - left, l->plate.y - up + fall, l->plate.w + left + right, l->plate.h + up + down);
    q->window = rect(l->window.x - left, l->window.y - up + fall, l->window.w + left + right,
                     l->window.h + up + down);
    q->chip_x = l->chip_x;
    q->chip_y = l->chip_y - up + fall;
    q->name_x = l->name_x;
    q->name_y = l->name_y + down + fall;
    q->contact_x = l->contact_x;
    q->contact_y = l->contact_y + down + fall;
}

title_rect title_menu_place(const title_state *s, const title_layout *l, int i)
{
    static const uint8_t wide[TITLE_CHOICES] = { 68, 100, 60, 52, 50 }; /* the word and a little air */
    int all = 0, x = 0, w = 0;
    for (int k = 0, n = 0; k < TITLE_CHOICES; ++k) {
        if (!((s->offers >> k) & 1u))
            continue;
        if (n < i)
            x += wide[k];
        if (n++ == i)
            w = wide[k];
        all += wide[k];
    }
    return rect((l->w - all) / 2 + x, l->h - TITLE_MENU_H - 1, w, TITLE_MENU_H);
}
