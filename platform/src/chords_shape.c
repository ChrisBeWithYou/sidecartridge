/* The Chords screen's places. See chords_shape.h. No SDL. */
#include "chords_shape.h"
#include "bindings.h"
#include "font.h"

#define CELL 16
#define TAB_W 52
#define TAB_H 18
#define KEY_X 20
#define KEY_GAP 12
#define KEY_WORD 6

void chords_places_make(chords_places *p, int w, int h)
{
    const int rows = (h - HINT_BAR_H) / CELL, tall = rows >= 40;
    p->w = w;
    p->h = h;
    p->head_h = (tall ? 3 : 2) * CELL;
    p->slot_y = p->head_h;
    p->slot_h = (tall ? 7 : 5) * CELL;
    p->slot_w = (w - CELL) / CHORD_ROW;
    p->slot_x = (w - CHORD_ROW * p->slot_w) / 2;
    p->big_y = p->slot_y + 2 * p->slot_h;
    p->big_h = (tall ? 6 : 5) * CELL;
    p->label_y = p->big_y + p->big_h;
    p->tile_y = p->label_y + CELL + 2;
    p->tile_h = (tall ? 5 : 3) * CELL;
    p->line_y = h - HINT_BAR_H - 24;
}

int chords_volume_y(const chords_places *p, int h)
{
    const font_face *f = &font_faces[FONT_XL];
    return p->big_y + p->big_h / 2 - CHORDS_NAME_UP + f->baseline - f->cap + CHORDS_NAME_CUT - h;
}

int chords_page(int cursor) { return cursor / CHORD_PAGE; }

int chords_slot_box(const chords_places *p, int count, int cursor, int slot, chords_box *out)
{
    const int page = chords_page(cursor), at = slot - page * CHORD_PAGE;
    if (slot < 0 || slot >= CHORD_SLOTS || at < 0 || at >= CHORD_PAGE)
        return 0;
    if (at >= CHORD_ROW && count < page * CHORD_PAGE + CHORD_ROW)
        return 0;
    out->x = p->slot_x + at % CHORD_ROW * p->slot_w + 2;
    out->y = p->slot_y + at / CHORD_ROW * p->slot_h + 2;
    out->w = p->slot_w - 4;
    out->h = p->slot_h - 4;
    return 1;
}

int chords_tab_box(const chords_places *p, int count, int page, chords_box *out)
{
    if (count <= CHORD_PAGE || page < 0 || page >= CHORD_SLOTS / CHORD_PAGE)
        return 0;
    out->w = TAB_W;
    out->h = TAB_H;
    out->x = p->w - 16 - TAB_W - (CHORD_SLOTS / CHORD_PAGE - 1 - page) * (TAB_W + 4);
    out->y = p->big_y + p->big_h / 2 - 18 - TAB_H - 1;
    return 1;
}

const char *chords_tab_text(int page) { return page ? "17-32" : "1-16"; }

void chords_key_field(const chords_places *p, int column, int *word_x, chords_box *value)
{
    /* the last one has what is left; the longest mode is set smaller at 640, a wider screen has room for it */
    const int width[CHORD_KEY_COLS] = { 56, 132 + p->w - 640, 59, 0 };
    int x = KEY_X;
    for (int c = 0;; ++c) {
        *word_x = x;
        x += font_measure(FONT_UI_M, chord_column_name(-1, c)) + KEY_WORD;
        if (c == column || c == CHORD_KEY_COLS - 1) {
            value->x = x;
            value->y = p->head_h + 2;
            value->w = c == CHORD_KEY_COLS - 1 ? p->w - 12 - x : width[c];
            value->h = 34;
            return;
        }
        x += width[c] + KEY_GAP;
    }
}

int chords_face(const char *text, int w)
{
    return font_measure(FONT_UI_L, text) <= w ? FONT_UI_L : font_measure(FONT_UI_M, text) <= w ? FONT_UI_M : FONT_UI_S;
}

int chords_cell_w(const chords_places *p, int *x0)
{
    *x0 = 8 + 132;
    return (p->w - 16 - 132) / COL_COUNT;
}
