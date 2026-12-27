/* The volume of the sound output. See volume.h. No SDL. */
#include "volume.h"

#include "font.h" /* the names of the faces only */

#include <stdio.h>
#include <string.h>

#define MOST 999 /* percent; nobody means more */

/* ---- The sound server's words ------------------------------------------------------ */

static int digit(char c) { return c >= '0' && c <= '9'; }

/* The whole number in front of a percent sign, or -1. What is behind a decimal point or comma is cut off:
 * 99.9 is not the maximum. */
static int number_before(const char *from, const char *sign)
{
    const char *p = sign;
    while (p > from) {
        if (p[-1] == ' ')
            --p;
        else if (p - from >= 2 && (unsigned char)p[-2] == 0xC2 && (unsigned char)p[-1] == 0xA0)
            p -= 2; /* a space that does not break, as some languages have it */
        else
            break;
    }
    const char *end = p;
    while (p > from && digit(p[-1]))
        --p;
    if (p == end)
        return -1;
    if (p - from >= 2 && (p[-1] == ',' || p[-1] == '.') && digit(p[-2])) {
        --p;
        while (p > from && digit(p[-1]))
            --p;
    }
    int n = 0;
    for (; digit(*p); ++p)
        n = n * 10 + (*p - '0') > MOST ? MOST : n * 10 + (*p - '0');
    return n;
}

int volume_read(const char *answer, volume_level *out)
{
    memset(out, 0, sizeof *out);
    const char *body = answer ? strchr(answer, '\n') : NULL; /* the name is no number */
    if (!body)
        return 0;
    const char *after = body;
    for (const char *s = strchr(body, '%'); s; s = strchr(s + 1, '%')) {
        const int n = number_before(body, s);
        if (n < 0)
            continue;
        if (!out->known || n < out->low)
            out->low = n;
        if (!out->known || n > out->high)
            out->high = n;
        out->known = 1;
        after = s;
    }
    if (!out->known)
        return 0;
    for (const char *line = strchr(after, '\n'); line; line = strchr(line, '\n')) {
        ++line;
        const char *colon = strchr(line, ':'), *end = strchr(line, '\n');
        if (!colon || (end && colon > end))
            continue;
        ++colon;
        while (*colon == ' ')
            ++colon;
        out->muted = !strncmp(colon, "yes", 3);
    }
    return 1;
}

int volume_news(const char *line)
{
    return strstr(line, " on sink #") != NULL || strstr(line, " on server") != NULL;
}

/* ---- The readout -------------------------------------------------------------------- */

void volume_init(volume_readout *r)
{
    memset(r, 0, sizeof *r);
    r->t_change = -1e9;
}

int volume_heard(volume_readout *r, const volume_level *v, int output, double now)
{
    r->now = *v;
    if (!v->known)
        return 0;
    const volume_level *l = &r->last;
    const int shows = l->known && (output != r->output || v->low != l->low || v->high != l->high || v->muted != l->muted);
    r->last = *v;
    r->output = output;
    if (shows)
        r->t_change = now;
    return shows;
}

int volume_shows(const volume_readout *r, double now)
{
    return r->last.known && now - r->t_change < VOLUME_SHOW_MS;
}

int volume_full(const volume_level *v)
{
    return v->known && !v->muted && v->low >= 100;
}

void volume_words(const volume_level *v, char word[16], char value[16])
{
    if (v->muted) {
        snprintf(word, 16, "MUTED");
        value[0] = '\0';
        return;
    }
    snprintf(word, 16, "%s", v->high > 100 ? "BOOSTED" : volume_full(v) ? "MAXIMUM" : "VOLUME");
    snprintf(value, 16, "%d", v->high);
}

int volume_bar(const volume_level *v, int most)
{
    if (v->muted || v->high <= 0)
        return 0;
    if (v->high >= 100)
        return most;
    const int n = most * v->high / 100;
    return n < 1 ? 1 : n;
}

void volume_meter_place(volume_meter *m, int cell, int origin_x, int origin_y)
{
    const int q = cell / 4; /* every cell size is a multiple of four */
    m->x = origin_x + 3 * q;
    m->y = origin_y + 9 * cell;
    m->w = 3 * cell;
    m->h = 22 * q; /* no more room in cells of 16 */
    m->pitch = 5 * q / 2;
    m->bar_x = m->x + 2 * q;
    m->bar_w = cell;
    m->bar_h = VOLUME_WORD_MOST * m->pitch;
    m->bar_y = m->y + m->h - m->bar_h - q / 4;
    m->number_cx = m->x + m->w / 2;
    m->number_cy = (m->y + m->bar_y) / 2;
    m->word_cx = m->x + 9 * q;
    m->word_y = m->bar_y;
    m->word_h = m->bar_h;
    m->number_face = cell >= 32 ? FONT_UI_L : FONT_UI_M;
    m->sign_face = m->number_face - 1;
    m->word_face = cell >= 24 ? FONT_UI_M : FONT_UI_S;
}

void volume_meter_to(volume_meter *m, int y)
{
    const int by = y - m->y;
    m->y += by;
    m->bar_y += by;
    m->number_cy += by;
    m->word_y += by;
}

const char *volume_print_note(const volume_level *v, char *out, size_t cap)
{
    if (!v->known)
        return NULL;
    if (v->muted || v->high == 0)
        snprintf(out, cap, "%s: turn the volume up", v->muted ? "muted" : "silent");
    else if (v->low >= 100)
        snprintf(out, cap, "out loud, volume %d%%", v->high);
    else if (v->low != v->high)
        snprintf(out, cap, "one side only at %d%% volume", v->low);
    else
        snprintf(out, cap, "volume %d%%: louder at 100%%", v->high);
    return out;
}

int volume_script(const char *line, volume_level *v, int *output)
{
    int a, b, n = 0;
    if (strncmp(line, "volume ", 7))
        return 0;
    line += 7;
    if (!strcmp(line, "muted") || !strcmp(line, "unmuted")) {
        v->known = 1;
        v->muted = line[0] == 'm';
        return 1;
    }
    const int other = !strncmp(line, "output ", 7);
    if (other)
        line += 7;
    n = sscanf(line, "%d %d", &a, &b);
    if (n < 1 || a < 0 || a > MOST || (n == 2 && (b < 0 || b > MOST)))
        return 0;
    if (n == 1)
        b = a;
    *output += other;
    v->known = 1;
    v->muted = 0;
    v->low = a < b ? a : b;
    v->high = a < b ? b : a;
    return 1;
}
