/* Interface screens on top of the drawing layer: the Stage, the graphics demo
 * (cartridges, type, the swap) and BLOOM, alongside the debug HUD that main.c still
 * draws. Select switches the HUD and the Stage; the other two only open by option.
 *
 * The interface never touches engine state. It reads sc_stats snapshots and the
 * audio-to-interface event ring, delays events to when they are heard, and
 * leaves every engine command to main.c. Buttons go through one binding table
 * (bindings.h); the hint bar and the help page are written from that table. */
#ifndef SC_UI_H
#define SC_UI_H

#include "app.h"
#include "bindings.h"
#include "bloom.h"
#include "cart.h"
#include "gfx.h"
#include "input.h"
#include "picker.h"
#include "press.h"
#include "stage_model.h"
#include "sc/sc.h"
#include "sc/sc_events.h"

typedef enum { SCREEN_HUD = 0, SCREEN_DEMO, SCREEN_BLOOM, SCREEN_STAGE, SCREEN_COUNT } ui_screen;

#define UI_PENDING 1024

typedef struct ui_timing {
    uint32_t frames;
    double   draw_sum, draw_max;   /* ms spent building and submitting a frame */
    double   gap_sum, gap_max;     /* ms between frames */
    uint32_t calls_max, quads_max, tris_max;
    uint32_t all_max;              /* triangles in one frame, those of the quads included */
    uint64_t calls_sum, quads_sum, tris_sum;
} ui_timing;

/* A song as it was posted to the engine, kept until it is heard. */
#define UI_POSTED 4
typedef struct ui_posted {
    uint32_t serial;     /* the sc_stats.song_serial it will get, 0 = unused */
    sc_song  song;
    char     style[24];  /* ASCII label, empty without a style */
    int      style_i;    /* its number, -1 without one */
    int      density;    /* 0 sparse, 1 groove, 2 full */
} ui_posted;

/* The band as it is being edited; what is heard follows at a bar line. */
typedef struct ui_band {
    const sc_song *song;
    int            style, density; /* style -1 = none */
} ui_band;

#define UI_REQUESTS 16

typedef struct ui_state {
    gfx        g;
    cart_art   art;
    bloom      bl;
    int        ok;
    int        screen;
    int        dark;
    uint64_t   t0_us;

    /* button grammar */
    press_state press;
    int        select_armed;
    uint64_t   now_us;       /* of the frame, on the clock of the button events */
    int        out_h;        /* of the screen */

    /* the help page lies over any screen; any button closes it */
    int        help;
    uint32_t   eaten;        /* shoulders whose press closed it: their tap means nothing */

    /* the picker over the Stage, and what it asks of the band */
    picker     pick;
    int        engine_dir, style_dir;
    int        walk_later;   /* a new band came while the picker hid the players */
    picker_request req[UI_REQUESTS];
    int        req_head, req_count;

    /* chords-part cartridge and its swap */
    int        family, from_family, swap_dir, swap_quick;
    double     swap_t0;      /* ms; negative = idle */

    /* audio events and the audio clock */
    void      *ring_mem;
    sc_ui_ring *ring;
    int        sample_rate, buffer_frames;
    double     latency_frames;
    double     clock_off;    /* frames_rendered - now * rate, best (least late) estimate */
    int        clock_valid;
    uint64_t   last_frames;
    sc_ui_event pending[UI_PENDING];
    int        pend_head, pend_count;
    uint32_t   pend_dropped;
    int        heard_bar, heard_beat, heard_playing;
    double     heard_frame;               /* engine frame being heard now */
    double     beat_frame, beat_tick;     /* the last beat heard: where and when */

    /* the Stage */
    stage_model stage;
    ui_posted  posted[UI_POSTED];
    ui_posted  heard;                     /* serial 0 until a song has been heard */
    int        motion;                    /* motion_level */
    int        chairs_from, chairs_to;    /* the row of players glides between counts */
    double     t_chairs;

    /* timing */
    ui_timing  tm[SCREEN_COUNT];   /* current log window */
    ui_timing  tot[SCREEN_COUNT];  /* whole run */
    uint64_t   last_frame_us, log_us;
    int        over_budget_run, degrade;
    double     frame_budget_ms;

    /* screenshots (--gfx-shots) */
    char       shots_dir[APP_PATH_MAX];
    int        shot_step;
    uint32_t   stage_shots;               /* bit per Stage screenshot taken */
} ui_state;

int  ui_init(ui_state *u, SDL_Renderer *ren, const app_options *o, int refresh_hz);
/* Re-creates GPU resources after a render device reset. */
void ui_reset(ui_state *u);
/* Attaches the event ring to the engine. Call before the audio device starts. */
void ui_attach(ui_state *u, sc_engine *e, int sample_rate, int buffer_frames);
/* Tells the interface about a song just posted to the engine. serial: the value
 * sc_stats.song_serial takes when it becomes audible. The song is copied. */
void ui_song_posted(ui_state *u, const sc_song *song, uint32_t serial, int style, int density);
/* Takes the next change the picker asks for. Returns 0 when there is none. Ask after every
 * button and once per frame. */
int  ui_take_request(ui_state *u, picker_request *out);
/* Feeds a button event. Returns the binding_action that is left for main.c to carry out
 * (ACT_FOR_MAIN and up), or ACT_NONE. held = input_state.mask after the event. */
int  ui_button(ui_state *u, const input_event *e, uint32_t held);
/* Runs every frame. Processes heard events, then draws the active screen.
 * Returns 0 when the debug HUD is the active screen (main.c draws it). */
int  ui_frame(ui_state *u, const layout *l, const ui_band *band, const sc_stats *st,
              int audio_ok);
void ui_destroy(ui_state *u);

#endif /* SC_UI_H */
