/* The binding table and its lookups. See bindings.h. No SDL. */
#include "bindings.h"
#include "fx_shape.h"

#include <string.h>

#define B(b)    (1u << (b))
#define UPDOWN  (B(BTN_UP) | B(BTN_DOWN))
#define SIDES   (B(BTN_LEFT) | B(BTN_RIGHT))
#define DPAD    (UPDOWN | SIDES)
#define FACES   (B(BTN_NORTH) | B(BTN_EAST) | B(BTN_SOUTH) | B(BTN_WEST))

#define HUD     B(CTX_HUD)
#define DEMO    B(CTX_DEMO)
#define BLOOM   B(CTX_BLOOM)
#define STAGE   B(CTX_STAGE)
#define SONG    B(CTX_SONG)
#define CHIP    B(CTX_CHIP)
#define FEELS   B(CTX_STYLE)
#define STYLE   (FEELS | B(CTX_STYLE_ONE))
#define FLIP    B(CTX_FLIP) /* the band page's CHORDS row */
#define PLAYERS B(CTX_PLAYERS)
#define AMOUNT  B(CTX_EFFECTS)
#define SWITCH  B(CTX_SWITCH)
#define EFFECTS (AMOUNT | SWITCH)
#define PRINTFX B(CTX_PRINT_FX)
#define PRINT   (B(CTX_PRINT) | PRINTFX)
#define CHORDS  B(CTX_CHORDS)
#define DETAIL  B(CTX_DETAIL)
#define WRITE   (CHORDS | DETAIL)
#define SONGS   B(CTX_SONGS)
#define LIST    B(CTX_LIST)
#define DELETE  B(CTX_DELETE)
#define NAME    B(CTX_NAME)
#define SHEETS  (SONGS | LIST | DELETE | NAME)
#define PRINTING B(CTX_PRINTING)
#define TITLE   B(CTX_TITLE)
#define PICKER  (SONG | CHIP | STYLE | FLIP | PLAYERS | EFFECTS)
#define LIVE    (STAGE | PICKER)
#define PLAYED  (LIVE | WRITE) /* the band can be played along with */
#define PAGES   (PICKER | PRINT)
#define ART     (DEMO | BLOOM)
#define ALL     (HUD | ART | LIVE | PRINT)
#define EVERY   (ALL | WRITE | SHEETS)

#define TAP(b)  (KEY_TAP | (b))
#define LONG(b) (KEY_LONG | (b))
#define SAME    0, 0, NULL, NULL, 0, NULL /* told by the entry before */

