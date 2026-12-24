/* BLOOM: the chord as a flower, the first Stage visual.
 *
 * One petal per sounding chord tone, placed on the circle of fifths measured
 * from the key's tonic at 12 o'clock; petal length from the voice's register.
 * Bass notes pulse the centre disc, arp and lead notes flare at the petal tips,
 * bar lines send a ring outward, beats step the slot marks. The state is fed
 * from audio events already delayed to the moment they are heard. */
#ifndef SC_BLOOM_H
#define SC_BLOOM_H

#include "cart.h"
#include "gfx.h"
#include "sc/sc_events.h"

#define BLOOM_FLARES 24

typedef struct bloom_petal {
    int    state;      /* 0 off, 1 on (blooming or open), 2 folding */
    int    pending;    /* not yet confirmed by the chord now arriving */
    double t_on, t_off, t_pulse;
    double fold_from;  /* growth when the fold started */
    float  len;        /* 64, 96 or 128 px */
} bloom_petal;

typedef struct bloom_flare {
    double t;
    float  size;
    uint8_t pc, part, on_petal, used;
} bloom_flare;

typedef struct bloom {
    bloom_petal petal[12];
    bloom_flare flare[BLOOM_FLARES];
    int    flare_next;
    double t_disc, t_ring, t_group;
    int    group_new;
    int    slot;          /* 0..15, lit slot mark */
    int    beats;         /* beats heard since start, for the border scroll */
    int    key_root;
    int    family, prev_family;
    double t_family;      /* family change: fold, then bloom back */
} bloom;

typedef struct bloom_view {
    int x0, y0, w, h;      /* output area, the whole screen */
    double beat_ms;
    int playing;
    int tempo;
    int muted[4];          /* per part */
    int band;              /* character band of the chords part, for the border */
    const char *chord;     /* current chord name */
    const char *next;      /* next chord name */
    int degrade;           /* 1 = cheaper drawing (over the frame budget) */
} bloom_view;

void bloom_init(bloom *b, int family);
/* Feeds one heard event at now_ms. */
void bloom_event(bloom *b, const sc_ui_event *ev, double now_ms);
void bloom_set_family(bloom *b, int family, double now_ms);
void bloom_draw(bloom *b, gfx *g, const cart_art *art, const bloom_view *v, double now_ms);

/* Circle-of-fifths step of pitch class pc in a key (0 = tonic at 12 o'clock,
 * 1 = the fifth, one step clockwise; 11 = the fourth). Pure. */
int bloom_fifths_step(int pc, int key_root);

#endif /* SC_BLOOM_H */
