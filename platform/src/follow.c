/* Whether chords, key and tempo go along with the style. See follow.h. No SDL. */
#include "follow.h"

#include <string.h>

void follow_mine(follow *f) { f->on = 0; }

void follow_tempo(follow *f, float tempo) { f->tempo = tempo; }

void follow_look(follow *f, const chord_edit *e, float tempo)
{
    const chord_song *a = &f->chords, *b = &e->now;
    if (a->count != b->count || a->key_root != b->key_root || a->key_mode != b->key_mode ||
        memcmp(a->chord, b->chord, sizeof a->chord) != 0 || f->tempo < tempo || f->tempo > tempo)
        f->on = 0;
}

int follow_style(follow *f, int style, int feel, int next, chord_edit *e, float *tempo)
{
    const int prog = sc_style_prog_opening(style, feel);
    sc_style_prog p;
    follow_look(f, e, *tempo);
    if (!f->on || !sc_style_prog_info(prog, &p))
        return 0;
    chord_load_with_style(e, prog, p.key_root);
    *tempo = (float)sc_style_prog_tempo(prog, feel, next != 0);
    f->chords = e->now;
    f->tempo = *tempo;
    return 1;
}

void follow_given(follow *f, const chord_edit *e, float tempo)
{
    f->on = 1;
    f->chords = e->now;
    f->tempo = tempo;
}

void follow_start(follow *f, int style, int feel, int next, chord_edit *e, float *tempo)
{
    follow_given(f, e, *tempo);
    follow_style(f, style, feel, next, e, tempo);
    e->undos = e->redos = 0; /* that is how it begins */
}
