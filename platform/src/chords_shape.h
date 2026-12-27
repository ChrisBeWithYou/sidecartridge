/* Where things are on the Chords screen: the page of slots, its tabs, the fields of the key line. No
 * SDL, unit tested; the drawing is chords_view.c. */
#ifndef SC_CHORDS_SHAPE_H
#define SC_CHORDS_SHAPE_H

#include "chord_edit.h"

typedef struct chords_places {
    int w, h;
    int head_h, slot_y, slot_w, slot_h, slot_x, big_y, big_h, label_y, tile_y, tile_h, line_y;
} chords_places;

typedef struct chords_box { int x, y, w, h; } chords_box;

void chords_places_make(chords_places *p, int w, int h);

/* Two pages of sixteen. The page is the cursor's: the one that plays never turns it. */
int  chords_page(int cursor);
/* A slot's place, or 0: it is on the other page, or in a second row that has no use yet. */
int  chords_slot_box(const chords_places *p, int count, int cursor, int slot, chords_box *out);
/* The tab of a page, above the number of the slot; 0 while one page is enough. */
int  chords_tab_box(const chords_places *p, int count, int page, chords_box *out);
const char *chords_tab_text(int page);

/* The top of a volume meter h high at the left edge: between the words of the first slot and the big name of
 * the chord, over the second row of slots. It is a little too high for that and takes the rest from the top
 * of the name, CHORDS_NAME_CUT pixels. */
#define CHORDS_NAME_CUT 8
#define CHORDS_NAME_UP  33 /* the line of the big name begins so far over the middle of its room */
int  chords_volume_y(const chords_places *p, int h);

/* A field of the detail view's key line: where its word starts, and the box of its value. */
void chords_key_field(const chords_places *p, int column, int *word_x, chords_box *value);
/* The largest face a text fits in, FONT_UI_L, _M or _S; the small one when none does. */
int  chords_face(const char *text, int w);
/* The width of a column of the detail view, and where the first one starts. */
int  chords_cell_w(const chords_places *p, int *x0);

#endif /* SC_CHORDS_SHAPE_H */
