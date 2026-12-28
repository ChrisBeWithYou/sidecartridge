/* Interface screens on top of the drawing layer: the Stage with the title over it at the start,
 * the Chords screen, where the progression is written, the graphics demo (cartridges, type, the
 * swap) and BLOOM, alongside the debug HUD that main.c still draws. Select with R1 switches the Stage
 * and the chords. With the debug setting Select switches the HUD and the Stage; the other two only
 * open by option, and there a Select tap leads to the Stage.
 *
 * The interface never touches engine state. It reads sc_stats snapshots and the
 * audio-to-interface event ring, delays events to when they are heard, and
 * leaves every engine command to main.c. Buttons go through one binding table
 * (bindings.h); the hint bar and the help page are written from that table. */
#ifndef SC_UI_H
#define SC_UI_H

#include "frame_guard.h"
#include "app.h"
#include "bindings.h"
#include "bloom.h"
#include "cart.h"
#include "chord_edit.h"
#include "chord_flip.h"
#include "chord_keys.h"
#include "gfx.h"
#include "input.h"
#include "melody.h"
#include "picker.h"
#include "press.h"
#include "print_page.h"
#include "print_view.h"
#include "song_session.h"
#include "song_sheet.h"
#include "chord_list.h"
#include "stage.h"
#include "stage_model.h"
#include "title_shape.h"
#include "volume.h"
#include "sc/sc.h"
#include "sc/sc_events.h"

typedef enum { SCREEN_HUD = 0, SCREEN_DEMO, SCREEN_BLOOM, SCREEN_STAGE, SCREEN_CHORDS,
               SCREEN_COUNT } ui_screen;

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
    int      engine;     /* of the band; single players may have another */
    int      melody;     /* chip of the melody's player where no lead sits (picker.h) */
} ui_posted;

