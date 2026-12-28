/* sidecartridge application: shared declarations for the SDL2 platform layer.
 *
 * The platform layer owns everything the core is not allowed to do: windows, audio
 * devices, input devices, files and clocks. It talks to the core only through
 * core/include/sc/sc.h.
 */
#ifndef SC_APP_H
#define SC_APP_H

#include <stdint.h>
#include <stdio.h>

#define APP_PATH_MAX 512
#define APP_NAME_MAX 128

/* ---- Options (config file, then command line) ------------------------------ */

typedef struct app_options {
    char   audio_device[APP_NAME_MAX]; /* name, name fragment or index; empty = default */
    char   audio_driver[64];           /* SDL audio driver; empty = SDL's choice */
    int    sample_rate;                /* 48000, 44100 or 32000 */
    int    buffer_frames;              /* requested callback size */
    int    win_w, win_h;               /* desktop window size */
    int    cell;                       /* 0 = choose automatically */
    int    edge_margin;                /* percent of the screen left free on each side, 0..10 */
    int    fullscreen;
    int    face_swap;                  /* 1 = swap South/East and West/North */
    int    tap_ms;                     /* a shoulder let go sooner than this is a tap */
    int    fast_input;                 /* 1 = no vsync; buttons read every millisecond */
    int    keyboard;                   /* 1 = accept keyboard input */
    int    midi;                       /* MIDI keyboards: 1 = yes, 0 = no, -1 = yes except in tests */
    int    midi_audio_devices;         /* 1 = also those that are part of a sound device */
    int    list_audio;
    int    self_test;
    int    quiet;                      /* send zeros to the device (quiet self-test) */
    double self_test_seconds;
    char   log_input[APP_PATH_MAX];
    char   screenshot[APP_PATH_MAX];   /* BMP written by --self-test */
    char   config_path[APP_PATH_MAX];
    char   style[48];                  /* band style id to start with; empty = START's own, or the demo */
    int    start_screen;               /* 0 debug HUD, 1 graphics demo, 2 BLOOM, 3 Stage, 4 Chords; or START_TITLE */
    int    debug;                      /* 1 = Select also reaches the debug HUD */
    int    title_sound;                /* 1 = the cartridges of the start screen play */
    int    title_seed;                 /* which loops they draw; -1 = other ones every time */
    int    engine;                     /* the chip to start with (sc_engine_id) */
    int    picture;                    /* how the Stage shows the chord (stage.h) */
    int    motion;                     /* 0 off, 1 calm, 2 full (motion_level) */
    char   progression[48];            /* chord progression id to start with, general or a style's; empty = as above */
    int    lineup;                     /* testing: players to fill the band to, 0 = as is */
    int    dark;                       /* 1 = dark theme on the graphics demo; the others are always dark */
    char   gfx_shots[APP_PATH_MAX];    /* folder for --gfx-shots screenshots */
    char   prints_dir[APP_PATH_MAX];   /* for file prints; empty = prints/ beside the program */
    int    bench;                      /* 1 = run the kitchen-sink benchmark and exit */
    char   bench_detail[16];           /* and what is in its worst blocks: a band's name or "all" */
    char   stills[APP_PATH_MAX];       /* folder for --stills */
    int    still_frames, stage_cost;
    int    volume_readout;             /* 1 = show the output's volume for a moment when it changes */
    int    capture_prints;             /* 1 = also keep every live print as a WAV file */
    char   captures_dir[APP_PATH_MAX]; /* for those; empty = captures/ beside the program */
    char   songs_dir[APP_PATH_MAX];    /* for songs; empty = songs/ beside the program, and none in tests */
    int    fresh;                      /* the command line says what to begin with: not the last song */
    char   script[APP_PATH_MAX];       /* button and screenshot script for --script */
} app_options;

/* Start screens that are not screens of their own: the title lies over the Stage. */
enum { START_UNSET = -1, START_TITLE = -2 };

/* Returns 0 to continue, 1 to exit with success (help shown), 2 on a usage error. */
int  options_parse(app_options *o, int argc, char **argv);
void options_print(const app_options *o, FILE *f);

/* ---- Clock ----------------------------------------------------------------- */

void     clock_init(void);
uint64_t clock_us(void); /* monotonic microseconds since clock_init */

/* For scripts without a sound device. SDL's stand-in for one is only about as fast as a real one, by how long
 * the machine sleeps, so a press at a time of the wall clock would meet another place in the song on
 * every machine. Here clock_us() is the sound that was rendered, and no more is rendered while a thread that
 * plays the script has something to do: a press is always at the same frame. */
enum { CLOCK_MAIN = 0, CLOCK_MIDI, CLOCK_HOLDERS };
void clock_by_sound(int rate);                /* from now on; before the sound starts, which it then holds */
void clock_hold_at(int who, uint64_t t_us);   /* this thread is done with everything before t_us */
void clock_let_go(int who);                   /* and does not hold the sound any more */
int  clock_held(void);                        /* the time has come for somebody: no sound until he moves on */
void clock_rendered(uint32_t frames);         /* the audio callback only; nothing unless clock_by_sound() */

/* ---- Layout: the picture on the screen, and the cell grid on the picture ------- */

#define LAYOUT_MIN_W    640
#define LAYOUT_MIN_H    480
#define LAYOUT_MIN_COLS 40
#define LAYOUT_MIN_ROWS 30
#define LAYOUT_WIDE_W   16 /* the widest picture is 16:9, the tallest is square */
#define LAYOUT_WIDE_H   9
#define EDGE_MARGIN_MAX 10

/* Everything is drawn in picture pixels, 0..out_w and 0..out_h. The renderer places them:
 * a picture pixel is scale x scale screen pixels, and (0, 0) is at (view_x, view_y). */
typedef struct layout {
    int screen_w, screen_h; /* real output pixels */
    int scale;              /* screen pixels to a picture pixel, a whole number */
    int view_x, view_y;     /* top-left of the picture on the screen; the rest is bars */
    int out_w, out_h;       /* the picture, in picture pixels */
    int cell;               /* cell size in picture pixels */
    int cols, rows;         /* grid size in cells */
    int origin_x, origin_y; /* top-left of the grid in the picture; the rest is margin */
    int too_small;          /* output below 640x480 */
} layout;

/* 1. The scale doubles for as long as a screen of half the size would still hold 640x480.
 * 2. edge_margin percent of the screen stays free on each side, but 640x480 always remains. Where
 *    that leaves no room for the scale, it is the next smaller whole number that fits.
 * 3. The picture is at most 16:9 wide and at most square in height, in the middle of the screen.
 * 4. The cell is the largest in {32, 24, 16} that still fits a 40x30 grid.
 * A cell_override is that many real pixels: it also keeps the scale at 1. Never stretches. */
void layout_compute(layout *l, int screen_w, int screen_h, int cell_override, int edge_margin);

/* ---- Logical buttons ------------------------------------------------------- */

typedef enum {
    BTN_UP = 0, BTN_DOWN, BTN_LEFT, BTN_RIGHT,
    BTN_NORTH, BTN_EAST, BTN_SOUTH, BTN_WEST,
    BTN_L1, BTN_L2, BTN_R1, BTN_R2,
    BTN_START, BTN_SELECT,
    BTN_COUNT
} app_button;

const char *button_name(int b);

#endif /* SC_APP_H */
