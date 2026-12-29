/* The band picker's state: one page over the Stage with six rows, which row is highlighted,
 * and where its sliding labels are. No drawing, no SDL, unit tested.
 *
 * Up and Down move between the rows, Left and Right change the highlighted one:
 *   SONG     the song and its file: Left and Right pick what to do with it, South does it
 *   CHIP     the sound of the whole band
 *   STYLE    what kind of band it is, L2 and R2 the family of styles before and after
 *            (style_order.h), West its next feel, and with North and South how much it plays
 *   CHORDS   the player's own chords and the style's progressions: Left and Right flip, South opens the
 *            list of all, North the Chords screen, West goes back to before the flipping (chord_flip.h)
 *   PLAYERS  who sits where and how they sound: Left and Right pick a chair, South and North
 *            change who is in it, West the player's sound, L2 and R2 the family of sounds before and
 *            after; L2 held gives this one player another chip
 *   EFFECTS  what the whole band goes through: Left and Right pick an effect, South and North
 *            turn it up and down, West leaves it to the style
 *
 * Nothing here changes the song. The page asks for changes with a picker_request; main.c
 * applies it to its working copy and posts a new snapshot. */
#ifndef SC_PICKER_H
#define SC_PICKER_H

#include "app.h"
#include "fx_shape.h"
#include "sc/sc.h"

typedef enum { ROW_SONG = 0, ROW_CHIP, ROW_STYLE, ROW_CHORDS, ROW_PLAYERS, ROW_EFFECTS, ROW_COUNT } picker_row;

/* What the SONG row offers. */
typedef enum { SONG_OPEN = 0, SONG_SAVE, SONG_COPY, SONG_NEW, SONG_RENAME, SONG_HOME, SONG_ACTS } song_act;
const char *song_act_name(int act);
const char *song_act_about(int act);
/* Where it stands on a row w wide: each has its word and the same air around it. */
void song_act_place(int act, int w, int *x, int *wide);

/* Tells the engine about every seat marked in *left: muted or not, as `want` has it. A seat stays marked
 * when `send` cannot (it returns 0: the queue is full), for the next time. */
void mutes_send(uint32_t *left, uint32_t want, int (*send)(void *to, int seat, int on), void *to);

/* ---- Requests to the band ------------------------------------------------------ */

typedef enum {
    REQ_NONE = 0,
    REQ_ENGINE,  /* dir: next or previous cartridge */
    REQ_DENSITY, /* dir: busier or calmer, sparse, groove and full; the ends are ends */
    REQ_CHORDS,  /* dir: flips to the next or previous chords */
    REQ_PLAYER,  /* seat, dir: somebody else sits there */
    REQ_SOUND,   /* seat: the next sound of the family for whoever sits there */
    REQ_FAMILY,  /* seat: the next family of sounds */
    REQ_FAMILY_PREV, /* seat: the family before */
    REQ_CHIP,    /* seat: the next chip for this player alone */
    REQ_STYLE_SOUND, /* seat: back to the sound the style gives, on the band's chip */
    REQ_STYLE,   /* dir: next or previous sleeve */
    REQ_STYLE_FAMILY, /* dir: the first sleeve of the next or previous family */
    REQ_FEEL,    /* the style's next feel, with the same chords */
    REQ_FX       /* seat: an fx_id; dir: 1 more, -1 less, 0 as the style has it. FX_HARD: 1 on, -1 off */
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

/* A value that slides beside things that stand still shows only in a room of its own, however far off it is:
 * from the left end to a little before what stands at the right, `next`. It comes out from behind their edge.
 * Standing still it is as wide as the room at most, so that nothing is cut then. */
#define SLIDE_SPAN 40
#define SLIDE_GAP  8
typedef struct slide_room { int from, to; } slide_room;
slide_room slide_room_make(int from, int next);
/* What shows of something at x, `wide` wide, that is dx off its place: x0 to before x1. Returns 0 for nothing. */
int        slide_shown(slide_room r, int x, int wide, int dx, int *x0, int *x1);
/* The PLAYERS row's two lines, w wide: the value, with the buttons before it, and what stands after it: who
 * comes next, or a dot for each of the family's sounds. */
#define PLAYER_KEYS_X  86
#define PLAYER_VALUE_X 126
#define PLAYER_NEXT_W  208
slide_room player_who_room(int w);
slide_room player_sound_room(int w, int sounds);

/* "13 OF 31" for the 12th from 0; nothing for one that has no place there: a song without a style. */
void place_text(int at, int count, char *out, size_t cap);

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
    label_slide chords;       /* the name on the CHORDS row */
    label_slide who, sound;   /* the chosen chair's two lines */
    int         act;          /* song_act the SONG row points at */
    int         fx;           /* fx_id the EFFECTS row points at, or FX_HARD */
    label_slide amount;       /* its word */
    double      t_amount;     /* when its amount was changed, and whether up (1) or down (-1) */
    int         fx_dir;
    double      t_end;        /* when it was asked for more than there is */
} picker;

