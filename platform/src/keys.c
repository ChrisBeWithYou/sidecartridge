/* Button pictures, hint bar and help page. See keys.h. */
#include "keys.h"
#include "bindings.h"
#include "melody.h"
#include "theme.h"

#include <stdio.h>
#include <string.h>

#define BIT(b) (1u << (b))
#define PIECE_GAP 3
/* The buttons held with a binding, as pictures. */
static uint32_t hold_mask(const ui_binding *b)
{
    return b->hold == HOLD_DPAD ? 15u << BTN_UP : BIT(b->hold);
}
#define DIM SC_RGB(0x57545E) /* the buttons that are not meant */

static const char *cap_name(int b)
{
    static const char *const name[BTN_COUNT + 1] = {
        [BTN_L1] = "L1", [BTN_L2] = "L2", [BTN_R1] = "R1", [BTN_R2] = "R2",
        [BTN_START] = "Start", [BTN_SELECT] = "Select", [BTN_MENU] = "Menu"
    };
    return name[b];
}

static int text_y(int y, int size)
{
    const font_face *f = &font_faces[FONT_UI_M];
    return y + (size + f->cap) / 2 - f->baseline;
}

static void draw_cross(gfx *g, uint32_t buttons, int x, int y, int size, uint32_t on, uint32_t off)
{
    static const int8_t at[4][2] = { { 1, 0 }, { 1, 2 }, { 0, 1 }, { 2, 1 } }; /* U D L R */
    int c = size / 3;
    x += (size - 3 * c) / 2;
    y += (size - 3 * c) / 2;
    gfx_rect(g, x + c, y + c, c, c, off);
    for (int i = 0; i < 4; ++i)
        gfx_rect(g, x + at[i][0] * c, y + at[i][1] * c, c, c, buttons & BIT(BTN_UP + i) ? on : off);
}

static void draw_diamond(gfx *g, uint32_t buttons, int x, int y, int size, uint32_t on, uint32_t off)
{
    static const int8_t at[4][2] = { { 0, -1 }, { 1, 0 }, { 0, 1 }, { -1, 0 } }; /* N E S W */
    int d = size / 3 + 1, k = (size - d) / 2, r = d / 2;
    for (int i = 0; i < 4; ++i) {
        int lit = (int)((buttons >> (BTN_NORTH + i)) & 1u), q = lit ? r : r - 1;
        int cx = x + size / 2 + at[i][0] * k, cy = y + size / 2 + at[i][1] * k;
        uint32_t c = lit ? on : off;
        gfx_rect(g, cx - q, cy - q + 1, 2 * q, 2 * q - 2, c); /* corners off: a round button */
        gfx_rect(g, cx - q + 1, cy - q, 2 * q - 2, 1, c);
        gfx_rect(g, cx - q + 1, cy + q - 1, 2 * q - 2, 1, c);
    }
}

/* g NULL: only the width. */
static int keys(gfx *g, uint32_t buttons, int x, int y, int size, uint32_t on, uint32_t off)
{
    const uint32_t dirs = 15u << BTN_UP, faces = 15u << BTN_NORTH;
    int pen = x;
    if (buttons & dirs) {
        if (g) draw_cross(g, buttons, pen, y, size, on, off);
        pen += size + PIECE_GAP;
    }
    if (buttons & faces) {
        if (g) draw_diamond(g, buttons, pen, y, size, on, off);
        pen += size + PIECE_GAP;
    }
    for (int b = BTN_L1; b <= BTN_MENU; ++b) {
        if (!(buttons & BIT(b)))
            continue;
        int w = font_measure(FONT_UI_M, cap_name(b)) + 8;
        if (g) {
            gfx_rect(g, pen, y + 2, w, size - 4, on);
            gfx_rect(g, pen + 2, y, w - 4, 2, on);
            gfx_rect(g, pen + 2, y + size - 2, w - 4, 2, on);
            gfx_text(g, FONT_UI_M, pen + 4, text_y(y, size), theme_dark.label_ink, cap_name(b));
        }
        pen += w + PIECE_GAP;
    }
    return pen > x ? pen - x - PIECE_GAP : 0;
}

int keys_draw(gfx *g, uint32_t buttons, int x, int y, int size, uint32_t on, uint32_t off)
{
    return keys(g, buttons, x, y, size, on, off);
}

int keys_measure(uint32_t buttons, int size)
{
    return keys(NULL, buttons, 0, 0, size, 0, 0);
}

void keys_draw_center(gfx *g, uint32_t buttons, int cx, int cy, int size, uint32_t on, uint32_t off)
{
    keys(g, buttons, cx - keys_measure(buttons, size) / 2, cy - size / 2, size, on, off);
}

/* ---- Hint bar --------------------------------------------------------------------- */

