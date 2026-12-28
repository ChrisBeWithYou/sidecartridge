/* The stops of the CHORDS row. See chord_flip.h. No SDL. */
#include "chord_flip.h"
#include "chord_list.h"
#include "font.h"

#include <stdio.h>
#include <string.h>

static int same_chords(const chord_song *a, const chord_song *b)
{
    return a->count == b->count && a->key_mode == b->key_mode &&
           !memcmp(a->chord, b->chord, a->count * sizeof a->chord[0]);
}

/* The style's progression the chords are, unchanged, or -1. */
static int as_written(const chord_edit *e, sc_style_prog *p)
{
    return sc_style_prog_info(e->now.source, p) && chord_edit_as_loaded(e) ? e->now.source : -1;
}

void flip_new(chord_flip *f)
{
    memset(f, 0, sizeof *f);
    f->guest = -1;
}

int flip_in_style(const chord_edit *e, int style)
{
    sc_style_prog p;
    const int source = as_written(e, &p);
    if (source < 0 || p.style != style)
        return -1;
    for (int i = 0; i < sc_style_prog_count(style); ++i)
        if (sc_style_prog_at(style, i) == source)
            return i;
    return -1;
}

void flip_look(chord_flip *f, const chord_edit *e, int style)
{
    sc_style_prog p;
    if (!e->now.count) {
        f->has_own = 0;
        return;
    }
    const int source = as_written(e, &p);
    if (source >= 0) {
        if (p.style != style)
            f->guest = source;
        return;
    }
    if (f->has_own && same_chords(&f->own, &e->now))
        return;
    f->own = e->now;
    f->has_own = 1;
    f->guest = -1;
}

void flip_taken(chord_flip *f, const chord_edit *e, const char *name)
{
    f->taken = e->now;
    memset(f->taken_from, 0, sizeof f->taken_from);
    if (e->now.count)
        snprintf(f->taken_from, sizeof f->taken_from, "%s", name);
}

/* A progression that has the same chords keeps its own name. */
static int is_taken(const chord_flip *f, const chord_song *s)
{
    return f->taken_from[0] && s->source < 0 && same_chords(&f->taken, s);
}

/* A guest that is at home now is one of the style's own. */
static int guest(const chord_flip *f, int style)
{
    sc_style_prog p;
    return f->guest >= 0 && sc_style_prog_info(f->guest, &p) && p.style != style;
}

int flip_stops(const chord_flip *f, int style)
{
    return (f->has_own != 0) + guest(f, style) + sc_style_prog_count(style);
}

int flip_place(const chord_flip *f, const chord_edit *e, int style)
{
    sc_style_prog p;
    const int own = f->has_own != 0, in = flip_in_style(e, style);
    if (in >= 0)
        return own + guest(f, style) + in;
    if (guest(f, style) && as_written(e, &p) == f->guest)
        return own;
    return own && same_chords(&f->own, &e->now) ? 0 : -1;
}

int flip_go(const chord_flip *f, chord_edit *e, int style, int dir)
{
    const int n = flip_stops(f, style), at = flip_place(f, e, style), own = f->has_own != 0;
    const int before = own + guest(f, style);
    if (n == 0 || (n == 1 && at == 0))
        return 0;
    const int to = at < 0 ? (dir < 0 ? n - 1 : 0) : (at + (dir < 0 ? n - 1 : 1)) % n;
    if (own && to == 0)
        chord_flip_own(e, &f->own);
    else
        chord_flip_load(e, to < before ? f->guest : sc_style_prog_at(style, to - before));
    return 1;
}

void flip_to_doc(const chord_flip *f, const chord_edit *e, int style, song_doc *d)
{
    song_kept *k = &d->kept;
    if (guest(f, style))
        k->other_style = (int16_t)f->guest;
    if (is_taken(f, f->has_own ? &f->own : &e->now))
        memcpy(k->song, f->taken_from, sizeof k->song);
    if (!f->has_own || same_chords(&f->own, &e->now))
        return; /* they are in the file as it is */
    chord_song s;
    if (f->own.source >= 0) {
        chord_song_of(&s, f->own.source);
        if (same_chords(&s, &f->own)) { /* built in: only which one */
            k->progression = f->own.source;
            return;
        }
    }
    k->count = f->own.count;
    k->key_mode = f->own.key_mode;
    memcpy(k->chord, f->own.chord, f->own.count * sizeof k->chord[0]);
}

