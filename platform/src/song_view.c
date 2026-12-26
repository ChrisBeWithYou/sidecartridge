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
#define FOOT      22 /* where the songs are, below their list */

static int line_h(int kind) { return kind == SHEET_CHORDS ? LOW_LINE : TALL_LINE; }

int song_sheet_rows(int kind, int h)
{
    return (h - TOP - HEAD - BAR - 6 - (kind == SHEET_CHORDS ? 0 : FOOT)) / line_h(kind);
}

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
    char line[80], key[SC_SYMBOL_MAX];
    const int here = !strcmp(i->file, v->songs->file);
    if (i->bad) {
        snprintf(line, sizeof line, "%s", i->why[0] ? i->why : "cannot be read");
    } else {
        chord_key_name((chord_key){ i->root, i->mode }, key);
        snprintf(line, sizeof line, "%s %s  %d BPM  %d %s", key, chord_mode_name(i->mode), i->tempo, i->chords,
                 i->chords == 1 ? "chord" : "chords");
    }
    const int side = font_measure(FONT_UI_M, line);
    if (here) /* the one that is open */
        gfx_rect(g, x + 4, y + TALL_LINE / 2 - 5, 9, 9, ink);
    if (i->bad && side > w * 3 / 5) { /* a long reason leaves the name its room; South says it as well */
        text_cut(g, FONT_UI_L, x + 20, y - 1, w * 2 / 5 - PAD - 36, low, i->name);
        text_cut(g, FONT_UI_M, x + w * 2 / 5 - PAD, y + 9, w * 3 / 5, low, line);
        return;
    }
    text_cut(g, FONT_UI_L, x + 20, y - 1, w - 20 - PAD - 16 - side, i->bad ? low : ink, i->name);
    gfx_text_right(g, FONT_UI_M, x + w - PAD, y + 9, low, line);
}

/* The chords of a built-in progression in this key, all worked out once. */
static const char *source_text(chord_key key, int source)
{
    enum { MOST = 96 };
    static char text[MOST][96];
    static chord_key made;
    static int have;
    const int at = source - CHORD_SOURCE_EMPTY;
    if (!have || made.root != key.root || made.mode != key.mode) {
        for (int i = 0; i < MOST && i + CHORD_SOURCE_EMPTY < sc_progression_count(); ++i)
            chord_source_text(key, i + CHORD_SOURCE_EMPTY, text[i], sizeof text[i]);
        made = key;
        have = 1;
    }
    return at < MOST ? text[at] : "";
}

/* Name, chords, and how long they last at the right. */
static void chords_line(gfx *g, const song_view *v, const chord_line *l, int x, int y, int w, uint32_t ink, uint32_t low)
{
    enum { NAME_W = 216 };
    const int side = x + 20 + NAME_W + 8, end = x + w - PAD;
    const char *name, *chords;
    char own[96], bars[32];
    if (l->song >= 0) {
        const song_info *i = &v->songs->list[l->song];
        chord_symbols((chord_key){ v->key.root, i->mode }, i->chord, i->chords, own, sizeof own);
        bars_text(i->sixteenths, bars, sizeof bars);
        name = i->name;
        chords = own;
    } else {
        name = chord_source_title(l->source);
        chords = source_text(v->key, l->source);
        bars_text(chord_source_16ths(l->source), bars, sizeof bars);
        if (l->source == v->source)
            gfx_rect(g, x + 4, y + LOW_LINE / 2 - 5, 9, 9, ink);
    }
    text_cut(g, FONT_UI_M, x + 20, y + 5, NAME_W, ink, name);
    if (l->group == GROUP_EMPTY) {
        gfx_text(g, FONT_UI_M, side, y + 5, low, "nothing: write your own");
        return;
    }
    text_cut(g, FONT_UI_M, side, y + 5, end - (font_measure(FONT_UI_M, bars) > 56 ? font_measure(FONT_UI_M, bars) : 56) - 16 - side, low, chords);
    gfx_text_right(g, FONT_UI_M, end, y + 5, ink, bars);
}

static void heading_of(gfx *g, int face, const char *what, int at, int count, int right, int y)
{
    char line[32];
    gfx_text(g, face, EDGE + PAD, y + 5, theme_dark.focus, what);
    if (count <= 0)
        return;
    snprintf(line, sizeof line, "%d OF %d", at + 1, count);
    gfx_text_right(g, FONT_UI_M, right, y + 15, theme_dark.ink, line);
}