void picker_init(picker *p);
/* Opens on the row that was last highlighted, at first the chip, or closes. */
void picker_toggle(picker *p, double now_ms);
/* dir < 0: the row above. Goes round. */
void picker_move_row(picker *p, int dir, double now_ms);
/* Left (dir < 0) or Right on the highlighted row. Returns 1 and what to ask of the band, or
 * 0 when only the picker itself moved. */
int  picker_change(picker *p, int dir, double now_ms, picker_request *out);
/* The STYLE row's L2 (dir < 0) and R2: to the first style of another family. Returns 0 on the other rows. */
int  picker_jump(picker *p, int dir, double now_ms, picker_request *out);
/* Somebody else in the chosen chair. Returns 0 on the other rows. */
int  picker_sit(picker *p, int dir, double now_ms, picker_request *out);
/* Another sound for the chosen chair, one of REQ_SOUND to REQ_STYLE_SOUND. Returns 0 on the
 * other rows. */
int  picker_sound(picker *p, int type, double now_ms, picker_request *out);

/* The STYLE row's second thing: busier (dir 1) or calmer (-1). Returns 0 on the other rows. */
int  picker_busy(picker *p, int dir, picker_request *out);

/* And its third: the next feel. Returns 0 on the other rows. */
int  picker_feel(const picker *p, picker_request *out);

/* The chosen effect: dir 1 more, -1 less, 0 as the style has it. Returns 0 on the other rows. */
int  picker_effect(picker *p, int dir, double now_ms, picker_request *out);
/* Nothing came of that: it was at its end, or as the style has it already. */
void picker_effect_refused(picker *p);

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

/* The shelf: what a player can sound like on a chip, in families. The style's own sound
 * comes first, then the rest of its family, then the other families in the core's order. A drummer
 * has one family, the kits. A sound is what sc_seat_voice() gives and sc_voice_name() names, and
 * only what the chip has is on the shelf. */
#define SHELF_MAX  (SC_SEAT_DRUMS + SC_VOICE_BANK_COUNT)
#define SHELF_KITS (-1) /* the family of the kits */
typedef struct shelf {
    int     count, families;
    uint8_t voice[SHELF_MAX];
    uint8_t start[SC_FAMILY_COUNT + 1]; /* where each family begins; one more, the end */
    int8_t  family[SC_FAMILY_COUNT];    /* sc_voice_family, or SHELF_KITS */
} shelf;
void shelf_make(shelf *s, int engine, int role, int style, int feel); /* style -1: the role's own first */
int  shelf_find(const shelf *s, int voice);                 /* its place, 0 when it is not there */
int  shelf_family(const shelf *s, int at);                  /* which of the families holds a place */
int  shelf_next(const shelf *s, int at);                    /* the next one in the family, round */
int  shelf_step_family(const shelf *s, int at, int dir);    /* the first one of the next, or of the one before
                                                               (dir < 0), round */
const char *shelf_family_name(int family);