/* The help page gives a sentence two lines of about 17 letters. */
const ui_binding ui_bindings[] = {
    /* the door between the band and its chords, first on the Stage's help page and in its hint bar */
    { STAGE, BTN_SELECT, BTN_R1, ACT_WRITE, B(BTN_R1), 1, "chords", "Write your own chords", 0, NULL },
    { CHORDS, BTN_SELECT, BTN_R1, ACT_WRITE, B(BTN_R1), 1, "stage", "Back to the Stage", 0, NULL },
    { DETAIL, BTN_SELECT, BTN_R1, ACT_WRITE, B(BTN_R1), 0, "stage", "Back to the Stage", 0, NULL },

    /* the two shoulders, tapped: the band page and the Print page */
    { STAGE, -1, TAP(BTN_L1), ACT_PICKER, B(BTN_L1), 2, "band",
      "Sounds, style and players", 0, NULL },
    { PRINT | WRITE, -1, TAP(BTN_L1), ACT_PICKER, B(BTN_L1), 9, "band",
      "Sounds, style and players", 0, NULL },

    /* the pages */
    { PAGES,  -1, BTN_UP,   ACT_ROW_PREV, UPDOWN, 1, "row", "Go to another row", 0, NULL },
    { PAGES,  -1, BTN_DOWN, ACT_ROW_NEXT, SAME },
    { SONG,   -1, BTN_LEFT,  ACT_PREV, SIDES, 3, "choose", "Choose what to do", 0, NULL },
    { SONG,   -1, BTN_SOUTH, ACT_SONG, B(BTN_SOUTH), 4, "do it", "Do what is chosen", 0, NULL },
    { CHIP,   -1, BTN_LEFT,  ACT_PREV, SIDES, 3, "swap chip",
      "Swap the chip; sounds go along", 0, NULL },
    { CHIP,   -1, BTN_SOUTH, ACT_PICTURE_NEXT, B(BTN_SOUTH) | B(BTN_NORTH), 4, "picture",
      "Flower, gate or ledges", 0, NULL },
    { CHIP,   -1, BTN_NORTH, ACT_PICTURE_PREV, SAME },
    { STYLE,  -1, BTN_LEFT,  ACT_PREV, SIDES, 3, "style",
      "Flip styles and their sounds", 0, NULL },
    { STYLE,  -1, BTN_SOUTH, ACT_BUSIER, B(BTN_SOUTH) | B(BTN_NORTH), 4, "how busy", /* as the effects' */
      "Busier (lower), calmer (upper)", 0, NULL },
    { STYLE,  -1, BTN_NORTH, ACT_CALMER, SAME },
    { FEELS,  -1, BTN_WEST, ACT_FEEL, B(BTN_WEST), 6, "feel", "Next feel, same chords", 0, NULL },
    { STYLE,  -1, BTN_L2, ACT_STYLES_PREV, B(BTN_L2) | B(BTN_R2), 5, "family", "Another family of styles", 0, NULL },
    { STYLE,  -1, BTN_R2, ACT_STYLES_NEXT, SAME },
    { FLIP,   -1, BTN_LEFT,  ACT_PREV, SIDES, 3, "flip",
      "Flip chords; the feel follows", 0, NULL },
    { FLIP,   -1, BTN_SOUTH, ACT_LIST, B(BTN_SOUTH), 4, "all chords", "The list of all chords", 0, NULL },
    { FLIP,   -1, BTN_NORTH, ACT_WRITE, B(BTN_NORTH), 5, "write", "Write your own chords", 0, NULL },
    { FLIP,   -1, BTN_WEST,  ACT_FLIP_BACK, B(BTN_WEST), 6, "back", "Chords and feel from before", 0, NULL },
    { PLAYERS, -1, BTN_LEFT, ACT_PREV, SIDES, 3, "chair", "Pick a chair", 0, NULL },
    { EFFECTS, -1, BTN_LEFT, ACT_PREV, SIDES, 3, "effect", "Pick an effect", 0, NULL },
    { PRINT,  -1, BTN_LEFT,  ACT_PREV, SIDES, 3, "change", "Change this row", 0, NULL },
    { PAGES,  -1, BTN_RIGHT, ACT_NEXT, SAME },
    { PLAYERS, -1, BTN_SOUTH, ACT_SIT_NEXT, B(BTN_SOUTH) | B(BTN_NORTH), 4, "who",
      "Who sits there, or nobody", 0, NULL },
    { PLAYERS, -1, BTN_NORTH, ACT_SIT_PREV, SAME },
    { PLAYERS, -1, BTN_WEST, ACT_SOUND, B(BTN_WEST), 5, "sound",
      "Next sound; hold to go on", 0, NULL },
    /* L2 may be about to be held for the chip, so it steps when it is let go; R2 has nothing to wait for */
    { PLAYERS, -1, TAP(BTN_L2), ACT_FAMILY_PREV, B(BTN_L2) | B(BTN_R2), 6, "family", "Another family of sounds", 0, NULL },
    { PLAYERS, -1, BTN_R2, ACT_FAMILY_NEXT, SAME },
    { PLAYERS, -1, LONG(BTN_L2), ACT_CHIP, B(BTN_L2), 13, "chip",
      "Another chip for this player", 0, NULL },
    { PLAYERS, BTN_SELECT, BTN_WEST, ACT_STYLE_SOUND, B(BTN_WEST), 0, "back",
      "Style's sound, band's chip", 0, NULL },
    { AMOUNT, -1, BTN_SOUTH, ACT_FX_MORE, B(BTN_SOUTH) | B(BTN_NORTH), 4, "amount",
      "More (lower), less (upper)", 0, NULL },
    { AMOUNT, -1, BTN_NORTH, ACT_FX_LESS, SAME },
    { SWITCH, -1, BTN_SOUTH, ACT_FX_MORE, B(BTN_SOUTH) | B(BTN_NORTH), 4, "on, off",
      "On (lower), off (upper)", 0, NULL },
    { SWITCH, -1, BTN_NORTH, ACT_FX_LESS, SAME },
    { AMOUNT, -1, BTN_WEST, ACT_FX_STYLE, B(BTN_WEST), 5, "style's",
      "As the style has it", 0, NULL },
    { PRINT,  -1, BTN_SOUTH, ACT_PRINT_GO, B(BTN_SOUTH), 4, "print", "Start the print", 0, NULL },
    { PRINTFX, -1, BTN_WEST, ACT_HEAR, B(BTN_WEST), 5, "hear", "Hear the effects, or stop", ALT_HEARING, "stop" },
    { PRINT,  -1, TAP(BTN_R1), ACT_PRINT, B(BTN_R1), 6, "close", "Close this page", 0, NULL },
    /* a live print has the output: Start ends it, R1 plays over it (below), the rest does nothing */
    { PRINTING, -1, BTN_START, ACT_PRINT_STOP, B(BTN_START), 1, "stop", "Stop the print", 0, NULL },
    { PRINTING, BTN_R1, BTN_START, ACT_PRINT_STOP, SAME },
    { PRINTING, BTN_L1, BTN_START, ACT_PRINT_STOP, SAME },
    { PICKER & ~(PLAYERS | STYLE), -1, TAP(BTN_L1), ACT_PICKER, B(BTN_L1), 7, "close", "Close this page", 0, NULL },
    /* these rows have most to say: at 640 there is room for one of the two, and help tells the way out */
    { PLAYERS | STYLE, -1, TAP(BTN_L1), ACT_PICKER, B(BTN_L1), 9, "close", "Close this page", 0, NULL },
    { PICKER, BTN_SELECT, BTN_R1, ACT_WRITE, B(BTN_R1), 0, "chords", "Write your own chords", 0, NULL },
    { PRINT,  -1, BTN_EAST, ACT_PRINT, B(BTN_EAST), 0, "close", "Close this page", 0, NULL },
    { PICKER, -1, BTN_EAST, ACT_PICKER, B(BTN_EAST), 0, "close", "Close this page", 0, NULL },

    /* the song sheets */
    { SONGS | LIST, -1, BTN_UP,   ACT_GO_UP, UPDOWN, 1, "choose", "Go through the list", 0, NULL },
    { SONGS | LIST, -1, BTN_DOWN, ACT_GO_DOWN, SAME },
    { SONGS, -1, BTN_LEFT, ACT_GO_LEFT, SIDES, 0, "page", "A page up or down", 0, NULL },
    { LIST, -1, BTN_LEFT, ACT_GO_LEFT, SIDES, 2, "group", "To the next group", 0, NULL },
    { SONGS | LIST, -1, BTN_RIGHT, ACT_GO_RIGHT, SAME },
    { SONGS, -1, BTN_SOUTH, ACT_SHEET_GO, B(BTN_SOUTH), 3, "open", "Open this song", 0, NULL },
    { SONGS, -1, BTN_WEST, ACT_ASK_DELETE, B(BTN_WEST), 4, "delete", "Delete it; asks first", 0, NULL },
    { SONGS, -1, BTN_R2, ACT_UNDELETE, B(BTN_R2), 5, "undelete", "Last deleted song back", 0, NULL },
    { LIST, -1, BTN_SOUTH, ACT_SHEET_GO, B(BTN_SOUTH), 3, "use", "Play these chords", 0, NULL },
    { LIST, -1, BTN_R2, ACT_UNDO, B(BTN_R2), 5, "undo", "Your chords from before", 0, NULL },
    { DELETE, -1, BTN_SOUTH, ACT_SHEET_GO, B(BTN_SOUTH), 1, "delete", "Delete the song", 0, NULL },
    { DELETE, -1, BTN_EAST, ACT_SHEET_BACK, B(BTN_EAST), 2, "keep it", "Keep the song", 0, NULL },
    { NAME, -1, BTN_UP,   ACT_GO_UP, UPDOWN, 1, "letter", "Another letter; hold to go on", 0, NULL },
    { NAME, -1, BTN_DOWN, ACT_GO_DOWN, SAME },
    { NAME, -1, BTN_LEFT, ACT_GO_LEFT, SIDES, 2, "go along", "Next letter or the one before", 0, NULL },
    { NAME, -1, BTN_RIGHT, ACT_GO_RIGHT, SAME },
    { NAME, -1, BTN_WEST, ACT_ERASE, B(BTN_WEST), 3, "take out", "Take this letter out", 0, NULL },
    { NAME, -1, BTN_SOUTH, ACT_SHEET_GO, B(BTN_SOUTH), 4, "done", "Keep this name", 0, NULL },
    { NAME, -1, BTN_EAST, ACT_SHEET_BACK, B(BTN_EAST), 5, "leave", "Leave the name as it was", 0, NULL },
    { SONGS | LIST, -1, BTN_EAST, ACT_SHEET_BACK, B(BTN_EAST), 6, "back", "Close this list", 0, NULL },

    /* writing chords (chord_keys.h tells the presses apart) */
    { CHORDS, -1, BTN_SOUTH, ACT_PLACE, FACES, 0, "chord", "Put this chord in", 0, NULL },
    { CHORDS, -1, BTN_WEST,  ACT_PLACE, SAME },
    { CHORDS, -1, BTN_NORTH, ACT_PLACE, SAME },
    { CHORDS, -1, BTN_EAST,  ACT_PLACE, SAME },
    /* late in the bar: the screen itself says HOLD: COLOUR over the directions */
    { CHORDS, HOLD_DPAD, BTN_SOUTH, ACT_PLACE, FACES, 16, "colour", "With 7th, sus, 9th or dominant", 0, NULL },
    { CHORDS, HOLD_DPAD, BTN_WEST,  ACT_PLACE, SAME },
    { CHORDS, HOLD_DPAD, BTN_NORTH, ACT_PLACE, SAME },
    { CHORDS, HOLD_DPAD, BTN_EAST,  ACT_PLACE, SAME },
    { CHORDS, -1, TAP(BTN_LEFT),  ACT_SLOT, DPAD, 2, "slot", "Go to another slot", 0, NULL },
    { CHORDS, -1, TAP(BTN_RIGHT), ACT_SLOT, SAME },
    { CHORDS, -1, TAP(BTN_UP),    ACT_SLOT, SAME },
    { CHORDS, -1, TAP(BTN_DOWN),  ACT_SLOT, SAME },
    { CHORDS, -1, TAP(BTN_L2), ACT_BANK, B(BTN_L2), 3, "bank", "Swap the chord bank", 0, NULL },
    { CHORDS, BTN_L2, BTN_UP,    ACT_PART, DPAD | FACES, 4, "edit",
      "Other bank, or change chord", 0, NULL },
    { CHORDS, BTN_L2, BTN_DOWN,  ACT_PART, SAME },
    { CHORDS, BTN_L2, BTN_LEFT,  ACT_PART, SAME },
    { CHORDS, BTN_L2, BTN_RIGHT, ACT_PART, SAME },
    { CHORDS, BTN_L2, BTN_SOUTH, ACT_PLACE, SAME },
    { CHORDS, BTN_L2, BTN_WEST,  ACT_PLACE, SAME },
    { CHORDS, BTN_L2, BTN_NORTH, ACT_PLACE, SAME },
    { CHORDS, BTN_L2, BTN_EAST,  ACT_PLACE, SAME },
    { CHORDS, BTN_SELECT, BTN_SOUTH, ACT_PLACE, FACES, 0, "borrow", "Chord of the parallel key", 0, NULL },
    { CHORDS, BTN_SELECT, BTN_WEST,  ACT_PLACE, SAME },
    { CHORDS, BTN_SELECT, BTN_NORTH, ACT_PLACE, SAME },
    { CHORDS, BTN_SELECT, BTN_EAST,  ACT_PLACE, SAME },

    /* its detail view: every part of a chord, the key and the mode */
    { DETAIL, -1, BTN_UP,    ACT_POINT, DPAD, 1, "go", "Go to a chord and a part of it", 0, NULL },
    { DETAIL, -1, BTN_DOWN,  ACT_POINT, SAME },
    { DETAIL, -1, BTN_LEFT,  ACT_POINT, SAME },
    { DETAIL, -1, BTN_RIGHT, ACT_POINT, SAME },
    { DETAIL, BTN_SOUTH, BTN_UP,   ACT_VALUE, UPDOWN, 2, "+D-pad value", "Change it; BARS: x2 or half", 0, NULL },
    { DETAIL, BTN_SOUTH, BTN_DOWN, ACT_VALUE, SAME },
    { DETAIL, BTN_WEST, BTN_UP,   ACT_HALF, UPDOWN, 0, "half step", "Whole chord a half step", 0, NULL },
    { DETAIL, BTN_WEST, BTN_DOWN, ACT_HALF, SAME },
    { DETAIL, -1, BTN_EAST,  ACT_AUTO, B(BTN_EAST), 5, "auto", "Back to automatic", 0, NULL },
    { DETAIL, -1, BTN_NORTH, ACT_COPY, B(BTN_NORTH), 8, "copy", "Double this chord", 0, NULL },
    { DETAIL, BTN_SELECT, BTN_NORTH, ACT_COPY_PART, B(BTN_NORTH), 0, "all alike", "Every A like this one (or B, C)",
      ALT_PART, NULL }, /* "all A": the letter is the cursor's */
    { DETAIL, -1, TAP(BTN_L2), ACT_KEY_LINE, B(BTN_L2), 3, "key", "Key, mode, bars and form", 0, NULL },

    { WRITE, -1, BTN_R2, ACT_UNDO, B(BTN_R2), 7, "undo", "Undo", 0, NULL },
    { WRITE, BTN_SELECT, BTN_R2, ACT_REDO, B(BTN_R2), 0, "redo", "Redo", 0, NULL },
    { WRITE, BTN_L2, BTN_R2, ACT_DELETE, B(BTN_R2), 0, "delete", "Take this chord out", 0, NULL },
    { CHORDS, -1, TAP(BTN_SELECT), ACT_DETAIL, B(BTN_SELECT), 8, "detail", "Every part; key and mode", 0, NULL },
    { DETAIL, -1, TAP(BTN_SELECT), ACT_DETAIL, B(BTN_SELECT), 6, "back", "Back to the chords", 0, NULL },

    /* the same on the Stage and on the band page: who is heard, and the melody. At 640 the Stage's
     * bar has no room for these two beside the chords; the band page's names mute, and both are on the help page. */
    { PLAYED & ~STAGE, BTN_L1, BTN_UP, ACT_MUTE, DPAD | FACES, 10, "mute",
      "Mute a player", 0, NULL },
    { STAGE, BTN_L1, BTN_UP,     ACT_MUTE, DPAD | FACES, 17, "mute", "Mute a player", 0, NULL },
    { PLAYED, BTN_L1, BTN_DOWN,  ACT_MUTE, SAME },
    { PLAYED, BTN_L1, BTN_LEFT,  ACT_MUTE, SAME },
    { PLAYED, BTN_L1, BTN_RIGHT, ACT_MUTE, SAME },
    { PLAYED, BTN_L1, BTN_NORTH, ACT_MUTE, SAME },
    { PLAYED, BTN_L1, BTN_EAST,  ACT_MUTE, SAME },
    { PLAYED, BTN_L1, BTN_SOUTH, ACT_MUTE, SAME },
    { PLAYED, BTN_L1, BTN_WEST,  ACT_MUTE, SAME },
    { PLAYED, BTN_L1, BTN_START, ACT_PLAY, SAME },
    { STAGE, BTN_L1, BTN_R2, ACT_FILL, SAME },
    { PLAYED, -1, TAP(BTN_R1), ACT_PRINT, B(BTN_R1), 11, "print",
      "Print page: record the loop", 0, NULL },
    { PLAYED | PRINTING, BTN_R1, BTN_DOWN,  ACT_MELODY, DPAD | FACES, 12, "melody",
      "Melody: eight notes that fit", 0, NULL },
    { PLAYED | PRINTING, BTN_R1, BTN_LEFT,  ACT_MELODY, SAME },
    { PLAYED | PRINTING, BTN_R1, BTN_UP,    ACT_MELODY, SAME },
    { PLAYED | PRINTING, BTN_R1, BTN_RIGHT, ACT_MELODY, SAME },
    { PLAYED | PRINTING, BTN_R1, BTN_SOUTH, ACT_MELODY, SAME },
    { PLAYED | PRINTING, BTN_R1, BTN_WEST,  ACT_MELODY, SAME },
    { PLAYED | PRINTING, BTN_R1, BTN_NORTH, ACT_MELODY, SAME },
    { PLAYED | PRINTING, BTN_R1, BTN_EAST,  ACT_MELODY, SAME },
    { PLAYED, BTN_R1, BTN_START, ACT_PLAY, SAME },
    { STAGE | WRITE, BTN_R1, BTN_R2, ACT_FILL, SAME },
    { PLAYED | PRINTING, BTN_R1, BTN_L2, ACT_OCTAVE, B(BTN_L1) | B(BTN_L2), 0, "octave",
      "Melody up (L1) or down (L2)", 0, NULL },
    { PLAYED | PRINTING, BTN_R1, BTN_L1, ACT_OCTAVE, SAME },
    { PLAYED | PRINTING, BTN_R1, BTN_SELECT, ACT_FREEZE, B(BTN_SELECT), 0, "freeze scale",
      "Freeze melody to the key", ALT_FROZEN, "follow chord" },
    /* the fill is the Stage's; the band page has none, whatever is held. Where chords are written R2 has
     * something else to do, so there it is under the shoulders */
    { STAGE, -1, BTN_R2, ACT_FILL, B(BTN_R2), 14, "fill", "Drum fill; hold for more", 0, NULL },
    { WRITE, BTN_L1, BTN_R2, ACT_FILL, B(BTN_R2), 0, "fill", "Drum fill; hold for more", 0, NULL },

    { PAGES, -1, LONG(BTN_SELECT), ACT_HELP, B(BTN_SELECT), 8, "help", "This page", 0, NULL },
    { HUD | ART | STAGE | WRITE | SHEETS, -1, LONG(BTN_SELECT), ACT_HELP, B(BTN_SELECT), 13, "help", "This page",
      0, NULL },
    { EVERY, -1, BTN_START, ACT_PLAY, B(BTN_START), 15, "play", "Play or stop", ALT_PLAYING, "stop" },

    /* bare buttons outside the pages */
    { HUD | ART | STAGE, -1, BTN_SOUTH, ACT_NOTE, FACES, 0, "notes",
      "Play notes of the first chord", 0, NULL },
    { HUD | ART | STAGE, -1, BTN_WEST,  ACT_NOTE, SAME },
    { HUD | ART | STAGE, -1, BTN_NORTH, ACT_NOTE, SAME },
    { HUD | ART | STAGE, -1, BTN_EAST,  ACT_NOTE, SAME },
    { HUD | BLOOM | STAGE, -1, BTN_UP,   ACT_TEMPO_UP, UPDOWN, 0, "tempo", "Tempo by 1; hold to run", 0, NULL },
    { HUD | BLOOM | STAGE, -1, BTN_DOWN, ACT_TEMPO_DOWN, SAME },
    { HUD | BLOOM | STAGE, -1, BTN_LEFT,  ACT_LESS, SIDES, 0, "tone",
      "How busy (or the tone)", ALT_BAND, "how busy" },
    { HUD | BLOOM | STAGE, -1, BTN_RIGHT, ACT_MORE, SAME },

    { DEMO, BTN_SELECT, BTN_UP,   ACT_THEME, UPDOWN, 0, "theme", "Light or dark", 0, NULL },
    { DEMO, BTN_SELECT, BTN_DOWN, ACT_THEME, SAME },
    { ART, -1, BTN_L1, ACT_SWAP_PREV, B(BTN_L1) | B(BTN_R1), 1, "swap", "Swap the cartridge", 0, NULL },
    { ART, -1, BTN_R1, ACT_SWAP_NEXT, SAME },
    { ART, -1, TAP(BTN_SELECT), ACT_STAGE, B(BTN_SELECT), 16, "Stage", "Go to the Stage", 0, NULL },
    { HUD, BTN_SELECT, BTN_L1, ACT_TEST_PREV, B(BTN_L1) | B(BTN_R1), 0, "test tone",
      "Test tone or the band", 0, NULL },
    { HUD, BTN_SELECT, BTN_R1, ACT_TEST_NEXT, SAME },
    { HUD, -1, BTN_L1, ACT_STYLE_PREV, B(BTN_L1) | B(BTN_R1), 1, "style",
      "The band's style", 0, NULL },
    { HUD, -1, BTN_R1, ACT_STYLE_NEXT, SAME },
    { HUD, -1, BTN_L2, ACT_OUT_PREV, B(BTN_L2) | B(BTN_R2), 2, "output",
      "The sound output", 0, NULL },
    { HUD, -1, BTN_R2, ACT_OUT_NEXT, SAME },

    { PLAYED, BTN_SELECT, BTN_L1, ACT_HOME, B(BTN_L1), 0, "all in",
      "Everyone back in, no fill", 0, NULL },
    { EVERY, BTN_SELECT, BTN_START, ACT_TAKE, B(BTN_START), 0, "new take",
      "New take of the same chords", 0, NULL },
    { HUD | STAGE, BTN_SELECT, BTN_LEFT,  ACT_RICH_LESS, SIDES, 0, "richness",
      "Plainer or richer chords", 0, NULL },
    { HUD | STAGE, BTN_SELECT, BTN_RIGHT, ACT_RICH_MORE, SAME },
    { HUD | STAGE, BTN_SELECT, BTN_UP,   ACT_DRUMS, B(BTN_UP), 0, "drums", "Drummer in, plain or out", 0, NULL },
    { HUD | STAGE, BTN_SELECT, BTN_DOWN, ACT_FLIP, B(BTN_DOWN), 0, "flip", "The next on the CHORDS row", 0, NULL },


    { HUD | LIVE | PRINT, -1, TAP(BTN_SELECT), ACT_SCREEN, B(BTN_SELECT), 16, "screens",
      "Stage or test readout", 0, NULL },
    { TITLE, -1, BTN_UP,    ACT_CHOOSE, DPAD, 1, "pick", "Choose", 0, NULL },
    { TITLE, -1, BTN_DOWN,  ACT_CHOOSE, SAME },
    { TITLE, -1, BTN_LEFT,  ACT_CHOOSE, SAME },
    { TITLE, -1, BTN_RIGHT, ACT_CHOOSE, SAME },
    { TITLE, -1, KEY_ANY, ACT_BEGIN, 0, 3, "ANY OTHER: GO", "Go", 0, NULL },
    { TITLE, -1, BTN_L1, ACT_PLUG_PREV, B(BTN_L1) | B(BTN_R1), 2, "chip",
      "Plug in another chip", 0, NULL },
    { TITLE, -1, BTN_R1, ACT_PLUG_NEXT, SAME },
    { EVERY | PRINTING | TITLE, BTN_MENU, BTN_START, ACT_QUIT, B(BTN_START), 0, "quit", "Quit", 0, NULL },
};