static void chords_list(gfx *g, const song_sheet *s, const song_view *v, int y)
{
    const theme *th = &theme_dark;
    const int count = v->line_count, rows = song_sheet_rows(SHEET_CHORDS, v->h), x = EDGE + 6, w = v->w - 2 * EDGE - 12;
    const int top = sheet_top(chord_lines_row(v->lines, count, s->chords), chord_lines_row(v->lines, count, count), rows);
    heading_of(g, FONT_UI_L, "CHORDS", s->chords, count, v->w - EDGE - PAD, y);
    y += HEAD;
    for (int i = 0; i < count; ++i) {
        const chord_line *l = &v->lines[i];
        const int row = chord_lines_row(v->lines, count, i) - top, on = i == s->chords;
        if (l->group != GROUP_EMPTY && l->group != l[-1].group && row > 0 && row <= rows) {
            const int hy = y + (row - 1) * LOW_LINE;
            const int end = EDGE + PAD + gfx_text(g, FONT_UI_S, EDGE + PAD, hy + 10, th->focus, chord_group_name(l->group));
            gfx_rect(g, end + 8, hy + 17, v->w - EDGE - PAD - end - 8, 1, th->sec);
        }
        if (row < 0 || row >= rows)
            continue;
        if (on)
            gfx_rect(g, x, y + row * LOW_LINE, w, LOW_LINE, th->focus);
        chords_line(g, v, l, x, y + row * LOW_LINE, w, on ? th->label_ink : th->ink, on ? th->label_ink : th->sec);
    }
}

/* The end of a path says more than its beginning. */
static void folder_line(gfx *g, const song_view *v, int y)
{
    const int x = EDGE + PAD, room = v->w - 2 * (EDGE + PAD);
    const char *p = v->folder ? v->folder : "";
    char line[160];
    snprintf(line, sizeof line, "%s", p);
    for (; font_measure(FONT_UI_S, line) > room && *p; ++p) {
        while ((p[1] & 0xC0) == 0x80)
            ++p; /* never half a character */
        snprintf(line, sizeof line, "...%s", p + 1);
    }
    gfx_text(g, FONT_UI_S, x, y, theme_dark.sec, line);
}

static void songs_list(gfx *g, const song_sheet *s, const song_view *v, int y)
{
    const theme *th = &theme_dark;
    const int count = v->songs->count, rows = song_sheet_rows(SHEET_SONGS, v->h), top = sheet_top(s->song, count, rows);
    const int x = EDGE + 6, w = v->w - 2 * EDGE - 12;
    heading_of(g, FONT_UI_L, "SAVED SONGS", s->song, count, v->w - EDGE - PAD, y);
    if (v->songs->on)
        folder_line(g, v, y + v->h - TOP - BAR - FOOT);
    y += HEAD;
    for (int i = top; i < count && i < top + rows; ++i, y += TALL_LINE) {
        const int on = i == s->song;
        if (on)
            gfx_rect(g, x, y, w, TALL_LINE, th->focus);
        song_line(g, v, &v->songs->list[i], x, y, w, on ? th->label_ink : th->ink, on ? th->label_ink : th->sec);
    }
    if (count == 0)
        gfx_text(g, FONT_UI_M, EDGE + PAD, y + 8, th->ink,
                 !v->songs->on ? "Songs are off." : v->songs->listed ? "None yet. SAVE on the SONG row keeps what you play."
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
    const int x = (v->w - SHEET_NAME_MAX * CELL) / 2, row = y + (v->h - y) / 2 - 40;
    gfx_text(g, FONT_UI_L, EDGE + PAD, y + 5, th->focus, "NAME");
    for (int i = 0; i < SHEET_NAME_MAX; ++i) {
        const int on = i == s->pen, cx = x + i * CELL + CELL / 2;
        char c[5];
        const int n = sheet_name_letter(s, i, c);
        if (n > 1) /* the font has no picture of it; it stays in the name */
            strcpy(c, "?");
        if (on)
            gfx_rect(g, cx - CELL / 2, row, CELL, 42, th->focus);
        gfx_rect(g, cx - CELL / 2 + 2, row + 42, CELL - 4, 2, n ? th->ink : th->sec);
        gfx_text_center(g, FONT_UI_L, cx, row + 1, on ? th->label_ink : th->ink, c);
        for (int k = 0; on && k < 5; ++k) { /* up and down */
            gfx_rect(g, cx - 1 - k, row - 16 + 2 * k, 2 + 2 * k, 2, th->focus);
            gfx_rect(g, cx - 5 + k, row + 50 + 2 * k, 10 - 2 * k, 2, th->focus);
        }
    }
    char more[5];
    if (sheet_name_letter(s, SHEET_NAME_MAX, more)) /* it goes on */
        gfx_text(g, FONT_UI_S, x + SHEET_NAME_MAX * CELL + 2, row + 26, th->sec, "...");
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
    else if (s->kind == SHEET_CHORDS)
        chords_list(g, s, v, y);
    else
        songs_list(g, s, v, y);
    if (s->kind == SHEET_DELETE)
        question(g, s, v);
}