void flip_from_doc(chord_flip *f, const chord_edit *e, const song_doc *d)
{
    const song_kept *k = &d->kept;
    sc_style_prog p;
    flip_new(f);
    if (sc_style_prog_info(k->other_style, &p))
        f->guest = k->other_style;
    if (k->count) {
        f->own.count = k->count > CHORD_SLOTS ? CHORD_SLOTS : k->count;
        f->own.key_mode = k->key_mode;
        f->own.source = CHORD_SOURCE_DEMO;
        memcpy(f->own.chord, k->chord, f->own.count * sizeof k->chord[0]);
    } else if (k->progression >= 0 && !sc_style_prog_info(k->progression, &p)) {
        chord_song_of(&f->own, k->progression);
    } else if (e->now.count && as_written(e, &p) < 0) {
        f->own = e->now; /* they are what plays: were they new to flip_look(), the guest would go */
    }
    f->has_own = f->own.count > 0;
    if (k->song[0]) {
        f->taken = f->has_own ? f->own : e->now;
        memcpy(f->taken_from, k->song, sizeof f->taken_from);
    }
}

const char *flip_name(const chord_flip *f, const chord_edit *e)
{
    if (!e->now.count)
        return "NO CHORDS YET";
    if (is_taken(f, &e->now))
        return f->taken_from;
    return chord_edit_as_loaded(e) ? chord_source_title(e->now.source) : "YOUR OWN";
}

void flip_count(const chord_edit *e, int style, char *out, size_t cap)
{
    const int n = sc_style_prog_count(style), at = flip_in_style(e, style);
    if (n <= 0)
        out[0] = '\0';
    else if (at >= 0)
        snprintf(out, cap, "%d OF %d", at + 1, n);
    else
        snprintf(out, cap, e->now.count ? "%d MORE" : "%d TO PICK", n);
}

void flip_words_make(flip_words *w, const chord_flip *f, const chord_edit *e, int style)
{
    w->name = flip_name(f, e);
    w->source = e->now.count && chord_edit_as_loaded(e) ? e->now.source : CHORD_SOURCE_EMPTY;
    flip_count(e, style, w->count, sizeof w->count);
}

int flip_waits(const sc_song *heard, const sc_song *want)
{
    const int n = want->chord_count > SC_MAX_CHORDS ? SC_MAX_CHORDS : want->chord_count;
    return heard->chord_count != want->chord_count || heard->key_mode != want->key_mode ||
           memcmp(heard->chords, want->chords, (size_t)n * sizeof want->chords[0]) != 0;
}

slide_room flip_name_room(int w, int right_w)
{
    return slide_room_make(0, w - right_w);
}

int flip_from_room(int w, int name_w, int right_w)
{
    const int room = flip_name_room(w, right_w).to - name_w - FLIP_FROM_GAP;
    return room < font_measure(FONT_UI_M, "from A...") ? 0 : room;
}

int flip_chords_h(int h, int note_lines)
{
    return h - FLIP_FOOT - note_lines * FLIP_NOTE_LINE - 8 - FLIP_CHORDS_Y;
}

int flip_spots_make(flip_spots *s, const chord_edit *e, int w, int h)
{
    static const struct { int face, line, gap; } size[] = {
        { FONT_UI_L, 36, 20 }, { FONT_UI_M, 22, 13 }, { FONT_UI_S, 15, 9 }
    };
    const chord_key key = chord_edit_key(e);
    s->count = e->now.count;
    for (int i = 0; i < s->count; ++i)
        sc_chord_symbol(&e->now.chord[i], key.root, key.mode, SC_SYMBOL_GRID, s->name[i], NULL);
    for (size_t k = 0; k < sizeof size / sizeof size[0]; ++k) {
        int x = 0, y = 0, fits = 1;
        s->face = size[k].face;
        s->line_h = size[k].line;
        for (int i = 0; i < s->count; ++i) {
            const int wide = font_measure(s->face, s->name[i]);
            if (x && x + wide > w)
                x = 0, y += s->line_h;
            fits &= y + s->line_h <= h && wide <= w;
            s->x[i] = (short)(fits ? x : -1);
            s->y[i] = (short)y;
            x += wide + size[k].gap;
        }
        if (fits)
            return 1;
    }
    return 0;
}
