/* The progression being written: the slots, the cursor, the two banks of chords on the face
 * buttons, the colours a direction gives, and undo. No SDL, no drawing, unit tested.
 *
 * The app keeps one of these. It is the only place where the chords, the key and the mode of the
 * song live: the band is always built from it, on every screen. What a button means on the Chords
 * screen is docs/design/chord-input.md, what a chord is docs/design/chord-model.md. */
#ifndef SC_CHORD_EDIT_H
#define SC_CHORD_EDIT_H

#include "app.h"
#include "sc/sc.h"

#define CHORD_SLOTS   SC_MAX_CHORDS /* all a song can hold */
#define CHORD_ROW     8     /* slots in a row on the screen */
#define CHORD_PAGE    16    /* slots on the screen at a time; the page is the one the cursor is on */
#define CHORD_LOOP_MAX (SC_MAX_LOOP_BARS * 16) /* 16ths in the longest loop there can be */
#define CHORD_HISTORY 64    /* steps that can be undone */
#define CHORD_VOICES  8     /* most notes of an audition */

/* ---- Chords on buttons, without any song: the Stage can use these too -------------------- */

/* What a held direction makes of a chord. */
typedef enum {
    COLOUR_NONE = 0, COLOUR_SEVENTH, COLOUR_SUS, COLOUR_NINTH, COLOUR_LEAD, COLOUR_COUNT
} chord_colour;
int  chord_colour_of(int button);          /* Up, Down, Left, Right; anything else gives none */

typedef struct chord_key { uint8_t root, mode; } chord_key;

/* The chord of a face button: bank 0 or 1, borrowed 1 for the one from the parallel mode. Returns
 * 0 when there is none (the eighth slot has no other side, and some chords are the same there). */
int  chord_on_face(chord_key key, int bank, int button, int borrowed, int colour, sc_slot *out);
int  chord_parallel_mode(int mode);        /* where borrowed chords come from */
sc_chord chord_make(const sc_slot *f);
/* The symbol; limit is SC_SYMBOL_FULL or SC_SYMBOL_GRID. */
void chord_name(chord_key key, const sc_slot *f, int limit, char out[SC_SYMBOL_MAX]);
void chord_key_name(chord_key key, char out[SC_SYMBOL_MAX]); /* "C", "F#" */
const char *chord_mode_name(int mode);     /* "MAJOR" */
/* The name of the chord a dominant wants to go to: a fifth down, as the key has it. */
void chord_target_name(chord_key key, const sc_slot *f, char out[SC_SYMBOL_MAX]);
/* The notes of an audition: the chord from its root up around the middle of the keyboard, with
 * what a player of this richness adds, and a slash bass below. Returns how many. */
int  chord_voicing(const sc_harmony_frame *f, int richness, uint8_t out[CHORD_VOICES]);

/* ---- The progression --------------------------------------------------------------------- */

/* How a slot was before the first step on each part, so that a round of steps ends there. */
typedef struct chord_memory {
    uint8_t sus[4], power[4], ninth[4], lead[4];
    uint8_t has;            /* a bit per part */
} chord_memory;

/* Where chords can come from besides the built-in progressions, 0, 1, 2... for the general ones and
 * SC_STYLE_PROG_FIRST up for those of the styles: the demo's, and none at all, to write one's own. */
enum { CHORD_SOURCE_EMPTY = -2, CHORD_SOURCE_DEMO = -1 };

/* What undo puts back, and all that a saved song would have to hold of it (without `was`). */
typedef struct chord_song {
    sc_chord     chord[CHORD_SLOTS];
    chord_memory was[CHORD_SLOTS];
    uint8_t      count;     /* the loop ends with the last filled slot; 0 = nothing yet */
    uint8_t      key_root, key_mode;
    int16_t      source;    /* built-in progression it began as, or one of the two above */
} chord_song;

/* Columns of the detail view. */
typedef enum {
    COL_ROOT = 0, COL_TRIAD, COL_SEVENTH, COL_TENSION, COL_FIFTH, COL_BASS, COL_LENGTH, COL_PART, COL_COUNT
} chord_column;
/* And of the key line above it. BARS is the length of the whole loop: a step doubles or halves it. FORM makes
 * a loop a verse and a chorus and the like (chord_form_step). */
typedef enum { KEY_ROOT = 0, KEY_MODE, KEY_BARS, KEY_FORM, CHORD_KEY_COLS } chord_key_column;

typedef struct chord_step {
    chord_song song;        /* before the edit; once undone, after it */
    int8_t     slot;        /* where it happened, -1 = the whole song */
    uint8_t    advance;     /* the arrow it left behind */
    uint8_t    whole;       /* another progression took the place of this one */
    uint8_t    by;          /* and what brought it: a style, or flipping */
    int8_t     feel_style;  /* the picked progression changed the band's feel in this style, */
    uint8_t    feel_from, feel_to; /* from this one to that; feel_style -1 = it did not */
    float      tempo_from, tempo_to; /* and the tempo with it (feel_tempo.h); 0 = not looked at */
} chord_step;

