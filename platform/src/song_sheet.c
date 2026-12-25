/* The song sheets' state. See song_sheet.h. No SDL. */
#include "song_sheet.h"

#include <string.h>

void sheet_open(song_sheet *s, int kind, double now)
{
    s->kind = kind;
    s->t_open = now;
}

void sheet_back(song_sheet *s)
{
    s->kind = s->kind == SHEET_DELETE ? SHEET_SONGS : SHEET_NONE;
}

void sheet_move(int *at, int button, int count, int rows)
{
    int a = *at;
    if (count <= 0) {
        *at = 0;
        return;
    }
    switch (button) {
    case BTN_UP:    a = a > 0 ? a - 1 : count - 1; break;
    case BTN_DOWN:  a = a + 1 < count ? a + 1 : 0; break;
    case BTN_LEFT:  a -= rows; break;
    case BTN_RIGHT: a += rows; break;
    default: break;
    }
    *at = a < 0 ? 0 : a >= count ? count - 1 : a;
}

int sheet_top(int at, int count, int rows)
{
    const int top = at - rows / 2, last = count - rows;
    return top > last ? (last > 0 ? last : 0) : top < 0 ? 0 : top;
}

/* ---- The name ---------------------------------------------------------------------- */

static const char letters[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-";
#define LETTERS ((int)sizeof letters - 1)

static char small(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
static char large(char c) { return c >= 'a' && c <= 'z' ? (char)(c - 32) : c; }

void sheet_name_begin(song_sheet *s, const char *name, double now)
{
    size_t n = 0;
    for (; *name && n < SHEET_NAME_MAX; ++name)
        if (*name >= ' ' && *name <= '~')
            s->text[n++] = *name;
    s->text[n] = '\0';
    s->pen = 0;
    sheet_open(s, SHEET_NAME, now);
}

void sheet_name_key(song_sheet *s, int button)
{
    const int n = (int)strlen(s->text);
    int at = 0;
    switch (button) {
    case BTN_LEFT:
        s->pen -= s->pen > 0;
        return;
    case BTN_RIGHT:
        s->pen += s->pen < n && s->pen < SHEET_NAME_MAX - 1;
        return;
    case BTN_WEST: /* the letter here, or behind the last one that one */
        if (s->pen == n && n > 0)
            --s->pen;
        if (s->pen < n)
            memmove(s->text + s->pen, s->text + s->pen + 1, (size_t)(n - s->pen));
        return;
    case BTN_UP:
    case BTN_DOWN:
        break;
    default:
        return;
    }
    const char was = s->pen < n ? s->text[s->pen] : ' ';
    for (int i = 0; i < LETTERS && s->pen < n; ++i)
        if (letters[i] == large(was))
            at = i;
    const char c = letters[(at + (button == BTN_UP ? 1 : LETTERS - 1)) % LETTERS];
    const int start = s->pen == 0 || s->text[s->pen - 1] == ' ';
    const int letter = large(was) >= 'A' && large(was) <= 'Z'; /* one that is changed stays as large as it was */
    s->text[s->pen] = (letter ? large(was) == was : start) ? c : small(c);
    if (s->pen == n)
        s->text[n + 1] = '\0';
}

void sheet_name_end(const song_sheet *s, char out[SHEET_NAME_MAX + 1])
{
    const char *from = s->text;
    while (*from == ' ')
        ++from;
    size_t n = strlen(from);
    while (n > 0 && from[n - 1] == ' ')
        --n;
    memcpy(out, from, n);
    out[n] = '\0';
}
