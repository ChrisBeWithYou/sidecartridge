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

/* Where the letter at a place begins, at most the end. */
static size_t start_of(const char *t, int place)
{
    size_t at = 0;
    for (; t[at] && place > 0; --place)
        do
            ++at;
        while (((unsigned char)t[at] & 0xC0) == 0x80);
    return at;
}

int sheet_name_letter(const song_sheet *s, int place, char out[5])
{
    const size_t at = start_of(s->text, place);
    size_t n = start_of(s->text + at, 1);
    n = n > 4 ? 4 : n;
    memcpy(out, s->text + at, n);
    out[n] = '\0';
    return (int)n;
}

void sheet_name_begin(song_sheet *s, const char *name, double now)
{
    size_t n = strlen(name);
    if (n >= sizeof s->text) /* never half a character */
        for (n = sizeof s->text - 1; n > 0 && ((unsigned char)name[n] & 0xC0) == 0x80;)
            --n;
    memcpy(s->text, name, n);
    s->text[n] = '\0';
    s->pen = 0;
    sheet_open(s, SHEET_NAME, now);
}

void sheet_name_key(song_sheet *s, int button)
{
    size_t here = start_of(s->text, s->pen), len = start_of(s->text + here, 1);
    const size_t all = strlen(s->text);
    int at = 0;
    switch (button) {
    case BTN_LEFT:
        s->pen -= s->pen > 0;
        return;
    case BTN_RIGHT:
        s->pen += len > 0 && s->pen < SHEET_NAME_MAX - 1;
        return;
    case BTN_WEST: /* the letter here, or behind the last one that one */
        if (!len && s->pen > 0) {
            here = start_of(s->text, --s->pen);
            len = start_of(s->text + here, 1);
        }
        memmove(s->text + here, s->text + here + len, all - here - len + 1);
        return;
    case BTN_UP:
    case BTN_DOWN:
        break;
    default:
        return;
    }
    if (!len && all + 1 >= sizeof s->text) /* no room: letters may be several bytes */
        return;
    const char was = len == 1 ? s->text[here] : ' ';
    for (int i = 0; i < LETTERS && len == 1; ++i)
        if (letters[i] == large(was))
            at = i;
    const char c = letters[(at + (button == BTN_UP ? 1 : LETTERS - 1)) % LETTERS];
    const int start = here == 0 || s->text[here - 1] == ' ';
    const int letter = large(was) >= 'A' && large(was) <= 'Z'; /* one that is changed stays as large as it was */
    memmove(s->text + here + 1, s->text + here + len, all - here - len + 1);
    s->text[here] = (letter ? large(was) == was : start) ? c : small(c);
}

void sheet_name_end(const song_sheet *s, char out[SONG_NAME_MAX])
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