int binding_count(void)
{
    return (int)(sizeof ui_bindings / sizeof ui_bindings[0]);
}

static int s_debug;

void bindings_debug(int on)
{
    s_debug = on;
}

static int in(const ui_binding *b, int ctx)
{
    if (b->action == ACT_SCREEN && !s_debug)
        return 0;
    return ctx >= 0 && ctx < CTX_COUNT && ((b->where >> ctx) & 1u);
}

const ui_binding *binding_find(int ctx, int key, int with)
{
    for (int i = 0; i < binding_count(); ++i) {
        const ui_binding *b = &ui_bindings[i];
        if (in(b, ctx) && b->key == key && b->hold == with)
            return b;
    }
    return NULL;
}

int binding_printing(int button, int with, int over)
{
    const ui_binding *b = binding_find(CTX_PRINTING, button, with);
    return over ? ACT_PRINT_STOP : b ? b->action : ACT_NONE;
}

const ui_binding *binding_hint(int ctx, int n)
{
    /* places are shared out over all contexts, so the n-th one here is the n-th lowest */
    int last = 0;
    const ui_binding *best = NULL;
    for (; n > 0; --n) {
        best = NULL;
        for (int i = 0; i < binding_count(); ++i) {
            const ui_binding *b = &ui_bindings[i];
            if (in(b, ctx) && b->hint > last && (!best || b->hint < best->hint))
                best = b;
        }
        if (!best)
            return NULL;
        last = best->hint;
    }
    return best;
}

