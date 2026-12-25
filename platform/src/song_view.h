/* Drawing the song sheets (song_sheet.h) over whatever is behind them. */
#ifndef SC_SONG_VIEW_H
#define SC_SONG_VIEW_H

#include "chord_edit.h"
#include "gfx.h"
#include "song_session.h"
#include "song_sheet.h"

typedef struct song_view {
    int    w, h;
    double now;
    int    motion;           /* motion_level */
    const song_session *songs;
    chord_key key;           /* the progressions are named in it */
    int    source;           /* the one the song has (chord_edit.h) */
} song_view;

/* Lines a list has on a screen this high. */
int  song_sheet_rows(int kind, int h);
void song_sheet_draw(gfx *g, const song_sheet *s, const song_view *v);
/* A text that ends where the room does. Returns its width. */
int  text_cut(gfx *g, int face, int x, int y, int max_w, uint32_t c, const char *s);
/* The built-in progressions as lines of a list, "empty" first. */
int  source_lines(void);
int  source_of_line(int line);
int  line_of_source(int source);

#endif /* SC_SONG_VIEW_H */
