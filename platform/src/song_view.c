/* The song sheets. See song_view.h. */
#include "song_view.h"
#include "keys.h"
#include "motion.h"
#include "stage_model.h"
#include "theme.h"

#include <stdio.h>
#include <string.h>

#define EDGE   16
#define TOP    8
#define HEAD   48
#define BAR    24
#define PAD    14
#define DARK   0x08090C
#define TALL_LINE 36 /* of the large face */
#define LOW_LINE  28

static int line_h(int kind) { return kind == SHEET_CHORDS ? LOW_LINE : TALL_LINE; }

int song_sheet_rows(int kind, int h)
{
    return (h - TOP - HEAD - BAR - 6) / line_h(kind);
}

int source_lines(void) { return sc_progression_count() - CHORD_SOURCE_EMPTY; }
int source_of_line(int line) { return line + CHORD_SOURCE_EMPTY; }
int line_of_source(int source) { return source - CHORD_SOURCE_EMPTY; }

int text_cut(gfx *g, int face, int x, int y, int max_w, uint32_t c, const char *s)
{
    char part[96];
    if (font_measure(face, s) <= max_w)
        return gfx_text(g, face, x, y, c, s);
    const int dots = font_measure(face, "...");
    int n = font_fit(face, s, max_w - dots);
    if (n < 0 || n > (int)sizeof part - 4)
        n = n < 0 ? 0 : (int)sizeof part - 4;
    memcpy(part, s, (size_t)n);
    memcpy(part + n, "...", 4);
    return gfx_text(g, face, x, y, c, part);
}

/* ---- The lists --------------------------------------------------------------------- */

static void song_line(gfx *g, const song_view *v, const song_info *i, int x, int y, int w, uint32_t ink, uint32_t low)
{
    char line[64], key[SC_SYMBOL_MAX];
    const int here = !strcmp(i->file, v->songs->file);
    if (i->bad) {
        snprintf(line, sizeof line, "cannot be read");
    } else {
        chord_key_name((chord_key){ i->root, i->mode }, key);
        snprintf(line, sizeof line, "%s %s  %d BPM  %d %s", key, chord_mode_name(i->mode), i->tempo, i->chords,
                 i->chords == 1 ? "chord" : "chords");
    }
    const int side = font_measure(FONT_UI_M, line);
    if (here) /* the one that is open */
        gfx_rect(g, x + 4, y + TALL_LINE / 2 - 5, 9, 9, ink);
    text_cut(g, FONT_UI_L, x + 20, y - 1, w - 20 - PAD - 16 - side, i->bad ? low : ink, i->name);
    gfx_text_right(g, FONT_UI_M, x + w - PAD, y + 9, low, line);
}

/* The chords of every progression in this key, worked out once. */
static const char *source_text(chord_key key, int line)
{
    enum { MOST = 96 };
    static char text[MOST][96];
    static chord_key made;
    static int have;
    if (!have || made.root != key.root || made.mode != key.mode) {
        for (int i = 0; i < source_lines() && i < MOST; ++i)
            chord_source_text(key, source_of_line(i), text[i], sizeof text[i]);
        made = key;
        have = 1;
    }
    return line < MOST ? text[line] : "";
}

static void chords_line(gfx *g, const song_view *v, int line, int x, int y, int w, uint32_t ink, uint32_t low)
{
    const int source = source_of_line(line), side = x + 20 + 236;
    char name[48];
    snprintf(name, sizeof name, "%s", chord_source_name(source));
    for (char *c = name; *c; ++c)
        if (*c == '_')
            *c = ' ';
    if (source == v->source)
        gfx_rect(g, x + 4, y + LOW_LINE / 2 - 5, 9, 9, ink);
    text_cut(g, FONT_UI_M, x + 20, y + 5, 228, ink, name);
    text_cut(g, FONT_UI_M, side, y + 5, x + w - PAD - side, low,
             source == CHORD_SOURCE_EMPTY ? "nothing: write your own" : source_text(v->key, line));
}