/* The band as it is being edited; what is heard follows at a bar line. */
typedef struct ui_band {
    const sc_song *song;
    int            style, density; /* style -1 = none */
    int            engine;
    uint32_t       muted;      /* seats asked to be muted live, a bit each */
    int            lead;       /* seat that plays the melody */
    const char    *lead_sound; /* what it sounds like */
    int            lead_hidden; /* nobody sits there: only the sound is there */
    int            keys;       /* MIDI keyboards: KEYS_* (stage.h), 0 = none */
    int            hand_lost;  /* the low keys held make no chord */
    int            hand_alone; /* `hand` sounds by itself: it is held and the band is stopped */
    sc_held_chord  hand;
    int            melody_chip; /* of that player; FX_NO_MELODY when the melody is on a seat */
    unsigned       fx_set;     /* effects set by hand, a bit per fx_id */
    unsigned       melody;     /* slots of melody.h being held */
    int            frozen;     /* they play the key's scale, whatever the chord */
    const print_status *print;
    const sc_song *print_song; /* what the Print page shows and prints */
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

    /* the Chords screen */
    const chord_edit *chords; /* main.c's; it makes every change */
    chord_keys keys;
    chord_press gesture;     /* the last press that meant something there */
    const song_session *songs; /* main.c's as well */
    const int *style;        /* of the band, -1 = none: main.c's too */
    const struct chord_flip *flip; /* the chords one can flip through; main.c's */
    const int *following;    /* the chords go along with it (follow.h); main.c's */
    const char *songs_dir;   /* where they are, to show */
    song_sheet sheet;        /* a song sheet, from the band page or over the start screen */
    title_state title;       /* the start screen over the Stage */

    /* the help page lies over any screen; any button closes it */
    int        help;
    uint32_t   eaten;        /* shoulders whose press closed it: their tap means nothing */

    /* the picker over the Stage, and what it asks of the band */
    picker     pick;
    int        engine_dir, style_dir;
    int        walk_later;   /* a new band came while the picker hid the players */
    picker_request req[UI_REQUESTS];
    int        req_head, req_count;

    print_page print;        /* the Print page, never open with the picker */
    print_summary sum;       /* what it would make now */
    int        printing;     /* a live print has the screen: CTX_PRINTING */
    int        print_over;   /* its end has been heard: any button goes back */

    char       note[56];     /* a line over the players for a moment */
    double     t_note;
    double     note_ms;                  /* how long it stays */
    int        tip;                      /* it goes with the first press */

    volume_readout volume;   /* of the sound output */
    int        volume_on;    /* 0: the readout is switched off; the Print page still says it */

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
    uint32_t   heard_mutes;               /* seats muted live, as heard */

    /* the chord held on the low keys of a keyboard (sc.h, "Held chords") */
    int        hand_heard;                /* it is what one hears, in place of the loop's */
    sc_held_chord hand;
    sc_harmony_frame hand_frame;
    double     hand_at;                   /* ms, since when */
    int        hand_alone;                /* or by itself, with the band stopped */
    int        hand_log;                  /* a landing to write to the log */
    int        hand_count;                /* landings so far */
    uint8_t    chord_waits;               /* as in sc_stats */
    sc_held_chord chord_next;
    uint64_t   chord_at;
    sc_song    hand_song;                 /* what is drawn meanwhile: the band, that chord and the one after it */
    int        log_notes;                 /* where live notes sounded, for the log */

    /* the Stage */
    stage_model stage;
    stage_levels level;                   /* smoothed, for the scenery */
    double     t_level;
    ui_posted  posted[UI_POSTED];
    ui_posted  heard;                     /* serial 0 until a song has been heard */
    ui_posted  cart;                      /* what the start screen's cartridge plays, for the time before it
                                             is heard. serial: UINT32_MAX until it has been posted */
    int        cart_on;                   /* 0: no cartridge of the start screen's own is shown */
    int        picture;                   /* PICTURE_* */
    int        motion;                    /* motion_level */
    int        chairs_from, chairs_to;    /* the row of players glides between counts */
    double     t_chairs;

    /* timing */
    ui_timing  tm[SCREEN_COUNT];   /* current log window */
    ui_timing  tot[SCREEN_COUNT];  /* whole run */
    ui_timing  title_tm;           /* the frames of the title */
    uint64_t   last_frame_us, log_us;
    frame_guard guard;               /* draws simpler for a while after slow frames */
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
void ui_song_posted(ui_state *u, const sc_song *song, uint32_t serial, int style, int density,
                    int engine, int melody_chip);
/* The chord being heard, compiled; of `fallback` before any song has been heard. */
const sc_harmony_frame *ui_heard_frame(const ui_state *u, const sc_song *fallback);
/* And the song it is in, whose key may still be another than the one just picked. */
const sc_song *ui_heard_song(const ui_state *u, const sc_song *fallback);
/* The octave L1 and L2 ask for while R1 is held: -1, 0 or 1. */
int  ui_octave(const ui_state *u);
/* Shows a line over the players for a moment. */
void ui_say(ui_state *u, const char *text);
/* The same for somebody who is new: it stays longer, and goes with the first press. */
void ui_tip(ui_state *u, const char *text);
/* The volume of the output, a number for which output that is, as the sound server says. */
void ui_volume(ui_state *u, const volume_level *v, int output);
/* Takes the next change the picker asks for. Returns 0 when there is none. Ask after every
 * button and once per frame. */
int  ui_take_request(ui_state *u, picker_request *out);
/* Feeds a button event. Returns the binding_action that is left for main.c to carry out
 * (ACT_FOR_MAIN and up), or ACT_NONE. held = input_state.mask after the event. */
int  ui_button(ui_state *u, const input_event *e, uint32_t held);
/* The steps of 1 BPM that a held tempo button has run on since it was asked last, down below 0. Ask once per
 * frame; the press itself comes from ui_button(). */
int  ui_tempo_run(ui_state *u, uint64_t now_us);
/* Opens a song sheet, its list at the song or the progression that is there. */
void ui_sheet(ui_state *u, int kind);
/* What the CHORDS list points at. */
chord_line ui_chord_line(const ui_state *u);
/* The lists' chosen lines by what they are, for when the lists change under them: mark before, find
 * after. */
typedef struct sheet_mark { char song[SONG_FILE_MAX], chords[SONG_FILE_MAX]; int source; } sheet_mark;
void ui_mark(const ui_state *u, sheet_mark *m);
void ui_find(ui_state *u, const sheet_mark *m);
/* Closes every page and sheet and shows this screen. */
void ui_show(ui_state *u, int screen);
/* 1 while the start screen waits for a button. */
int  ui_title(const ui_state *u);
/* Back to it: every page closes and the cartridge arrives as it does when the app starts. Then
 * title_chips and title_offer. */
void ui_home(ui_state *u);
/* The start screen's next cartridge plays this (NULL: a song of the player's is plugged in, or a blank one). */
void ui_cartridge(ui_state *u, const sc_song *song, int style, int density, int engine);
/* The interface's clock, in ms, and the engine's frame that is heard at a time on it; 0 = not known yet. */
double   ui_now(const ui_state *u);
uint64_t ui_frame_heard_at(const ui_state *u, double ms);
/* Runs every frame. Processes heard events, then draws the active screen.
 * Returns 0 when the debug HUD is the active screen (main.c draws it). */
int  ui_frame(ui_state *u, const layout *l, const ui_band *band, const sc_stats *st,
              int audio_ok);
void ui_destroy(ui_state *u);

#endif /* SC_UI_H */
