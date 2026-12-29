/* Press grammar. See press.h. No SDL. */
#include "press.h"

#include <string.h>

#define BIT(b) (1u << (b))
#define SHOULDERS (BIT(BTN_L1) | BIT(BTN_R1)) /* those with a layer */

void press_init(press_state *s, int tap_ms)
{
    memset(s, 0, sizeof *s);
    if (tap_ms < PRESS_TAP_MIN_MS) tap_ms = PRESS_TAP_MIN_MS;
    if (tap_ms > PRESS_TAP_MAX_MS) tap_ms = PRESS_TAP_MAX_MS;
    s->tap_us = (uint64_t)tap_ms * 1000u;
    s->first = PRESS_NO_LAYER;
    memset(s->layer, PRESS_NO_LAYER, sizeof s->layer);
    s->repeat_button = PRESS_NO_LAYER;
    s->alone = PRESS_NO_LAYER;
}

static void put(press *out, int kind, int button, uint8_t layer)
{
    out->kind = (uint8_t)kind;
    out->button = (uint8_t)button;
    out->layer = layer;
}

int press_feed(press_state *s, int button, int down, uint64_t t_us, press out[2])
{
    if (button < 0 || button >= BTN_COUNT || !!(s->held & BIT(button)) == !!down)
        return 0; /* no change: a second source holding the same button */
    const uint32_t bit = BIT(button);

    if (down) {
        uint8_t layer = PRESS_NO_LAYER;
        s->clean = 0; /* anything going down spoils the tap of what is already held */
        if (bit & SHOULDERS) {
            if (!(s->held & (SHOULDERS | BIT(BTN_SELECT))))
                s->clean = bit;
            if (s->held & BIT(BTN_SELECT))
                s->first = PRESS_SPENT;
            else if (s->first == PRESS_NO_LAYER || s->first == PRESS_SPENT)
                s->first = (uint8_t)button;
            else
                layer = s->first; /* a second shoulder is a button of the first one's layer */
        } else {
            layer = s->first;
            if (button == BTN_L2 && !(s->held & (SHOULDERS | BIT(BTN_SELECT))))
                s->clean = bit;
        }
        s->alone = s->held ? PRESS_NO_LAYER : (uint8_t)button;
        s->held |= bit;
        s->layer[button] = layer;
        s->t_down[button] = t_us;
        if (layer == PRESS_NO_LAYER) {
            s->repeat_button = (uint8_t)button;
            s->t_repeat = t_us + PRESS_REPEAT_FIRST_US;
            s->t_run = t_us;
            s->run_us = 0;
            s->run_steps = 0;
        } else {
            s->repeat_button = PRESS_NO_LAYER;
        }
        put(out, PRESS_DOWN, button, layer);
        return 1;
    }

    uint8_t layer = s->layer[button];
    /* L2 is a tap until it has become a long press */
    int tap = (s->clean & bit) && (button == BTN_L2 || t_us - s->t_down[button] < s->tap_us);
    s->held &= ~bit;
    s->alone = PRESS_NO_LAYER;
    s->clean &= ~bit;
    s->layer[button] = PRESS_NO_LAYER;
    if (s->repeat_button == button)
        s->repeat_button = PRESS_NO_LAYER;
    if (!(s->held & SHOULDERS))
        s->first = PRESS_NO_LAYER;
    else if (s->first == button) /* one shoulder is still down, but it was not alone */
        s->first = button == BTN_L1 ? (uint8_t)BTN_R1 : (uint8_t)PRESS_SPENT;
    put(out, PRESS_UP, button, layer);
    if (tap)
        put(out + 1, PRESS_TAP, button, PRESS_NO_LAYER);
    return tap ? 2 : 1;
}

int press_layer_open(const press_state *s, int shoulder, uint64_t now_us)
{
    if (s->first != shoulder)
        return 0;
    return !(s->clean & BIT(shoulder)) || now_us - s->t_down[shoulder] >= s->tap_us;
}

int press_repeat(press_state *s, uint32_t mask, uint64_t now_us)
{
    if (s->repeat_button >= BTN_COUNT || !(mask & BIT(s->repeat_button)) || now_us < s->t_repeat)
        return -1;
    s->t_repeat = now_us + PRESS_REPEAT_NEXT_US; /* never catches up after a slow frame */
    return s->repeat_button;
}

int press_run_steps(uint64_t held_us)
{
    if (held_us < PRESS_RUN_FIRST_US)
        return 0;
    /* the pace grows evenly up to the full one and stays there; the steps are the area under it */
    const double t = (double)(held_us - PRESS_RUN_FIRST_US) / 1e6;
    const double full = (double)(PRESS_RUN_FULL_US - PRESS_RUN_FIRST_US) / 1e6;
    const double up = t < full ? t : full;
    return 1 + (int)(PRESS_RUN_SLOW * up + 0.5 * (PRESS_RUN_FAST - PRESS_RUN_SLOW) * up * up / full +
                     PRESS_RUN_FAST * (t - up));
}

int press_run(press_state *s, uint32_t mask, uint64_t now_us, int *button)
{
    const uint32_t held = s->held & mask;
    if (held & (held - 1u))
        s->repeat_button = PRESS_NO_LAYER;
    if (s->repeat_button >= BTN_COUNT || !(mask & BIT(s->repeat_button)) || now_us <= s->t_run)
        return 0;
    const uint64_t gone = now_us - s->t_run;
    s->t_run = now_us;
    s->run_us += gone < PRESS_RUN_STALL_US ? gone : PRESS_RUN_STALL_US;
    const int steps = press_run_steps(s->run_us), due = steps - s->run_steps;
    s->run_steps = steps;
    *button = s->repeat_button;
    return due;
}

int press_long(press_state *s, int button, uint64_t now_us)
{
    const int alone = button == BTN_L2 ? (s->clean & BIT(button)) != 0 : s->alone == button;
    if (!alone || now_us < s->t_down[button] + PRESS_LONG_US)
        return 0;
    s->alone = PRESS_NO_LAYER;
    s->clean &= ~BIT(button);
    return 1;
}