static void list(gfx *g, const song_sheet *s, const song_view *v, int kind, int y)
{
    const theme *th = &theme_dark;
    const int songs = kind == SHEET_SONGS, count = songs ? v->songs->count : source_lines();
    const int at = songs ? s->song : s->chords, rows = song_sheet_rows(kind, v->h), top = sheet_top(at, count, rows);
    const int x = EDGE + 6, w = v->w - 2 * EDGE - 12, lh = line_h(kind);
    char line[32];
    gfx_text(g, FONT_UI_L, EDGE + PAD, y + 5, th->focus, songs ? "SAVED SONGS" : "PROGRESSIONS");
    if (count > 0) {
        snprintf(line, sizeof line, "%d OF %d", at + 1, count);
        gfx_text_right(g, FONT_UI_M, v->w - EDGE - PAD, y + 15, th->ink, line);
    }
    y += HEAD;
    for (int i = top; i < count && i < top + rows; ++i, y += lh) {
        const int on = i == at;
        if (on)
            gfx_rect(g, x, y, w, lh, th->focus);
        if (songs)
            song_line(g, v, &v->songs->list[i], x, y, w, on ? th->label_ink : th->ink, on ? th->label_ink : th->sec);
        else
            chords_line(g, v, i, x, y, w, on ? th->label_ink : th->ink, on ? th->label_ink : th->sec);
    }
    if (count == 0)
        gfx_text(g, FONT_UI_M, EDGE + PAD, y + 8, th->ink,
                 !v->songs->on ? "Songs are off." : v->songs->listed ? "None yet. A song saves itself once you change it."
                                                                     : "Reading the card...");
}

/* ---- The question and the name ---------------------------------------------------------- */

static int answer(gfx *g, int button, const char *word, int x, int y)
{
    x += keys_draw(g, 1u << button, x, y, 28, theme_dark.focus, theme_dark.sec) + 8;
    return x + gfx_text(g, FONT_UI_L, x, y - 5, theme_dark.ink, word);
}

static void question(gfx *g, const song_sheet *s, const song_view *v)
{
    const theme *th = &theme_dark;
    const int w = 480, h = 176, x = (v->w - w) / 2, y = (v->h - h) / 2;
    gfx_rect(g, x, y, w, h, SC_RGB(DARK));
    gfx_rect_outline(g, x, y, w, h, 3, th->focus);
    gfx_text(g, FONT_UI_M, x + 24, y + 18, th->focus, "DELETE THIS SONG?");
    if (s->song < v->songs->count)
        text_cut(g, FONT_UI_L, x + 24, y + 42, w - 48, th->ink, v->songs->list[s->song].name);
    const int next = answer(g, BTN_SOUTH, "DELETE", x + 24, y + 96);
    answer(g, BTN_EAST, "KEEP IT", next + 40, y + 96);
    gfx_text(g, FONT_UI_M, x + 24, y + 140, th->sec, "Afterwards the list has a button to get it back.");
}

static void name(gfx *g, const song_sheet *s, const song_view *v, int y)
{
    enum { CELL = 24 };
    const theme *th = &theme_dark;
    const int x = (v->w - SHEET_NAME_MAX * CELL) / 2, n = (int)strlen(s->text), row = y + (v->h - y) / 2 - 40;
    gfx_text(g, FONT_UI_L, EDGE + PAD, y + 5, th->focus, "NAME");
    for (int i = 0; i < SHEET_NAME_MAX; ++i) {
        const int on = i == s->pen, cx = x + i * CELL + CELL / 2;
        const char c[2] = { i < n ? s->text[i] : '\0', '\0' };
        if (on)
            gfx_rect(g, cx - CELL / 2, row, CELL, 42, th->focus);
        gfx_rect(g, cx - CELL / 2 + 2, row + 42, CELL - 4, 2, i < n ? th->ink : th->sec);
        gfx_text_center(g, FONT_UI_L, cx, row + 1, on ? th->label_ink : th->ink, c);
        for (int k = 0; on && k < 5; ++k) { /* up and down */
            gfx_rect(g, cx - 1 - k, row - 16 + 2 * k, 2 + 2 * k, 2, th->focus);
            gfx_rect(g, cx - 5 + k, row + 50 + 2 * k, 10 - 2 * k, 2, th->focus);
        }
    }
    gfx_text_center(g, FONT_UI_M, v->w / 2, row + 84, th->sec, "Up and Down change the letter. The file keeps its own name.");
}

void song_sheet_draw(gfx *g, const song_sheet *s, const song_view *v)
{
    int y = TOP;
    if (s->kind == SHEET_NONE)
        return;
    if (v->motion != MOTION_OFF)
        y += (int)(24.0 * (1.0 - ease_out(motion_progress(v->now, s->t_open, T_M))));
    gfx_rect(g, 0, 0, v->w, v->h, SC_ALPHA(DARK, 200));
    gfx_rect(g, EDGE, y, v->w - 2 * EDGE, v->h - TOP - BAR, SC_ALPHA(DARK, 244));
    gfx_rect_outline(g, EDGE, y, v->w - 2 * EDGE, v->h - TOP - BAR, 3, theme_dark.focus);
    if (s->kind == SHEET_NAME)
        name(g, s, v, y);
    else
        list(g, s, v, s->kind == SHEET_CHORDS ? SHEET_CHORDS : SHEET_SONGS, y);
    if (s->kind == SHEET_DELETE)
        question(g, s, v);
}
