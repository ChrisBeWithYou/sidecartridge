/* Whether the tempo moves with the feel. See feel_tempo.h. No SDL. */
#include "feel_tempo.h"

/* Tempos are only ever copied, so the same one is the same number. */
static int same(float a, float b) { return !(a < b) && !(a > b); }

float feel_tempo_for(const int bpm[3], float tempo)
{
    return tempo < (float)bpm[0] || tempo > (float)bpm[2] ? (float)bpm[1] : tempo;
}

float tempo_by_hand(float tempo, int steps)
{
    const float t = (float)((int)(tempo + 0.5f) + steps);
    return t < TEMPO_MIN ? TEMPO_MIN : t > TEMPO_MAX ? TEMPO_MAX : t;
}

int tempo_differs(float a, float b) { return !same(a, b); }

void feel_tempo_settled(feel_tempo *t) { t->from = t->to = 0.0f; }

/* The band has the feel now that it is to have; `was` is the one before. */
static void judge(feel_tempo *t, const band_state *b, int was, float *tempo)
{
    int bpm[3];
    if (b->feel == was || !sc_style_feel_tempo(b->style, b->feel, b->drums_next != 0, bpm))
        return;
    if (!same(t->to, *tempo)) /* no move waits, or another tempo was set after it */
        t->from = *tempo;
    *tempo = t->to = feel_tempo_for(bpm, t->from);
}

int feel_tempo_next(feel_tempo *t, band_state *b, float *tempo)
{
    const int was = b->feel;
    if (!band_next_feel(b))
        return 0;
    judge(t, b, was, tempo);
    return 1;
}

void feel_tempo_chords(feel_tempo *t, band_state *b, chord_edit *chords, float *tempo)
{
    const int was = b->feel;
    const float before = *tempo;
    band_chords_feel(b, chords);
    judge(t, b, was, tempo);
    chord_step_tempo_mark(chords, before, *tempo);
}

void feel_tempo_undo(feel_tempo *t, band_state *b, chord_edit *chords, int redo, float *tempo)
{
    const int was = b->feel;
    chord_step *s = chord_step_next(chords, redo);
    if (!s)
        return;
    /* the band as the step left it: its style, its feel and its tempo */
    const int mine = s->feel_style == b->style && was == (redo ? s->feel_from : s->feel_to) &&
                     same(*tempo, redo ? s->tempo_from : s->tempo_to);
    band_undo_feel(b, chords, redo);
    if (mine) {
        *tempo = redo ? s->tempo_to : s->tempo_from;
        feel_tempo_settled(t);
    } else if (redo && b->feel != was) {
        s->tempo_from = *tempo;
        judge(t, b, was, tempo);
        s->tempo_to = *tempo;
    }
}