/* "hold" and a button, or a button: a layer is hinted by the button that opens it. */
static int hint(gfx *g, const ui_binding *b, const char *label, int x, int y)
{
    const theme *th = &theme_dark;
    int held = b->hold >= 0 || (b->key & KEY_LONG), pen = x;
    uint32_t show = b->hold >= 0 ? hold_mask(b) : b->show;
    if (held) {
        if (g) gfx_text(g, FONT_UI_M, pen, text_y(y, KEYS_S), th->ink, "hold");
        pen += font_measure(FONT_UI_M, "hold") + 5;
    }
    if (show) /* nothing: the words say it all */
        pen += keys(g, show, pen, y, KEYS_S, th->ink, DIM) + 5;
    if (g) gfx_text(g, FONT_UI_M, pen, text_y(y, KEYS_S), th->ink, label);
    return pen + font_measure(FONT_UI_M, label) - x;
}

/* Two uses of one button share its picture: "L1 band hold mute". */
static int same_button(const ui_binding *a, const ui_binding *b)
{
    return a && KEY_BUTTON(a->key) != KEY_BUTTON(b->key) && b->hold == KEY_BUTTON(a->key) &&
           (a->key & KEY_TAP);
}

void hint_bar_draw(gfx *g, int w, int h, int ctx, int playing, int band)
{
    const int gap = 9, y = h - HINT_BAR_H + 1;
    const ui_binding *b;
    int n = 99;
    gfx_rect(g, 0, h - HINT_BAR_H, w, HINT_BAR_H, SC_ALPHA(0x08090C, 224));
    for (int pass = 0, x = 0; pass < 2; ++pass) { /* the first only measures */
        const ui_binding *was = NULL;
        int width = 0, i = 1;
        for (; i <= n && (b = binding_hint(ctx, i)) != NULL; ++i) {
            const char *label = binding_label(b, playing, band);
            const int joined = same_button(was, b), pad = !was ? 0 : joined ? 7 : gap;
            const int one = joined ? font_measure(FONT_UI_M, "hold") + 5 + font_measure(FONT_UI_M, label)
                                   : hint(NULL, b, label, 0, 0);
            if (!pass && width + pad + one > w - 8)
                break;
            if (pass && joined) {
                const int ty = text_y(y, KEYS_S);
                const int hold = gfx_text(g, FONT_UI_M, x + width + pad, ty, theme_dark.sec, "hold");
                gfx_text(g, FONT_UI_M, x + width + pad + hold + 5, ty, theme_dark.ink, label);
            } else if (pass) {
                hint(g, b, label, x + width + pad, y);
            }
            width += pad + one;
            was = b;
        }
        n = i - 1;
        x = (w - width) / 2;
    }
}

void hint_layer_draw(gfx *g, int w, int h, int ctx, int with, int playing, int band)
{
    const int gap = 20, y = h - HINT_BAR_H + 1;
    const ui_binding *b;
    for (int pass = 0, x = 0; pass < 2; ++pass) {
        int width = 0;
        for (int i = 0; (b = binding_layer(ctx, with, i)) != NULL; ++i) {
            const char *label = binding_label(b, playing, band);
            const int one = keys_measure(b->show, KEYS_S) + 5 + font_measure(FONT_UI_M, label);
            if (pass) {
                keys_draw(g, b->show, x, y, KEYS_S, theme_dark.ink, DIM);
                gfx_text(g, FONT_UI_M, x + keys_measure(b->show, KEYS_S) + 5, text_y(y, KEYS_S),
                         theme_dark.ink, label);
                x += one + gap;
            }
            width += one + (i ? gap : 0);
        }
        if (!pass) {
            gfx_rect(g, 0, h - HINT_BAR_H, w, HINT_BAR_H, SC_ALPHA(0x08090C, 224));
            x = (w - width) / 2;
        }
    }
}

void note_draw(gfx *g, int cx, int y, const char *text)
{
    int w = font_measure(FONT_UI_M, text) + 24;
    gfx_rect(g, cx - w / 2, y, w, 24, SC_ALPHA(0x08090C, 224));
    gfx_rect(g, cx - w / 2, y + 22, w, 2, theme_dark.focus);
    gfx_text_center(g, FONT_UI_M, cx, text_y(y, 22), theme_dark.ink, text);
}