/* A sound picked by hand, over the one the style gives. It belongs to a chair, to the kind of
 * player in it and to the style: another style plays with its own sounds, and a drummer who takes
 * the lead's chair does not inherit the lead's. Back at that style and player, it is there again.
 * Another chip keeps it: the core plays the nearest thing that chip has.
 *
 * A chip picked for one player is part of it and follows the same rules. The player takes the
 * instrument along and has that chip's shelf from then on. The band's chip is never a pick: round
 * to it again, the player is back with the band. */
#define PICK_NONE 0xFF
typedef struct sound_pick {
    uint8_t role;  /* PICK_NONE: none */
    int8_t  style;
    uint8_t voice; /* for sc_seat_set_voice(); PICK_NONE: the one the style gives */
    uint8_t chip;  /* sc_engine_id; PICK_NONE: the band's */
} sound_pick;
/* Carries out one of REQ_SOUND to REQ_STYLE_SOUND for a seat as it sounds now in a band on
 * `engine`. Coming round to what the style gives on the band's chip takes the pick away. Returns 0
 * when there is nothing else to pick. */
int  sound_pick_change(sound_pick *p, const sc_seat *seat, int engine, int style, int feel, int type);
/* The whole rule for a seat's sound: the band's chip, the style's sound, then the pick. */
void sound_pick_apply(const sound_pick *p, sc_seat *seat, int engine, int style, int feel);
/* The band has changed its chip: everybody goes along, whatever chip was picked for them in any
 * style. Sounds picked by hand stay. */
void sound_picks_join(sound_pick *p, int count);

/* ---- Effects ---------------------------------------------------------------------- */

/* An amount is a step, off to FX_STEPS, over the song's 0..100. An effect nobody has touched goes
 * along with the style, at the style's exact amount and not the nearest step. One set by hand
 * stays through every style, also when it is the same as the style's, until it is given back. */
#define FX_FOLLOW 0xFF
int         fx_step_of(int amount);  /* the nearest step; 0 only for 0 */
int         fx_amount_of(int step);  /* 0..100 */
const char *fx_word(int step);
/* How many of those one can hear play a chip that hardware mode does something for: who sits in the
 * band, and the player of the melody. Where no lead sits, that one is only in the engine's copy of the
 * song, so its chip is given beside the song: `melody`, FX_NO_MELODY when it is among the seats. */
#define FX_NO_MELODY (-1)
typedef enum { HARD_NONE = 0, HARD_SOME, HARD_ALL } hard_players;
int         hard_who(const sc_song *song, int melody);
/* 1 when the mode is on and everybody plays that way. */
int         hard_all(const sc_song *song, int melody);
/* Turns the switch, dir 1 on and -1 off. Returns 0 when it stands there or nobody has a use for it: it
 * then keeps what the song has, for when somebody does. */
int         hard_change(int *hardware, int who, int dir);
/* 1 when what is set for a stop of the row can be heard: no TONE in hardware mode, no switch
 * without an old chip. */
int         fx_heard(const sc_song *song, int melody, int which);
/* What the row says of a stop, true for this song: what it is, and how it is set. `set`: by hand. */
const char *fx_name(int which);
const char *fx_about(const sc_song *song, int melody, int which);
const char *fx_state(const sc_song *song, int melody, int which, int set, int style);
/* Another state was picked than is heard. */
int         fx_waits(const sc_song *want, int melody, const sc_song *heard, int melody_heard, int which);

/* What a song has now, and what its style gives it: 0..100. */
int         fx_now(const sc_song *song, int which);
int         fx_home(const sc_song *song, int which);
int         fx_value(const sc_song *song, int which); /* as the song stores it: -100..100 from the style's */
/* Carries out REQ_FX on a pick for each effect. Stops at both ends. Returns 0 when nothing
 * changed. `home` is the style's amount. */
int         fx_change(uint8_t pick[FX_COUNT], int which, int dir, int home);
/* Puts the picks into a song that has its style's own amounts. */
void        fx_apply(const uint8_t pick[FX_COUNT], sc_song *song);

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
