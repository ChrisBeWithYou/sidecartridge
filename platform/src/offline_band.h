/* A band that plays without a sound card or a clock: a real engine, asked for its audio in
 * small pieces, feeds the Stage's model with its events. The same style, chip and time always give the
 * same picture, so sheets, measurements and tests can be compared. */
#ifndef SC_OFFLINE_BAND_H
#define SC_OFFLINE_BAND_H

#include "stage.h"

typedef struct offline_band {
    sc_engine   *engine;
    sc_ui_ring  *ring;
    void        *mem, *ring_mem;
    sc_song      song;
    stage_model  model;
    stage_levels level;
    double       ms;            /* since it began to play */
    double       beat_frame, beat_tick, frames;
    uint32_t     muted;
    int          style_i, chip, lead;
    char         chord[SC_SYMBOL_MAX], next[SC_SYMBOL_MAX], style[32];
} offline_band;

/* style -1: the plain demo. seats: 0 as the style has them, 6 or 8 to fill the row. 0 when it plays. */
int  offline_band_open(offline_band *p, int style, int chip, int seats);
void offline_band_close(offline_band *p);
/* On to this moment, in steps of at most `step` ms as a screen would take them. */
void offline_band_to(offline_band *p, double ms, double step);
void offline_band_mute(offline_band *p, uint32_t seats);
void offline_band_fill(offline_band *p);
void offline_band_note(offline_band *p, int seat, int pitch, int on); /* by hand */
/* How much the players add to the chords, 0..4, from the start; call it right after opening. */
void offline_band_rich(offline_band *p, int level);
/* What the Stage would be drawn from now. The clock of the model is p->ms. */
void offline_band_view(offline_band *p, int w, int h, stage_view *v);
/* The first moment from p->ms on that lies `at` ms after a chord changed, in a chord that is long enough. */
double offline_band_after_change(const offline_band *p, double at);

#endif /* SC_OFFLINE_BAND_H */
