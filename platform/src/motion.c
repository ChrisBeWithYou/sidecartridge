/* Motion vocabulary and the swap timeline. No SDL. */
#include "motion.h"

#include <math.h>
#include <string.h>

double ease_clamp(double u)
{
    if (!(u > 0.0)) return 0.0; /* also NaN */
    if (u > 1.0) return 1.0;
    return u;
}

double ease_out(double u)
{
    u = 1.0 - ease_clamp(u);
    return 1.0 - u * u * u;
}

double ease_in(double u)
{
    u = ease_clamp(u);
    return u * u * u;
}

double motion_exp(double x)
{
    if (x < -700.0) return 0.0;
    if (x > 700.0) x = 700.0;
    /* x = k ln2 + r with |r| <= ln2 / 2, then a Taylor series for e^r. */
    double kf = x * 1.4426950408889634;
    int k = (int)(kf < 0.0 ? kf - 0.5 : kf + 0.5);
    double r = x - (double)k * 0.6931471805599453;
    double term = 1.0, sum = 1.0;
    for (int i = 1; i <= 13; ++i) {
        term *= r / (double)i;
        sum += term;
    }
    return ldexp(sum, k);
}

double ease_decay(double t_ms, double beat_ms)
{
    if (t_ms <= 0.0) return t_ms < 0.0 ? 0.0 : 1.0;
    double tau = beat_ms > 1.0 ? beat_ms / 4.0 : 1.0;
    return motion_exp(-t_ms / tau);
}

double motion_progress(double now_ms, double start_ms, double dur_ms)
{
    if (dur_ms <= 0.0) return now_ms >= start_ms ? 1.0 : 0.0;
    return ease_clamp((now_ms - start_ms) / dur_ms);
}

double motion_lerp(double a, double b, double u)
{
    return a + (b - a) * u;
}

double motion_beat_ms(double bpm)
{
    if (!(bpm > 1.0)) bpm = 1.0;
    return 60000.0 / bpm;
}

double swap_length(int quick)
{
    return quick ? SWAP_QUICK_LIGHT_END : SWAP_LIGHT_END;
}

void swap_eval(int dir, int quick, double slide_w, double t, swap_pose *p)
{
    memset(p, 0, sizeof *p);
    dir = dir < 0 ? -1 : 1;
    p->teeth = -1.0;
    if (t < 0.0) {
        p->phase = SWAP_IDLE;
        p->old_visible = 1;
        p->light = 1.0;
        return;
    }
    if (quick) {
        if (t < SWAP_QUICK_SLIDE_END) {
            double u = ease_out(t / SWAP_QUICK_SLIDE_END);
            p->phase = SWAP_SLIDE;
            p->old_visible = p->new_visible = 1;
            p->old_dx = -dir * slide_w * u;
            p->new_dx = dir * slide_w * (1.0 - u);
        } else if (t < SWAP_QUICK_LIGHT_END) {
            p->phase = SWAP_LIGHT;
            p->new_visible = 1;
            p->light = ease_out((t - SWAP_QUICK_SLIDE_END) /
                                (SWAP_QUICK_LIGHT_END - SWAP_QUICK_SLIDE_END));
            p->teeth = p->light;
        } else {
            p->phase = SWAP_DONE;
            p->new_visible = 1;
            p->light = 1.0;
        }
        return;
    }
    if (t < SWAP_EJECT_END) {
        p->phase = SWAP_EJECT;
        p->old_visible = 1;
        p->old_dy = -SWAP_RISE * ease_in(t / SWAP_EJECT_END);
    } else if (t < SWAP_SLIDE_END) {
        double u = ease_out((t - SWAP_EJECT_END) / (SWAP_SLIDE_END - SWAP_EJECT_END));
        p->phase = SWAP_SLIDE;
        p->old_visible = p->new_visible = 1;
        p->old_dx = -dir * slide_w * u;
        p->new_dx = dir * slide_w * (1.0 - u);
        p->old_dy = p->new_dy = -SWAP_RISE;
    } else if (t < SWAP_SEAT_END) {
        double u = (t - SWAP_SLIDE_END) / (SWAP_SEAT_END - SWAP_SLIDE_END);
        p->phase = SWAP_SEAT;
        p->new_visible = 1;
        p->new_dy = -SWAP_RISE * (1.0 - ease_in(u));
    } else if (t < SWAP_THUNK_END) {
        p->phase = SWAP_THUNK;
        p->new_visible = 1;
        p->socket_dy = SWAP_OVERSHOOT;
        p->new_dy = SWAP_OVERSHOOT;
        p->teeth = 0.0;
    } else if (t < SWAP_FLASH_END) {
        p->phase = SWAP_FLASH;
        p->new_visible = 1;
        p->flash = 1;
        p->teeth = 0.0;
    } else if (t < SWAP_LIGHT_END) {
        p->phase = SWAP_LIGHT;
        p->new_visible = 1;
        p->light = ease_out((t - SWAP_FLASH_END) / (SWAP_LIGHT_END - SWAP_FLASH_END));
        p->teeth = p->light;
    } else {
        p->phase = SWAP_DONE;
        p->new_visible = 1;
        p->light = 1.0;
    }
}
