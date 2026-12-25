/* The band picker's state: one page over the Stage with four rows, which row is highlighted,
 * and where its sliding labels are. No drawing, no SDL, unit tested.
 *
 * Up and Down move between the rows, Left and Right change the highlighted one:
 *   CHIP     the sound of the whole band
 *   STYLE    what kind of band it is
 *   BUSY     how much it plays
 *   PLAYERS  who sits where and how they sound: Left and Right pick a chair, South and North
 *            change who is in it, West the player's sound
 *
 * Nothing here changes the song. The page asks for changes with a picker_request; main.c
 * applies it to its working copy and posts a new snapshot. */
#ifndef SC_PICKER_H
#define SC_PICKER_H

#include "app.h"
#include "sc/sc.h"

typedef enum { ROW_CHIP = 0, ROW_STYLE, ROW_BUSY, ROW_PLAYERS, ROW_COUNT } picker_row;

/* ---- Requests to the band ------------------------------------------------------ */

typedef enum {
    REQ_NONE = 0,
    REQ_ENGINE,  /* dir: next or previous cartridge */
    REQ_DENSITY, /* dir: steps through sparse, groove, full and round again */
    REQ_PLAYER,  /* seat, dir: somebody else sits there */
    REQ_SOUND,   /* seat, dir: another sound for whoever sits there */
    REQ_STYLE    /* dir: next or previous sleeve */
} picker_request_type;

typedef struct picker_request {
    uint8_t  type;  /* picker_request_type */
    int8_t   dir;
    uint8_t  seat;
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

/* ---- The page ------------------------------------------------------------------ */

typedef struct picker {
    int         open;
    double      t_open;       /* when it opened or closed */
    int         row, from;    /* picker_row highlighted, and the one before; kept while closed */
    double      t_row;        /* when the highlight moved */
    int         chair;        /* chair the PLAYERS row points at, 0..7 */
    int         nudge;        /* the last Left (-1) or Right (1), for its arrow */
    double      t_nudge;
    label_slide cart, crate;  /* of engine numbers and of style numbers */
    label_slide who, sound;   /* the chosen chair's two lines */
} picker;

void picker_init(picker *p);
/* Opens on the row that was last highlighted, or closes. */
void picker_toggle(picker *p, double now_ms);
/* dir < 0: the row above. Goes round. */
void picker_move_row(picker *p, int dir, double now_ms);
/* Left (dir < 0) or Right on the highlighted row. Returns 1 and what to ask of the band, or
 * 0 when only the picker itself moved. */
int  picker_change(picker *p, int dir, double now_ms, picker_request *out);
/* Somebody else in the chosen chair. Returns 0 on the other rows. */
int  picker_sit(picker *p, int dir, double now_ms, picker_request *out);
/* Another sound for the chosen chair. Returns 0 on the other rows. */
int  picker_sound(picker *p, int dir, double now_ms, picker_request *out);

/* Where the rows are: the highlighted one is tall, the others are strips; between two rows
 * the heights glide. still: no gliding. */
typedef struct picker_box { int x, y, w, h; } picker_box;
void picker_layout(const picker *p, int w, int h, double now_ms, int still,
                   picker_box out[ROW_COUNT]);
/* 1 when there is room for the players below the rows. */
int  picker_shows_players(int h);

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

/* A player's sound is a chip and one of its voices, each named after the role it is made for.
 * The sounds of a chair are the voices of the first chip, then those of the next. Drummers
 * have one per chip, the kit. */
typedef struct picker_tone { int engine, voice; } picker_tone; /* sc_engine_id, sc_seat_role */
int  picker_sound_count(int role);
int  picker_sound_index(int role, picker_tone t);
picker_tone picker_sound_step(int role, picker_tone now, int dir);

/* A sound picked by hand. It belongs to a chair and to the kind of player in it, so a drummer
 * who takes the lead's chair does not inherit it, and it is there again when the lead is back.
 * On the band's own chip it goes along when the chip is swapped; on another one it stays. */
#define PICK_NONE   0xFF
#define PICK_FOLLOW 0xFF
typedef struct sound_pick { uint8_t role, engine, voice; } sound_pick; /* role PICK_NONE: none */
picker_tone sound_pick_get(const sound_pick *p, int role, int band_engine);
void sound_pick_set(sound_pick *p, int role, int band_engine, picker_tone t);
/* Puts the picked sound, or else the role's own on the band's chip, on a seat. */
void sound_pick_apply(const sound_pick *p, sc_seat *seat, int band_engine);

/* A held fill button: whether to ask for one more whole bar of fill now. Call every frame.
 * `asked` is the caller's, 0 when the button goes down. A short press never gets here, and a
 * bar is asked for once: just before its line, or just after it when the press came late. */
#define FILL_HOLD_MS  150.0
#define FILL_EARLY_MS 140.0
int  picker_fill_more(int *asked, double held_ms, double since_bar_ms, double to_bar_ms);

/* When to post a changed song. One waits in the engine at a time and lands on a bar line,
 * so changes are gathered and handed over shortly before it: whatever was picked last in a
 * bar is what the next bar plays. True inside the window. */
#define PICKER_POST_EARLY_MS 260.0
#define PICKER_POST_LATE_MS  120.0
int  picker_post_window(double ms_to_bar);

#endif /* SC_PICKER_H */