void melody_strip_draw(gfx *g, int cx, int y, const char names[][4], unsigned held, uint32_t colour,
                       const char *sound, int hidden, int octave, const char *chord)
{
    enum { SLOT = 66, SPLIT = 28 };
    const theme *th = &theme_dark;
    const int w = 8 * SLOT + SPLIT + 20, x = cx - w / 2;
    char line[64];
    gfx_rect(g, x, y, w, MELODY_STRIP_H, SC_ALPHA(0x08090C, 232));
    gfx_rect(g, x, y, w, 2, th->focus);
    snprintf(line, sizeof line, "MELODY  %s", sound);
    gfx_text(g, FONT_UI_M, x + 10, y + 5, th->focus, line);
    const char *side = octave > 0 ? "OCTAVE UP" : octave < 0 ? "OCTAVE DOWN" : hidden ? "NO LEAD SITS" : "";
    const int from = x + 10 + 4 * SLOT + SPLIT, room = x + w - 24 - from - font_measure(FONT_UI_M, side);
    snprintf(line, sizeof line, "NOTES OF %s", chord);
    gfx_text(g, FONT_UI_M, from, y + 5, th->ink, font_measure(FONT_UI_M, line) <= room ? line : chord);
    gfx_text_right(g, FONT_UI_M, x + w - 10, y + 5, th->focus, side);
    for (int i = 0; i < MELODY_SLOTS; ++i) {
        const int on = (int)((held >> i) & 1u), face = i >= MELODY_STEPS;
        const int sx = x + 10 + i * SLOT + (face ? SPLIT : 0), sy = y + 26;
        const uint32_t base = face ? colour : th->ink;
        gfx_rect(g, sx, sy, SLOT - 4, 60, on ? th->flash : SC_ALPHA(base, face ? 60 : 28));
        gfx_rect(g, sx, sy + 57, SLOT - 4, 3, base);
        const uint32_t ink = on ? th->label_ink : th->ink;
        gfx_text_center(g, FONT_UI_L, sx + SLOT / 2 - 2, sy - 3, ink, names[i]);
        keys_draw(g, BIT(melody_button(i)), sx + SLOT / 2 - 2 - 10, sy + 34, 20, on ? th->label_ink : th->focus,
                  on ? SC_ALPHA(0x08090C, 70) : th->sec);
    }
}

/* ---- Help page --------------------------------------------------------------------- */

#define KEY_COL 148 /* leaves the sentence as much again on a 640 screen (test_bindings) */
#define LINE    18

/* Words over as many lines as they need. Returns the lines; g NULL only counts. */
static int wrapped(gfx *g, int x, int y, int max_w, uint32_t c, const char *s)
{
    int lines = 0;
    while (*s) {
        const int n = font_line(FONT_UI_M, s, max_w);
        if (n <= 0)
            break;
        if (g) {
            char line[64];
            size_t m = (size_t)n < sizeof line - 1 ? (size_t)n : sizeof line - 1;
            memcpy(line, s, m);
            line[m] = '\0';
            gfx_text(g, FONT_UI_M, x, y + LINE * lines, c, line);
        }
        ++lines;
        s += n;
        while (*s == ' ')
            ++s;
    }
    return lines;
}

static void help_row(gfx *g, const ui_binding *b, const char *text, int x, int cy, int text_w)
{
    const theme *th = &theme_dark;
    const char *how = b->key & KEY_TAP ? "tap" : b->key & KEY_LONG ? "hold" : NULL;
    int y = cy - KEYS_L / 2, pen = x, ty = text_y(y, KEYS_L);
    if (how)
        pen += gfx_text(g, FONT_UI_M, pen, ty, th->sec, how) + 5;
    if (b->hold >= 0) {
        pen += keys(g, hold_mask(b), pen, y, KEYS_L, th->ink, DIM) + 4;
        pen += gfx_text(g, FONT_UI_M, pen, ty, th->sec, "+") + 4;
    }
    keys(g, b->show, pen, y, KEYS_L, th->ink, DIM);
    int lines = wrapped(NULL, 0, 0, text_w, 0, text);
    wrapped(g, x + KEY_COL, cy - (LINE * lines) / 2, text_w, th->ink, text);
}

void help_draw(gfx *g, int w, int h, int ctx)
{
    const theme *th = &theme_dark;
    const int top = 52, bottom = h - 28, col = (w - 48) / 2;
    int n = 0;
    while (binding_shown(ctx, n))
        ++n;
    int rows = (n + 1) / 2, pitch = rows ? (bottom - top) / rows : 0;
    if (pitch > 72)
        pitch = 72;

    gfx_rect(g, 0, 0, w, h, SC_ALPHA(0x08090C, 238));
    int x = 16 + gfx_text(g, FONT_UI_L, 16, 8, th->focus, "HELP") + 16;
    gfx_text(g, FONT_UI_M, x, 22, th->ink, binding_place(ctx));
    gfx_rect(g, 16, top - 4, w - 32, 2, th->focus);
    for (int i = 0; i < n; ++i) {
        const ui_binding *b = binding_shown(ctx, i);
        int cx = 16 + (i / rows) * (col + 16), y = top + (i % rows) * pitch;
        if (i % rows)
            gfx_rect(g, cx, y, col, 1, th->rule);
        help_row(g, b, b->help ? b->help : b->label, cx, y + pitch / 2, col - KEY_COL);
    }
    gfx_text_center(g, FONT_UI_M, w / 2, h - 21, th->focus, "press any button to go back");
}
