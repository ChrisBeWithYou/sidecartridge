/* The press grammar of writing chords. See chord_keys.h. No SDL. */
#include "chord_keys.h"
#include "bindings.h"

#include <string.h>

#define BIT(b) (1u << (b))
#define DIRS   (BIT(BTN_UP) | BIT(BTN_DOWN) | BIT(BTN_LEFT) | BIT(BTN_RIGHT))
#define FACES  (BIT(BTN_NORTH) | BIT(BTN_EAST) | BIT(BTN_SOUTH) | BIT(BTN_WEST))
#define MODS   (BIT(BTN_L2) | BIT(BTN_SELECT))

void chord_keys_init(chord_keys *k)
{
    memset(k, 0, sizeof *k);
    k->face = k->dir = -1;
}

int chord_keys_direction(const chord_keys *k)
{
    if (k->dir >= 0 && (k->held & BIT(k->dir)))
        return k->dir;
    for (int b = BTN_UP; b <= BTN_RIGHT; ++b)
        if (k->held & BIT(b))
            return b;
    return -1;
}

int chord_keys_moves(const chord_keys *k, uint32_t poll)
{
    const int d = chord_keys_direction(k);
    return d >= 0 && !(k->used & BIT(d)) && poll - k->down[d] < CHORD_TAP_POLLS;
}

int chord_keys_modifier(const chord_keys *k)
{
    return k->held & BIT(BTN_SELECT) ? BTN_SELECT : k->held & BIT(BTN_L2) ? BTN_L2 : -1;
}

void chord_keys_other(chord_keys *k)
{
    k->used |= k->held;
    k->face = -1;
}

static int say(chord_press *out, int key, int hold, int late)
{
    out->key = (uint8_t)key;
    out->hold = (int8_t)hold;
    out->late = (uint8_t)late;
    return 1;
}

static int pressed(chord_keys *k, int detail, int button, uint32_t poll, chord_press *out)
{
    const uint32_t bit = BIT(button), before = k->held;
    const int mod = chord_keys_modifier(k), face = k->face;
    k->used = (k->used | before) & ~bit;
    k->held |= bit;
    k->down[button] = poll;
    k->face = -1;

    if (bit & DIRS) {
        k->dir = button;
        if (mod == BTN_SELECT) {
            k->used |= bit;
            return 0;
        }
        if (mod == BTN_L2) {
            k->used |= bit;
            return !detail && say(out, button, BTN_L2, 0);
        }
        if (detail) {
            k->used |= bit;
            return say(out, button, before & BIT(BTN_SOUTH) ? BTN_SOUTH : before & BIT(BTN_WEST) ? BTN_WEST : -1, 0);
        }
        if (face >= 0 && poll - k->face_poll <= CHORD_LATE_POLLS) {
            k->used |= bit;
            return say(out, face, button, 1);
        }
        if (before & FACES) /* the thumb has not left the last chord yet: this is for the next one */
            k->used |= bit;
        return 0;
    }
    if (bit & FACES) {
        if (detail) /* South and West wait for a direction; the table knows the others */
            return say(out, button, mod, 0);
        if (mod >= 0)
            return say(out, button, mod, 0);
        const int dir = chord_keys_direction(k);
        if (dir < 0) {
            k->face = button;
            k->face_poll = poll;
        }
        return say(out, button, dir, 0);
    }
    if (button == BTN_R2)
        return say(out, BTN_R2, mod, 0);
    return 0; /* a modifier on its own */
}

int chord_keys_feed(chord_keys *k, int detail, int button, int down, uint32_t poll, chord_press *out)
{
    if (button < 0 || button >= BTN_COUNT || !!(k->held & BIT(button)) == !!down)
        return 0;
    if (down)
        return pressed(k, detail, button, poll, out);
    const uint32_t bit = BIT(button);
    const int tap = !(k->used & bit) && poll - k->down[button] < CHORD_TAP_POLLS &&
                    ((bit & MODS) || (!detail && (bit & DIRS)));
    k->held &= ~bit;
    k->used &= ~bit;
    return tap && say(out, KEY_TAP | button, -1, 0);
}