const ui_binding *binding_layer(int ctx, int with, int n)
{
    for (int i = 0; i < binding_count(); ++i)
        if (in(&ui_bindings[i], ctx) && ui_bindings[i].hold == with && ui_bindings[i].show && n-- == 0)
            return &ui_bindings[i];
    return NULL;
}

const ui_binding *binding_shown(int ctx, int n)
{
    for (int i = 0; i < binding_count(); ++i)
        if (in(&ui_bindings[i], ctx) && ui_bindings[i].show && n-- == 0)
            return &ui_bindings[i];
    return NULL;
}

const char *binding_label(const ui_binding *b, int playing, int band)
{
    static const char *const all[4] = { NULL, "all A", "all B", "all C" };
    if (b->alt == ALT_PART && all[(band >> 3) & 3])
        return all[(band >> 3) & 3];
    if ((b->alt == ALT_PLAYING && playing) || (b->alt == ALT_BAND && (band & 1)) ||
        (b->alt == ALT_FROZEN && (band & 2)) || (b->alt == ALT_HEARING && (band & 4)))
        return b->alt_label;
    return b->label;
}

static void add(char *out, size_t cap, const char *s)
{
    size_t n = strlen(out), k = strlen(s);
    if (n + k + 1 > cap)
        k = cap - n - 1;
    memcpy(out + n, s, k);
    out[n + k] = '\0';
}

