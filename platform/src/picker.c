/* The band picker's state. See picker.h. No SDL. */
#include "picker.h"
#include "motion.h"
#include "stage_model.h"

#include <string.h>

void label_slide_reset(label_slide *s, int at)
{
    s->from = s->to = at;
    s->dir = 1;
    s->t0 = -1e9;
    s->len = T_L;
}

void label_slide_go(label_slide *s, int to, int dir, double now)
{
    int moving = now - s->t0 < s->len;
    s->from = s->to;
    s->to = to;
    s->dir = dir < 0 ? -1 : 1;
    s->t0 = now;
    s->len = moving ? T_S : T_L;
}

int label_slide_at(const label_slide *s, double now, double span, double *old_dx, double *new_dx)
{
    double u = motion_progress(now, s->t0, s->len);
    if (u >= 1.0) {
        *old_dx = *new_dx = 0.0;
        return 0;
    }
    u = ease_out(u);
    *old_dx = -(double)s->dir * span * u;
    *new_dx = (double)s->dir * span * (1.0 - u);
    return 1;
}

void picker_init(picker *p)
{
    memset(p, 0, sizeof *p);
    p->t_open = p->t_row = p->t_nudge = -1e9;
    label_slide_reset(&p->cart, 0);
    label_slide_reset(&p->crate, 0);
    label_slide_reset(&p->who, 0);
    label_slide_reset(&p->sound, 0);
}

void picker_toggle(picker *p, double now)
{
    p->open = !p->open;
    p->t_open = now;
    p->from = p->row;
    p->t_row = p->t_nudge = -1e9;
}

void picker_move_row(picker *p, int dir, double now)
{
    p->from = p->row;
    p->row = (p->row + (dir < 0 ? ROW_COUNT - 1 : 1)) % ROW_COUNT;
    p->t_row = now;
    p->t_nudge = -1e9;
}

static void ask(picker_request *out, int type, int dir, int seat)
{
    memset(out, 0, sizeof *out);
    out->type = (uint8_t)type;
    out->dir = (int8_t)(dir < 0 ? -1 : 1);
    out->seat = (uint8_t)seat;
}

int picker_change(picker *p, int dir, double now, picker_request *out)
{
    static const uint8_t type[ROW_COUNT] = { REQ_ENGINE, REQ_STYLE, REQ_DENSITY, REQ_NONE };
    dir = dir < 0 ? -1 : 1;
    p->nudge = dir;
    p->t_nudge = now;
    if (p->row == ROW_PLAYERS) {
        p->chair = (p->chair + SC_MAX_SEATS + dir) % SC_MAX_SEATS;
        label_slide_reset(&p->who, 0);
        label_slide_reset(&p->sound, 0);
        return 0;
    }
    ask(out, type[p->row], dir, 0);
    return 1;
}

int picker_sit(picker *p, int dir, double now, picker_request *out)
{
    if (p->row != ROW_PLAYERS)
        return 0;
    ask(out, REQ_PLAYER, dir, stage_chair_seat(p->chair));
    label_slide_go(&p->who, 0, dir, now);
    p->who.len = T_S; /* every move of the wheel is short */
    label_slide_reset(&p->sound, 0);
    return 1;
}

int picker_sound(picker *p, int dir, double now, picker_request *out)
{
    if (p->row != ROW_PLAYERS)
        return 0;
    ask(out, REQ_SOUND, dir, stage_chair_seat(p->chair));
    label_slide_go(&p->sound, 0, dir, now);
    p->sound.len = T_S;
    return 1;
}

/* ---- Layout --------------------------------------------------------------------- */

#define EDGE    16  /* to the sides of the screen */
#define TOP     8
#define GAP     6
#define BAR     24  /* the hint bar and a gap */
#define TALL    720 /* from here on the players stand below the rows */
#define ROOM    140 /* for them, numbers and hint bar included */
#define STRIP   50

int picker_shows_players(int h)
{
    return h >= TALL;
}

void picker_layout(const picker *p, int w, int h, double now, int still, picker_box out[ROW_COUNT])
{
    int bottom = h - (picker_shows_players(h) ? ROOM : BAR);
    int strip = picker_shows_players(h) ? STRIP + 6 : STRIP;
    int spare = bottom - TOP - (ROW_COUNT - 1) * GAP - ROW_COUNT * strip; /* the tall row's */
    double u = still ? 1.0 : ease_out(motion_progress(now, p->t_row, T_M));
    int grown = p->row == p->from ? spare : (int)((double)spare * u);
    int y = TOP;
    for (int i = 0; i < ROW_COUNT; ++i) {
        out[i].x = EDGE;
        out[i].w = w - 2 * EDGE;
        out[i].y = y;
        out[i].h = strip + (i == p->row ? grown : i == p->from ? spare - grown : 0);
        y += out[i].h + GAP;
    }
}