typedef struct chord_edit {
    chord_song now;
    int        cursor;      /* 0..count, at most the last slot */
    int        advance;     /* the arrow: the next chord goes in the slot after the cursor */
    int        bank;        /* bank the face buttons have without L2 */
    int        detail;      /* the detail view is open */
    int        column;      /* in it */
    int        on_key;      /* its cursor is on the key line, not on a slot */

    /* the last chord placed, while a direction may still colour it */
    int        last_button, last_bank;
    int        last_written; /* it is in a slot; 0 = the loop was full, or nothing was placed */

    chord_step step[CHORD_HISTORY];
    int        head, undos, redos;
    int        merge;       /* what the last step changed, so that the same again joins it */
} chord_edit;

typedef enum {
    CHORD_NOTHING = 0,      /* no change here: dimmed on the screen */
    CHORD_DONE,
    CHORD_FULL,             /* the loop is full; a placed chord is still given out, to be heard */
    CHORD_NO_SLOT,          /* the cursor is on the empty slot */
    CHORD_LONG,             /* the loop would get longer than 32 bars; as with CHORD_FULL */
    CHORD_ODD,              /* a chord has no exact half: chord_edit_odd() says which */
    CHORD_MANY,             /* it would take more than 32 chords */
    CHORD_NOT_BARS,         /* a form needs a loop of whole bars, */
    CHORD_SHORT,            /* and parts of two or more */
    CHORD_OFF_BAR,          /* a part starts on a bar line, and this chord does not */
    CHORD_PARTS,            /* there are eight parts already */
    CHORD_NO_FORM,          /* there are no parts to copy */
    CHORD_ONLY,             /* no other part has this letter */
    CHORD_ALIKE             /* and those that have it are the same already */
} chord_result;

/* Starts with the demo's chords and nothing to undo. */
void chord_edit_init(chord_edit *e);
/* Takes over a song's chords, key and mode, for one that was opened: nothing to undo. */
void chord_edit_open(chord_edit *e, const sc_song *song, int source);
chord_key chord_edit_key(const chord_edit *e);
/* Puts the chords, their number, the key and the mode into a song. Compile it afterwards. */
void chord_edit_apply(const chord_edit *e, sc_song *song);
/* The slot under the cursor, or -1 on the empty one. */
int  chord_edit_slot(const chord_edit *e);
/* The slot the next chord goes into; CHORD_SLOTS = the loop is full. */
int  chord_edit_target(const chord_edit *e);
int  chord_edit_bars16(const chord_edit *e); /* length of the loop in 16ths, 0 = nothing yet */
/* Whether another chord can be placed: CHORD_DONE, CHORD_FULL or CHORD_LONG. A new one is as long as
 * the one before it, the first is a bar. */
chord_result chord_edit_room(const chord_edit *e);
int  chord_edit_odd(const chord_edit *e);    /* the first chord with an odd number of 16ths, or -1 */
/* The length of a loop as the engine plays it: at most 32 bars, and a bar when no chord has any. */
int  chord_loop_16ths(const sc_chord *chords, int count);
/* Exact, however odd: "4 bars", "1 bar 2 beats", "3 beats", "2 bars 3/8" (of a bar). */
void bars_text(int sixteenths, char *out, size_t cap);
/* The same for one chord, short: "1/16", "1 beat", "1/2 bar", "6 beats", "2 bars", "19/16". */
void length_text(int sixteenths, char *out, size_t cap);
/* And for a corner: "" for a bar, else as a part of one or a multiple: "1/4", "3/8", "x2". */
void length_mark(int sixteenths, char *out, size_t cap);
void text_caps(char *s);
/* The letters of a form, "AABA"; "" when the chords have none. */
void form_letters(const sc_chord *chords, int count, char out[SC_MAX_SECTIONS + 1]);
/* How long chords are, after their form if they have one: "AABA 32 bars", or in a narrow column "AABA 32". */
void form_text(const sc_chord *chords, int count, int narrow, char *out, size_t cap);
/* Where the chord sounding in the heard song, its number `slot`, is in the progression now: an edit
 * is heard only later. -1 = it is gone, or nothing sounds. */
int  chord_edit_sounding(const chord_edit *e, const sc_song *heard, int slot);

/* Places the chord of a face button. bank: the one to take it from. `heard` gets the chord, also
 * when the loop is full. */
chord_result chord_place(chord_edit *e, int button, int bank, int borrowed, int colour, sc_chord *heard);
/* A direction that came a moment after the button: the chord just placed takes its colour, as part
 * of the same step. */
