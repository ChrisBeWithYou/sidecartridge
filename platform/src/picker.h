/* The band picker's state: which page lies over the Stage, what it points at and where its
 * sliding label is. No drawing, no SDL, unit tested.
 *
 * Three pages, each one step further in: the cartridge (the sound of the whole band), the
 * chair row (who sits where) and the crate (styles). The cartridge and the crate are two
 * separate pages that slide a label the same way, through label_slide.
 *
 * Nothing here changes the song. Pages ask for changes with a picker_request; main.c
 * applies it to its working copy and posts a new snapshot. */
#ifndef SC_PICKER_H
#define SC_PICKER_H

#include "app.h"
#include "sc/sc.h"

typedef enum { PAGE_NONE = 0, PAGE_CART, PAGE_CHAIRS, PAGE_CRATE, PAGE_COUNT } picker_page;

/* ---- Requests to the band ------------------------------------------------------ */

typedef enum {
    REQ_NONE = 0,
    REQ_ENGINE,  /* dir: next or previous cartridge */
    REQ_DENSITY, /* dir: steps through sparse, groove, full and round again */
    REQ_PLAYER,  /* seat, dir: somebody else sits there */
    REQ_STYLE,   /* dir: next or previous sleeve */
    REQ_MUTES    /* seats: a bit per seat whose mute flips, all at once */
} picker_request_type;

typedef struct picker_request {
    uint8_t  type;  /* picker_request_type */
    int8_t   dir;
    uint8_t  seat;
    uint32_t seats;
} picker_request;

/* ---- A label that slides sideways when it is swapped ------------------------------ */

typedef struct label_slide {
    int    from, to, dir;
    double t0, len;
} label_slide;

void label_slide_reset(label_slide *s, int at);
/* Starts a slide to `to`; dir > 0: the new label comes from the right. Pressed while one is
 * still moving, it takes the quick length. */
void label_slide_go(label_slide *s, int to, int dir, double now_ms);
/* Offsets in pixels at a distance `span` between labels. Returns 1 while moving, 0 when
 * only the new label is left, at offset 0. */
int  label_slide_at(const label_slide *s, double now_ms, double span, double *old_dx,
                    double *new_dx);

/* ---- Pages --------------------------------------------------------------------- */

typedef struct picker {
    int         page, from;   /* picker_page now, and the one it replaced */
    double      t_page;       /* when it changed */
    int         chair;        /* chair the row points at, 0..7 */
    label_slide cart, crate;  /* of engine numbers and of style numbers */
    label_slide who;          /* the wheel of players on the chair row */
    uint32_t    mutes;        /* seats toggled during this hold, a bit each */
} picker;

void picker_init(picker *p);
void picker_goto(picker *p, int page, double now_ms);
/* One page back: crate, chairs, cartridge, stage. */
void picker_back(picker *p, double now_ms);
void picker_move_chair(picker *p, int dir);

/* Seat a button mutes while L1 is held, -1 for a button that mutes nothing. D-pad: chords
 * up, drums left, bass down, section right. Faces: arp west, lead south, the two spare
 * seats north and east. */
int  picker_mute_seat(int button);
int  picker_mute_button(int seat);

/* The role the band has for a seat: what the style suggests when its chair is empty. */
int  picker_home_role(int seat);
/* Who comes next on a chair: nobody (-1), then the role the lineup has for this seat, then
 * the other roles in order, and round again. `now` is the role sitting there or -1. */
int  picker_next_role(int now, int suggested, int dir);

/* When to post a changed song. One waits in the engine at a time and lands on a bar line,
 * so changes are gathered and handed over shortly before it: whatever was picked last in a
 * bar is what the next bar plays. True inside the window. */
#define PICKER_POST_EARLY_MS 260.0
#define PICKER_POST_LATE_MS  120.0
int  picker_post_window(double ms_to_bar);

#endif /* SC_PICKER_H */