static const char *const key_name[HOLD_DPAD + 1] = {
    "Up", "Down", "Left", "Right", "North", "East", "South", "West", "L1", "L2", "R1", "R2",
    "Start", "Select", "Menu", "D-pad"
};

void binding_keys(const ui_binding *b, char *out, size_t cap)
{
    if (!cap)
        return;
    out[0] = '\0';
    if (b->key & KEY_LONG)
        add(out, cap, "hold ");
    if (b->hold >= 0) {
        add(out, cap, key_name[b->hold]);
        add(out, cap, "+");
    }
    unsigned left = b->show ? b->show : B(KEY_BUTTON(b->key));
    int first = 1;
    if ((left & DPAD) == DPAD) {
        add(out, cap, "D-pad");
        left &= ~DPAD;
        first = 0;
    }
    if ((left & FACES) == FACES) {
        add(out, cap, first ? "faces" : " or faces");
        left &= ~FACES;
        first = 0;
    }
    for (int i = 0; i <= BTN_COUNT; ++i)
        if (left & B(i)) {
            if (!first)
                add(out, cap, "/");
            add(out, cap, key_name[i]);
            first = 0;
        }
}

const char *binding_place(int ctx)
{
    static const char *const place[CTX_COUNT] = {
        "TEST READOUT", "GRAPHICS DEMO", "BLOOM", "STAGE",
        "BAND, SONG ROW", "BAND, CHIP ROW", "BAND, STYLE ROW", "BAND, CHORDS ROW",
        "BAND, PLAYERS ROW", "BAND, EFFECTS ROW", "PRINT",
        "CHORDS", "CHORD DETAIL",
        "SAVED SONGS", "ALL CHORDS", "DELETE A SONG", "NAME OF THE SONG",
        "BAND, EFFECTS ROW",
        "BAND, STYLE ROW",
        "PRINT",
        "A LIVE PRINT",
        "START"
    };
    return ctx >= 0 && ctx < CTX_COUNT ? place[ctx] : "";
}
