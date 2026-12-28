/* What every button does, on every screen: one table. The input code looks presses up in it,
 * and the hint bar, the help page and the debug readout's hints are written from it, so what
 * the screen says is what the buttons do. No drawing, no SDL, unit tested. */
#ifndef SC_BINDINGS_H
#define SC_BINDINGS_H

#include "app.h"

#define HINT_BAR_H 18 /* the hint bar at the foot of every screen, in pixels */

#include <stddef.h>

/* Where a binding holds: the screens in the order of ui_screen, then the rows of the picker
 * in the order of picker_row, then the Print page, then the Chords screen and its detail view, then
 * the song sheets, then a live print under way, and the start screen last. */
typedef enum {
    CTX_HUD = 0, CTX_DEMO, CTX_BLOOM, CTX_STAGE,
    CTX_SONG, CTX_CHIP, CTX_STYLE, CTX_FLIP, CTX_PLAYERS, CTX_EFFECTS, CTX_PRINT,
    CTX_CHORDS, CTX_DETAIL,
    CTX_SONGS, CTX_LIST, /* the sheets with the saved songs and with the progressions (song_sheet.h) */
    CTX_DELETE, CTX_NAME, /* and those with the question and with the name */
    CTX_SWITCH, /* the EFFECTS row pointing at its switch and not at an amount */
    CTX_STYLE_ONE, /* the STYLE row where there is no other feel to go to: without a style */
    CTX_PRINT_FX, /* the Print page while it is about the effect hits, which it can play */
    CTX_PRINTING, /* until its end is heard; after that any button leaves its screen */
    CTX_TITLE,
    CTX_COUNT
} binding_context;

typedef enum {
    ACT_NONE = 0,
    /* the interface's own */
    ACT_SCREEN, ACT_STAGE, ACT_HELP, ACT_SWAP_PREV, ACT_SWAP_NEXT, ACT_THEME,
    ACT_PICKER, ACT_PRINT,           /* opens this page over the Stage, or closes it */
    ACT_ROW_PREV, ACT_ROW_NEXT, ACT_PREV, ACT_NEXT, ACT_SIT_PREV, ACT_SIT_NEXT,
    ACT_SOUND, ACT_FAMILY_PREV, ACT_FAMILY_NEXT, ACT_CHIP, ACT_STYLE_SOUND,
    ACT_FX_LESS, ACT_FX_MORE, ACT_FX_STYLE,
    ACT_BUSIER, ACT_CALMER,          /* how much the band plays, on the STYLE row */
    ACT_STYLES_PREV, ACT_STYLES_NEXT, /* there too: another family of styles */
    ACT_PICTURE_PREV, ACT_PICTURE_NEXT, /* on the CHIP row: how the Stage shows the chord */
    ACT_FEEL,                        /* and the style's next feel */
    ACT_OCTAVE,                      /* works while it is held (melody.h) */
    ACT_WRITE,                       /* between the Stage and the Chords screen */
    ACT_GO_UP, ACT_GO_DOWN, ACT_GO_LEFT, ACT_GO_RIGHT, ACT_ERASE, /* on a song sheet */
    ACT_ASK_DELETE, ACT_SHEET_BACK,
    ACT_CHOOSE, ACT_PLUG_PREV, ACT_PLUG_NEXT, /* on the start screen (title_shape.h) */
    /* main.c's: they change the band, the transport or the sound output */
    ACT_FOR_MAIN,
    ACT_PLAY = ACT_FOR_MAIN, ACT_NOTE, ACT_TEMPO_UP, ACT_TEMPO_DOWN,
    ACT_LESS, ACT_MORE,              /* how much the band plays; without a style, the tone */
    ACT_STYLE_PREV, ACT_STYLE_NEXT, ACT_OUT_PREV, ACT_OUT_NEXT,
    ACT_TAKE, ACT_RICH_LESS, ACT_RICH_MORE, ACT_DRUMS, ACT_FLIP, ACT_TEST_PREV, ACT_TEST_NEXT,
    ACT_MUTE, ACT_FILL, ACT_HOME, ACT_MELODY,
    ACT_FREEZE,                      /* the melody follows the chord, or keeps the key's scale (melody.h) */
    /* the Chords screen; ui_state.gesture says which button and what was held with it */
    ACT_PLACE, ACT_SLOT, ACT_PART, ACT_BANK, ACT_DELETE, ACT_UNDO, ACT_REDO,
    ACT_DETAIL, ACT_POINT, ACT_VALUE, ACT_HALF, ACT_AUTO, ACT_COPY, ACT_COPY_PART, ACT_KEY_LINE,
    ACT_HEAR,                        /* plays the effect hits, or stops them (hear_fx.h) */
    ACT_PRINT_GO,                    /* starts the print the page shows, or stops a file print */
    ACT_PRINT_STOP,                  /* ends a live print, or leaves its last screen */
    ACT_SONG,                        /* what the SONG row points at */
    ACT_FLIP_BACK, ACT_LIST,         /* on the CHORDS row: before the flipping, and the list of all */
    ACT_SHEET_GO,                    /* what the open sheet points at */
    ACT_UNDELETE,
    ACT_BEGIN,                       /* what the start screen points at (title_shape.h) */
    ACT_QUIT                         /* shown only: main.c watches the function button itself */
} binding_action;

