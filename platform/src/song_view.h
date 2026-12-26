/* Drawing the song sheets (song_sheet.h) over whatever is behind them. */
#ifndef SC_SONG_VIEW_H
#define SC_SONG_VIEW_H

#include "chord_list.h"
#include "gfx.h"
#include "song_session.h"
#include "song_sheet.h"

typedef struct song_view {
    int    w, h;
    double now;
    int    motion;           /* motion_level */
    const song_session *songs;
    const char *folder;      /* where the songs are */
    const chord_line *lines; /* SHEET_CHORDS */
    int    line_count;
    int    style;            /* the band's, for the heading of its progressions */
    chord_key key;           /* the chords are named in it */
    int    source;           /* the progression the song has (chord_edit.h) */
} song_view;

/* Lines a list has on a screen this high. */
int  song_sheet_rows(int kind, int h);
void song_sheet_draw(gfx *g, const song_sheet *s, const song_view *v);
/* A text that ends where the room does. Returns its width. */
int  text_cut(gfx *g, int face, int x, int y, int max_w, uint32_t c, const char *s);

#endif /* SC_SONG_VIEW_H */
