/* Widths of buttons and hints. See keys_shape.h. No SDL. */
#include "keys_shape.h"
#include "font.h"

#define BIT(b) (1u << (b))

static int words(const char *s) { return font_measure(FONT_UI_M, s); }

const char *keys_cap(int b)
{
    static const char *const name[BTN_COUNT + 1] = {
        [BTN_L1] = "L1", [BTN_L2] = "L2", [BTN_R1] = "R1", [BTN_R2] = "R2",
        [BTN_START] = "Start", [BTN_SELECT] = "Select", [BTN_MENU] = "Menu"
    };
    return name[b];
}

uint32_t keys_held(const ui_binding *b)
{
    return b->hold == HOLD_DPAD ? 15u << BTN_UP : BIT(b->hold);
}

int keys_measure(uint32_t buttons, int size)
{
    int w = 0;
    if (buttons & (15u << BTN_UP))
        w += size + PIECE_GAP;
    if (buttons & (15u << BTN_NORTH))
        w += size + PIECE_GAP;
    for (int b = BTN_L1; b <= BTN_MENU; ++b)
        if (buttons & BIT(b))
            w += words(keys_cap(b)) + 8 + PIECE_GAP;
    return w ? w - PIECE_GAP : 0;
}

int hint_pressed_with(const ui_binding *b) { return b->hold == BTN_SELECT; }

int hint_measure(const ui_binding *b, const char *label)
{
    int w = words(label);
    if (hint_pressed_with(b))
        return w + keys_measure(BIT(b->hold), KEYS_S) + 2 * PIECE_GAP + words("+") + keys_measure(b->show, KEYS_S) + WORD_GAP;
    if (b->hold >= 0 || (b->key & KEY_LONG))
        w += words("hold") + WORD_GAP;
    const uint32_t show = b->hold >= 0 ? keys_held(b) : b->show;
    return show ? w + keys_measure(show, KEYS_S) + WORD_GAP : w; /* nothing: the words say it all */
}

int hint_joined(const ui_binding *a, const ui_binding *b)
{
    return a && KEY_BUTTON(a->key) != KEY_BUTTON(b->key) && b->hold == KEY_BUTTON(a->key) && (a->key & KEY_TAP);
}

int hint_gap(const ui_binding *was, const ui_binding *b)
{
    return !was ? 0 : hint_joined(was, b) ? 7 : 9;
}

int hint_count(int ctx, int w, int playing, int band, int *width)
{
    const ui_binding *b, *was = NULL;
    int n = 0;
    for (*width = 0; (b = binding_hint(ctx, n + 1)) != NULL; ++n) {
        const char *label = binding_label(b, playing, band);
        const int one = hint_gap(was, b) + (hint_joined(was, b) ? words("hold") + WORD_GAP + words(label)
                                                               : hint_measure(b, label));
        if (*width + one > w - 8)
            break;
        *width += one;
        was = b;
    }
    return n;
}