/* A button on its own acts when it goes down. With one of these it is another gesture. */
#define KEY_TAP  0x40 /* let go soon, with nothing else pressed (press.h) */
#define KEY_LONG 0x80 /* held alone for PRESS_LONG_US */
#define KEY_BUTTON(k) ((k) & 0x3F)

/* Any button at all: the start screen. */
#define KEY_ANY 0x3F

/* The function button, only ever shown. */
#define BTN_MENU BTN_COUNT
/* For ui_binding.hold: any one of the four directions. */
#define HOLD_DPAD (BTN_COUNT + 1)

typedef enum { ALT_NEVER = 0, ALT_PLAYING, ALT_BAND, ALT_FROZEN, ALT_HEARING, ALT_PART } binding_alt;

typedef struct ui_binding {
    uint32_t    where;   /* a bit per binding_context */
    int8_t      hold;    /* the button it is pressed with, or HOLD_DPAD; -1 = none */
    uint8_t     key;     /* app_button, perhaps with KEY_TAP or KEY_LONG */
    uint8_t     action;
    uint16_t    show;    /* buttons drawn for it, a bit each; 0 = told by the entry before */
    uint8_t     hint;    /* place in the hint bar from 1; 0 = only on the help page */
    const char *label;   /* a word or two for the hint bar */
    const char *help;    /* the help page's sentence, NULL = the label */
    uint8_t     alt;     /* binding_alt: when alt_label takes the place of label */
    const char *alt_label;
} ui_binding;

extern const ui_binding ui_bindings[];
int binding_count(void);
/* The way to the test readout is only in the table with the debug setting; off until then. */
void bindings_debug(int on);

/* The binding of a key in a context, pressed inside the hold of `with` (-1 = none). First
 * match wins; NULL when nothing is bound. */
const ui_binding *binding_find(int ctx, int key, int with);
/* What a press comes to while a live print has the screen: what CTX_PRINTING has for it, and once the
 * end has been heard (`over`) the way out, whatever the button and whatever is held. */
int binding_printing(int button, int with, int over);
/* The entry shown at place n (from 1) of the hint bar, or NULL. */
const ui_binding *binding_hint(int ctx, int n);
/* The n-th entry (from 0) that holds while `with` is held, for the hint bar meanwhile. */
const ui_binding *binding_layer(int ctx, int with, int n);
/* The i-th entry of a context that has something to show, or NULL past the last. */
const ui_binding *binding_shown(int ctx, int i);
/* band: bit 0, there is a style; bit 1, the melody's scale is frozen; bit 2, the effect hits are
 * being played; bits 3 and 4, the letter of the part the cursor is in, 1 to 3. */
#define BAND_PART(letter) ((letter) << 3)
const char *binding_label(const ui_binding *b, int playing, int band);
/* The keys in words, for the debug readout: "L1", "hold Select", "Select+Up". */
void binding_keys(const ui_binding *b, char *out, size_t cap);
/* "STAGE", "BAND, STYLE ROW"... */
const char *binding_place(int ctx);

#endif /* SC_BINDINGS_H */
