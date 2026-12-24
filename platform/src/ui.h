/* Interface screens on top of the drawing layer: the graphics demo (cartridges,
 * type, the swap) and BLOOM, alongside the debug HUD that main.c still draws.
 *
 * The interface never touches engine state. It reads sc_stats snapshots and the
 * audio-to-interface event ring, delays events to when they are heard, and
 * leaves every engine command to main.c. Buttons go through one binding table;
 * the footer hints are generated from that table. */
#ifndef SC_UI_H
#define SC_UI_H

#include "app.h"
#include "bloom.h"
#include "cart.h"
#include "gfx.h"
#include "input.h"
#include "sc/sc.h"
#include "sc/sc_events.h"

typedef enum { SCREEN_HUD = 0, SCREEN_DEMO, SCREEN_BLOOM, SCREEN_COUNT } ui_screen;

#define UI_PENDING 1024

typedef struct ui_timing {
    uint32_t frames;
    double   draw_sum, draw_max;   /* ms spent building and submitting a frame */
    double   gap_sum, gap_max;     /* ms between frames */
    uint32_t calls_max, quads_max, tris_max;
    uint64_t calls_sum, quads_sum, tris_sum;
} ui_timing;

typedef struct ui_state {
    gfx        g;
    cart_art   art;
    bloom      bl;
    int        ok;
    int        screen;
    int        dark;
    uint64_t   t0_us;

    /* button grammar */
    int        select_armed;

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

    /* timing */
    ui_timing  tm[SCREEN_COUNT];   /* current log window */
    ui_timing  tot[SCREEN_COUNT];  /* whole run */
    uint64_t   last_frame_us, log_us;
    int        over_budget_run, degrade;
    double     frame_budget_ms;

    /* screenshots (--gfx-shots) */
    char       shots_dir[APP_PATH_MAX];
    int        shot_step;
} ui_state;

int  ui_init(ui_state *u, SDL_Renderer *ren, const app_options *o, int refresh_hz);
/* Re-creates GPU resources after a render device reset. */
void ui_reset(ui_state *u);
/* Attaches the event ring to the engine. Call before the audio device starts. */
void ui_attach(ui_state *u, sc_engine *e, int sample_rate, int buffer_frames);
/* Offers a button event to the interface. Returns 1 when it was consumed; 0 means
 * main.c handles it as before. held = input_state.mask after the event. */
int  ui_button(ui_state *u, const input_event *e, uint32_t held);
/* Runs every frame. Processes heard events, then draws the active screen.
 * Returns 0 when the debug HUD is the active screen (main.c draws it). */
int  ui_frame(ui_state *u, const layout *l, const sc_song *song, const sc_stats *st,
              int audio_ok);
void ui_destroy(ui_state *u);

#endif /* SC_UI_H */
