/* What the tempo does when the band's feel changes: it moves only when it must. Every feel is meant for a
 * range of tempos (sc_style_feel_tempo). Inside it, both ends included, nothing moves; outside, the tempo
 * becomes the one the feel starts at. No SDL, unit tested.
 *
 *  - It goes for the next feel on the STYLE row and for a progression that brings its feel. A new style has
 *    a rule of its own (follow.h), an opened song has the tempo of its file, and chords without a feel of
 *    their own change none.
 *  - What is judged is the tempo that plays. So a feel that was only passed on the way to another, within
 *    one bar and never heard, leaves nothing behind.
 *  - Taking a progression back takes the move of the tempo back with it, unless the tempo or the feel was
 *    changed by hand since: then it stays. A redo is a feel that comes in again, by the same rule. */
#ifndef SC_FEEL_TEMPO_H
#define SC_FEEL_TEMPO_H

#include "band_state.h"

/* The last move while it waits for its bar line: the tempo before and after it. to 0 = none waits. */
typedef struct feel_tempo {
    float from, to;
} feel_tempo;

/* The rule itself, for a range as sc_style_feel_tempo() gives it. */
float feel_tempo_for(const int bpm[3], float tempo);

/* The song with the last move is heard, or the tempo was set by something else. */
void feel_tempo_settled(feel_tempo *t);
/* band_next_feel(), band_chords_feel() and band_undo_feel() with the tempo; called when those would be. */
int  feel_tempo_next(feel_tempo *t, band_state *b, float *tempo);
void feel_tempo_chords(feel_tempo *t, band_state *b, chord_edit *chords, float *tempo);
void feel_tempo_undo(feel_tempo *t, band_state *b, chord_edit *chords, int redo, float *tempo);

#endif /* SC_FEEL_TEMPO_H */
