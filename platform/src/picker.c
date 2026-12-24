/* The band picker's state. See picker.h. No SDL. */
#include "picker.h"
#include "motion.h"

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
    p->t_page = -1e9;
    label_slide_reset(&p->cart, 0);
    label_slide_reset(&p->crate, 0);
    label_slide_reset(&p->who, 0);
}

void picker_goto(picker *p, int page, double now)
{
    if (page == p->page)
        return;
    p->from = p->page;
    p->page = page;
    p->t_page = now;
}

void picker_back(picker *p, double now)
{
    picker_goto(p, p->page > PAGE_NONE ? p->page - 1 : PAGE_NONE, now);
}

void picker_move_chair(picker *p, int dir)
{
    p->chair = (p->chair + (dir < 0 ? SC_MAX_SEATS - 1 : 1)) % SC_MAX_SEATS;
}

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

int picker_post_window(double ms_to_bar)
{
    return ms_to_bar <= PICKER_POST_EARLY_MS && ms_to_bar >= PICKER_POST_LATE_MS;
}
