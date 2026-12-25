/* The start screen without any drawing: where the cartridge, its window and its name are at a
 * screen size, the letters of the name, what is on the screen at a moment, and what a button
 * does there. No SDL, unit tested.
 *
 * The screen is a cartridge. It drops into place, its contacts light up, the chord flower opens
 * in its window and the name rises under it. Any button starts the band, and the window opens up
 * to the edges of the screen: what was seen through it is the Stage itself.
 *
 * All times are interface milliseconds. The picture is a function of the time since the first
 * frame, of the press and of the moment the band is heard, so a late frame shows what belongs
 * there and nothing runs behind.
 *
 * Along the bottom stands what can be done: START plays a ready band, CONTINUE the last song, LOAD
 * shows the saved ones, NEW is a blank song. The last song is pointed at when there is one, else
 * START, so any button gets the band playing; only the D-pad does not: it points at another. */
#ifndef SC_TITLE_SHAPE_H
#define SC_TITLE_SHAPE_H

#include <stdint.h>

/* ---- Places ---------------------------------------------------------------------- */

typedef struct title_rect { int x, y, w, h; } title_rect;

#define TITLE_NOTCH    48 /* the plate's cut corner, top right */
#define TITLE_FRAME    4  /* around the window, outside it */
#define TITLE_CONTACTS 16

typedef struct title_layout {
    int        w, h;
    title_rect plate, window;
    int        chip_x, chip_y;                 /* top left of the chip's name */
    int        name_x, name_y, unit;           /* the name, and the pixels to a unit of it */
    int        contact_x, contact_y, contact_w, contact_h, contact_pitch;
} title_layout;

/* On any screen of at least 640x480; from 720x720 on everything is half as large again. The
 * window's middle is the Stage's flower (stage_layout_compute). */
void title_layout_compute(title_layout *l, int w, int h);

/* ---- The name -------------------------------------------------------------------- */

#define TITLE_LETTERS   13
#define TITLE_FIRST     4  /* letters of the first word, which takes the chip's colour */
#define TITLE_UNITS_W   55
#define TITLE_UNITS_H   9
#define TITLE_RECTS_MAX 16 /* of one letter */
#define TITLE_EDGES_MAX 32

typedef enum { TITLE_TOP = 0, TITLE_BOTTOM, TITLE_LEFT, TITLE_RIGHT } title_side;

/* A straight piece of a letter's outline, from (x0, y0) right or down to (x1, y1), in units.
 * turn: +1 where the outline turns away from the outside at that end, -1 where it turns into it. */
typedef struct title_edge {
    int side;
    int x0, y0, x1, y1;
    int turn0, turn1;
} title_edge;

/* Rectangles that cover letter i once, in units from the name's top left. A power light (the dot
 * of an i) is always the first one. Returns how many. */
int title_letter_rects(int i, title_rect out[TITLE_RECTS_MAX]);
/* The letter's outline, that of a power light left out. */
int title_letter_edges(int i, title_edge out[TITLE_EDGES_MAX]);
/* 1 when the letter has a power light. */
int title_letter_light(int i);

/* ---- The state ------------------------------------------------------------------- */

#define TITLE_LOOKS     3     /* at most: the first look, one between, the loaded chip's */
#define TITLE_FALL_MS   250.0
#define TITLE_SEAT_MS   282.0 /* it sits: contacts, flower and name begin */
#define TITLE_WAVE1_MS  602.0
#define TITLE_WAVE2_MS  762.0
#define TITLE_DONE_MS   1162.0 /* nothing but the flower's breathing moves from here on */
#define TITLE_WAIT_MS   100.0 /* for the band after a press, then the window opens anyway */
#define TITLE_OPEN_MS   250.0
#define TITLE_DROP_MS   100.0 /* pressed before it sat: the cartridge falls off the screen */

typedef enum { TITLE_GONE = 0, TITLE_SHOWN, TITLE_LEAVING } title_phase;

/* In the order they stand on the screen. */
typedef enum { TITLE_START = 0, TITLE_CONTINUE, TITLE_LOAD, TITLE_NEW, TITLE_CHOICES } title_choice;

typedef struct title_state {
    int      phase;     /* title_phase */
    int      motion;    /* motion_level of stage_model.h */
    int      looks;     /* 1 to TITLE_LOOKS */
    int      slow;      /* frames take too long: draw it plainly */
    int      over;      /* slow frames in a row so far */
    double   t0;        /* the first frame; below 0 before it */
    double   t_press;
    double   t_go;      /* the window opens; below 0 until it does */
    double   flower_at; /* when the flower opens */
    int      early;     /* pressed before the cartridge sat */
    int      told;      /* title_tick has said that the window opens */
    int      heard;     /* the band's first note has been heard since the press */
    unsigned offers;    /* a bit per title_choice */
    int      choice;    /* what every button but the D-pad does */
    uint32_t eaten;     /* buttons whose press was this screen's: their release is, too */
} title_state;

/* on 0: there is no start screen. */
void title_init(title_state *s, int on, int motion);
/* Once per frame before title_pose_at. Returns 1 when the window begins to open. */
int  title_tick(title_state *s, double now);
/* The first beat of the band is heard. */
void title_beat(title_state *s, double at);

/* last: there is a song to go on with; saved: there are songs to load. */
void title_offer(title_state *s, int last, int saved);

typedef enum { TITLE_PASS = 0, TITLE_ATE, TITLE_BEGIN, TITLE_LIST } title_press;
/* A button goes down or up. TITLE_BEGIN: this press leaves with s->choice. TITLE_LIST: it
 * asks for the saved songs, and the screen stays. TITLE_ATE: it means nothing to anybody else.
 * held: the buttons that are down; those of this screen are taken out. */
title_press title_button(title_state *s, int button, int down, double at, uint32_t *held);

/* A song was picked from the list: the band starts and the window opens, as after a press. */
void title_leave(title_state *s, double at);

/* How long the last frame took. A few over the budget in a row make the picture plainer. */
#define TITLE_SLOW_FRAMES 6
void title_cost(title_state *s, double ms, double budget);

/* The notes of the first chord that sound, a bit each from the lowest: for the setting that has
 * the cartridge play its chord when it sits. 0 when a button has been pressed. */
unsigned title_notes(const title_state *s, double now);

/* ---- The picture ------------------------------------------------------------------ */

typedef struct title_pose {
    int        look;           /* 0 to looks - 1 */
    int        cover;          /* 1: the ground hides the Stage around the plate */
    title_rect plate, window;  /* where they are now */
    int        chip_x, chip_y;
    int        name_x, name_y, contact_x, contact_y;
    int        contacts;       /* how many are lit */
    int        flash;          /* 1: they flash */
    int        lights;         /* 1: the power lights are on */
    double     letter[TITLE_LETTERS]; /* 0 not there yet .. 1 in its place */
    int        flower;         /* 1: the flower shows */
    float      grow;           /* its scale, 1 = the Stage's */
    double     wave_at;        /* when the last wave set out, below 0 = none */
} title_pose;

#define TITLE_RISE 8 /* pixels a letter comes up from */

void title_pose_at(const title_state *s, const title_layout *l, double now, title_pose *out);

/* The line of choices takes the hint bar's place, under the plate. i: the i-th of those offered. */
#define TITLE_MENU_W 100
#define TITLE_MENU_H 22
title_rect title_menu_place(const title_state *s, const title_layout *l, int i);

#endif /* SC_TITLE_SHAPE_H */
