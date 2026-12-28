/* The picker over the Stage: six rows on one page, all of them readable at once. The
 * highlighted row is tall and shows its thing in full: the song its name and what can be done
 * with it, the chip a label with a window, the
 * style a sleeve with the rhythm of its feel pressed into it and how busy the band is, the chords their
 * names with the one that sounds lit, the players their chairs with who sits there and which sound that player has, the effects
 * their pictures. Window and sleeve are cut around the living picture: the flower goes
 * on dancing inside. Every other row is a strip with its name and value. */
#ifndef SC_OVERLAY_H
#define SC_OVERLAY_H

#include "chord_flip.h"
#include "gfx.h"
#include "picker.h"
#include "song_session.h"
#include "stage_model.h"

typedef struct overlay_view {
    int    w, h;
    double now;
    int    picture;          /* PICTURE_*, told on the CHIP row */
    int    motion;          /* motion_level */
    int    degrade;         /* over the frame budget: draw the effects simpler and still */
    int    playing;
    double step;            /* position in the bar in 16ths, 0..16 */
    double beat_ms;
    const stage_model *model;
    /* what was picked, and what is heard until the next bar line */
    const sc_song *want, *heard;
    int    melody, melody_heard;  /* chip of the melody's player where no lead sits, as in picker.h */
    int    engine, engine_heard;  /* of the band */
    uint32_t muted;               /* seats muted live */
    int    style, style_heard;    /* -1 = none */
    int    density, density_heard;
    const song_session *songs;    /* the song's name and file */
    const chord_edit *chords;     /* the progression that was picked, and what is said of it */
    const flip_words *words;
    int    chords_wait;           /* another one is heard until the next bar line */
    int    sounding;              /* the chord that is heard, by its number in `chords`; -1 = none of them */
    int    following;             /* they go along with the style (follow.h) */
    uint32_t fx_set;              /* effects set by hand, a bit per fx_id */
} overlay_view;

/* 1 while the picker is open or still closing. */
int  overlay_visible(const picker *p, const overlay_view *v);

/* Where the flower dances: its centre and scale, and the opening it must not leave. Returns
 * 0 when the highlighted row has none. */
typedef struct overlay_window {
    float    cx, cy, scale;
    SDL_Rect clip;
    int      clipped; /* the opening is moving or cut off, so clip */
} overlay_window;
int  overlay_flower(const picker *p, const overlay_view *v, overlay_window *out);

/* First the rows, then the flower, then what lies over it. */
void overlay_draw_back(gfx *g, const picker *p, const overlay_view *v);
void overlay_draw(gfx *g, const picker *p, const overlay_view *v);

/* A style's name as the pages have it: "FUNK", "NO STYLE" for -1. */
void style_name(int style, char *out, size_t cap);

#endif /* SC_OVERLAY_H */
