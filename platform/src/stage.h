/* The Stage: the chord as a flower, the band along the floor.
 *
 * The flower has one petal per stated chord tone, an outer row that fills in as richness
 * adds tones, and the bass as its centre. The next chord waits as a bud in the corner,
 * flies in just before the change and opens on it. Each player jumps on the notes its own
 * seat really plays. What species the flower is and what lies behind it belongs to the style
 * (flower_look.h; the chord's flower_spec says whose it is). Everything is drawn through a material (material.h), so the look
 * changes with the engine family while this file stays the same. */
#ifndef SC_STAGE_H
#define SC_STAGE_H

#include "gfx.h"
#include "stage_model.h"

/* What of the Stage to draw; the pages over it leave parts out. */
enum {
    STAGE_SHOW_TEXT    = 1 << 0,
    STAGE_SHOW_PLAYERS = 1 << 1,
    STAGE_SHOW_BUD     = 1 << 2,
    STAGE_SHOW_FLOWER  = 1 << 3,
    STAGE_SHOW_WAVES   = 1 << 4,
    STAGE_SHOW_ALL     = 31,
    STAGE_KEEP         = 1 << 5  /* draw over what is there instead of clearing first */
};

/* The chord as what: the flower, a gate for every chord on our way, or the notes as ledges at their height. */
enum { PICTURE_FLOWER = 0, PICTURE_GATE, PICTURE_LEDGES, PICTURES };

/* The mark that a MIDI keyboard is there. */
enum { KEYS_THERE = 1, KEYS_CHORD = 2, KEYS_MELODY = 4 }; /* low keys held, a high key just struck */

typedef struct stage_view {
    int    w, h;             /* output size */
    int    show;             /* STAGE_SHOW_* */
    const sc_song *song;     /* the song being heard, never NULL */
    int    engine;           /* the band's own, whatever single players sound like */
    uint32_t muted;          /* seats muted live, a bit each */
    int    playing;
    double beat_ms;
    stage_position pos;
    stage_form form;         /* of the loop, also while another chord is held */
    double next_ms;          /* until the next chord */
    const char *chord;       /* symbols; empty when there are none */
    const char *next;
    const char *next_word;   /* over it: NEXT, or LOOP for the written chord under a held one */
    int    by_hand;          /* `chord` is held on a keyboard */
    int    hand_next;        /* and so is `next`, on its way */
    int    keys;             /* KEYS_* */
    const char *style;       /* ASCII, may be empty */
    float  tempo;            /* the one asked for, */
    int    tempo_waits;      /* and whether it is still to come, at the bar line */
    int    density;          /* 0..2 */
    int    chairs_from;      /* the row glides from this many chairs to `chairs` */
    int    chairs;
    double chairs_u;         /* 0..1, 1 = arrived */
    int    selected;         /* chair drawn as selected, -1 = none */
    int    mute_hint;        /* 1: the numbers give way to the buttons that mute */
    int    lead_seat;        /* seat that plays the melody while R1 is held, -1 = none */
    uint32_t want_muted;     /* seats that are or will be muted; the number is struck */
    uint32_t waiting;        /* seats with a change on its way: the number blinks */
    float  flower_cx, flower_cy, flower_scale; /* in the picker's window; scale 0: at home */
    stage_levels level;      /* how loud the band is, smoothed; for the scenery */
    int    motion;           /* motion_level */
    int    degrade;          /* over the frame budget */
    int    picture;          /* PICTURE_*; in the picker's window it is always the flower */
    int    plain;            /* 1: the first flower and the chip's scenery, whatever the style */
} stage_view;

/* Clears the screen and draws the parts asked for. */
void stage_draw(const stage_model *m, gfx *g, const stage_view *v, double now_ms);
/* The players alone, over whatever is there. */
void stage_draw_players(const stage_model *m, gfx *g, const stage_view *v, double now_ms);

/* A still player of a kind standing on (cx, feet). engine picks its material; outline: only
 * the edge, as for a muted one. kind < 0: the dashed square of an empty chair. */
void stage_draw_figure(gfx *g, int kind, int engine, float cx, float feet, float size,
                       int outline, double hit);
/* The mark, about 48 x 12: low keys left, high keys right, each half full while it is played. */
#define KEYS_MARK_W 48
void stage_draw_keys(gfx *g, int x, int y, int keys);
/* A small flower in an engine's material, to stand for its cartridge. */
void stage_draw_emblem(gfx *g, int engine, float cx, float cy, float r, float turn);

#endif /* SC_STAGE_H */