/* ---- Seats, roles and mutes ------------------------------------------------------ */

/* By seat: chords, bass, arp, lead, section, spare, spare, drums (sc_song_demo). */
static const uint8_t mute_button[SC_MAX_SEATS] = {
    BTN_UP, BTN_DOWN, BTN_WEST, BTN_SOUTH, BTN_RIGHT, BTN_NORTH, BTN_EAST, BTN_LEFT
};

int picker_mute_button(int seat)
{
    return seat >= 0 && seat < SC_MAX_SEATS ? mute_button[seat] : -1;
}

int picker_mute_seat(int button)
{
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (mute_button[i] == button)
            return i;
    return -1;
}

int picker_home_role(int seat)
{
    static const uint8_t home[SC_MAX_SEATS] = {
        SC_SEAT_CHORDS, SC_SEAT_BASS, SC_SEAT_ARP, SC_SEAT_LEAD,
        SC_SEAT_SECTION, SC_SEAT_SECTION, SC_SEAT_LEAD, SC_SEAT_DRUMS
    };
    return seat >= 0 && seat < SC_MAX_SEATS ? home[seat] : SC_SEAT_CHORDS;
}

int picker_next_role(int now, int suggested, int dir)
{
    int8_t list[SC_SEAT_ROLE_COUNT + 1];
    int n = 0, at = 0;
    list[n++] = -1;
    if (suggested >= 0 && suggested < SC_SEAT_ROLE_COUNT)
        list[n++] = (int8_t)suggested;
    for (int r = 0; r < SC_SEAT_ROLE_COUNT; ++r)
        if (r != suggested)
            list[n++] = (int8_t)r;
    for (int i = 0; i < n; ++i)
        if (list[i] == now)
            at = i;
    return list[(at + (dir < 0 ? n - 1 : 1)) % n];
}

#define VOICES SC_SEAT_DRUMS /* the roles before the drums */

int picker_sound_count(int role)
{
    return role == SC_SEAT_DRUMS ? (int)SC_ENGINE_COUNT : (int)SC_ENGINE_COUNT * (int)VOICES;
}

int picker_sound_index(int role, picker_tone t)
{
    return role == SC_SEAT_DRUMS ? t.engine : t.engine * (int)VOICES + t.voice;
}

picker_tone picker_sound_step(int role, picker_tone now, int dir)
{
    int n = picker_sound_count(role), i = picker_sound_index(role, now);
    i = (i + (dir < 0 ? n - 1 : 1)) % n;
    picker_tone t = { i, SC_SEAT_DRUMS };
    if (role != SC_SEAT_DRUMS) {
        t.engine = i / (int)VOICES;
        t.voice = i % (int)VOICES;
    }
    return t;
}

picker_tone sound_pick_get(const sound_pick *p, int role, int band_engine)
{
    picker_tone t = { band_engine, role };
    if (p->role == role && role != PICK_NONE) {
        if (p->engine != PICK_FOLLOW)
            t.engine = p->engine;
        t.voice = p->voice;
    }
    return t;
}

void sound_pick_set(sound_pick *p, int role, int band_engine, picker_tone t)
{
    p->role = (uint8_t)role;
    p->engine = (uint8_t)(t.engine == band_engine ? PICK_FOLLOW : t.engine);
    p->voice = (uint8_t)t.voice;
}

void sound_pick_apply(const sound_pick *p, sc_seat *seat, int band_engine)
{
    const picker_tone t = sound_pick_get(p, seat->role, band_engine);
    seat->patch.engine = (uint8_t)t.engine;
    if (t.voice != seat->role) /* its own voice keeps what the style did to it */
        (void)sc_seat_set_voice(seat, (uint8_t)(1 + t.voice));
}

int picker_fill_more(int *asked, double held_ms, double since_bar_ms, double to_bar_ms)
{
    const int near = to_bar_ms <= FILL_EARLY_MS;
    /* later than its first 16th, the engine would take the bar after this one */
    const int late = since_bar_ms <= 0.05 * (since_bar_ms + to_bar_ms) && held_ms > since_bar_ms;
    if (held_ms < FILL_HOLD_MS)
        return 0;
    if (!near && !late) {
        *asked = 0;
        return 0;
    }
    if (*asked)
        return 0;
    *asked = 1;
    return 1;
}

int picker_post_window(double ms_to_bar)
{
    return ms_to_bar <= PICKER_POST_EARLY_MS && ms_to_bar >= PICKER_POST_LATE_MS;
}
