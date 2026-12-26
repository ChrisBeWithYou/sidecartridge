/* Which chords, key and tempo go along with the style. See follow.h. No SDL. */
#include "follow.h"

#include <string.h>

void follow_mine(follow *f) { f->app = 0; }

void follow_picked(follow *f) { f->app &= ~(unsigned)(FOLLOW_CHORDS | FOLLOW_KEY); }

void follow_look(follow *f, const chord_edit *e, float tempo)
{
    const chord_song *a = &f->chords, *b = &e->now;
    if (a->count != b->count || a->key_mode != b->key_mode || memcmp(a->chord, b->chord, sizeof a->chord) != 0)
        follow_picked(f);
    if (a->key_root != b->key_root)
        f->app &= ~(unsigned)FOLLOW_KEY;
    if (f->tempo < tempo || f->tempo > tempo)
        f->app &= ~(unsigned)FOLLOW_TEMPO;
}

unsigned follow_style(follow *f, int style, int feel, int next, chord_edit *e, float *tempo)
{
    const int prog = sc_style_prog_opening(style, feel);
    sc_style_prog p;
    follow_look(f, e, *tempo);
    if (!f->app || !sc_style_prog_info(prog, &p))
        return 0;
    if (f->app & FOLLOW_CHORDS)
        chord_load_with_style(e, prog, f->app & FOLLOW_KEY ? p.key_root : e->now.key_root);
    if (f->app & FOLLOW_TEMPO)
        *tempo = (float)sc_style_prog_tempo(prog, feel, next != 0);
    f->chords = e->now;
    f->tempo = *tempo;
    return f->app;
}

void follow_start(follow *f, int style, int feel, int next, chord_edit *e, float *tempo)
{
    f->app = FOLLOW_ALL;
    f->chords = e->now;
    f->tempo = *tempo;
    follow_style(f, style, feel, next, e, tempo);
    e->undos = e->redos = 0; /* that is how it begins */
}