chord_result chord_recolour(chord_edit *e, int colour, sc_chord *heard);
/* Moves the cursor by a direction: a slot, or a row up or down, on to the other page too. */
void chord_move(chord_edit *e, int button);
/* The next choice of one part of the chord under the cursor. */
chord_result chord_part(chord_edit *e, int colour);
/* What that would make of it, without doing it. 0 = no change. */
int  chord_part_offer(const chord_edit *e, int colour, sc_slot *out);
chord_result chord_delete(chord_edit *e);
int  chord_undo(chord_edit *e);             /* 0 = nothing to undo */
int  chord_redo(chord_edit *e);
/* Whether the next undo (or redo) swaps the whole progression, not a part of it. */
int  chord_step_whole(const chord_edit *e, int redo);
/* A progression that is picked brings the band's feel along (band_state.h), so the way back has it too.
 * _mark: right after a pick, the feel before and after it, also when they are the same; a run of flips has
 * one before. chord_step_feel: the feel the next undo (or redo) leads to, for a band in this style and feel;
 * asked before it is done. A feel that was changed by hand since stays. */
void chord_step_feel_mark(chord_edit *e, int style, int from, int to);
int  chord_step_feel(const chord_edit *e, int redo, int style, int feel);
/* The same for the tempo, right after chord_step_feel_mark(). */
void chord_step_tempo_mark(chord_edit *e, float from, float to);
/* The step the next undo (or redo) takes, NULL = there is none. */
chord_step *chord_step_next(chord_edit *e, int redo);
void chord_lock(chord_edit *e);             /* the other bank from now on; not an edit */
/* A built-in progression, or one of the two CHORD_SOURCEs, in place of what is there. The key stays,
 * the mode is the progression's. Leafing through several is one step to undo. */
void chord_load(chord_edit *e, int source);
/* The same with a key, for what a style brings along: leafing through styles is one step to undo, also
 * when the cursor moves in between, and not the same one as a progression that is picked afterwards. */
void chord_load_with_style(chord_edit *e, int source, int key_root);
/* The same for flipping through a style's own (chord_flip.h): a run of flips is one step, also when the
 * cursor moves in between. _own puts back chords that were kept; both leave the key as it is. */
void chord_flip_load(chord_edit *e, int source);
void chord_flip_own(chord_edit *e, const chord_song *own);
/* The chords from before the run, when nothing was changed since. 0 = there was none. */
int  chord_flip_back(chord_edit *e);
int  chord_flipped(const chord_edit *e); /* whether that would do anything */
/* The same with the chords of another song: with their lengths, pushes and pinned tops, and its mode. */
void chord_take(chord_edit *e, const sc_chord *chords, int count, int mode);
/* The chords of a progression, or of one of the two CHORD_SOURCEs, on their own. */
void chord_song_of(chord_song *s, int source);
/* 1 while the chords are still those they began as. */
int  chord_edit_as_loaded(const chord_edit *e);
/* The number of an id, of either list; CHORD_SOURCE_DEMO = there is none. */
int  chord_source_find(const char *id);
const char *chord_source_name(int source);
/* Its chords as symbols in a key, "C Am F G"; those that do not fit are left out. */
void chord_source_text(chord_key key, int source, char *out, size_t cap);
int  chord_source_16ths(int source); /* how long it is */
int  chord_source_mode(int source);
/* The same for any chords. */
void chord_symbols(chord_key key, const sc_chord *chords, int count, char *out, size_t cap);

/* The detail view. */
void chord_detail_toggle(chord_edit *e);
void chord_detail_move(chord_edit *e, int button);
void chord_detail_key(chord_edit *e);       /* to the key line and back */
chord_result chord_detail_change(chord_edit *e, int dir);
chord_result chord_detail_reset(chord_edit *e); /* the key line has nothing to go back to */
chord_result chord_detail_half(chord_edit *e, int dir); /* the whole chord a half step up or down */
chord_result chord_detail_copy(chord_edit *e);
/* The part under the cursor in place of every other with its letter: chords, lengths, pushes and top notes. */
chord_result chord_part_copy(chord_edit *e);
/* The letter that would do, 1 to 3; 0 = nothing to copy to. */
int  chord_part_letter(const chord_edit *e);
/* Why marks that are there are no form, for a message: "PARTS NEED 2 BARS OR MORE". "" when they are one, or
 * when there are none, or only the first chord's yet. */
void chord_form_fault(const chord_edit *e, char *out, size_t cap);
/* The text of a cell. row < 0: the key line. */
void chord_detail_text(const chord_edit *e, int row, int column, char *out, size_t cap);
const char *chord_column_name(int row, int column);

#endif /* SC_CHORD_EDIT_H */
