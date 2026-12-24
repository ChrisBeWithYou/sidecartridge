/* sidecartridge: milestone 1 application shell.
 *
 * Opens audio and video, plays the demo song, turns buttons into live notes and
 * shows a debug HUD for latency, timing and level checks on the device.
 * Quitting: SDL_QUIT (window close, SIGTERM), Escape on a desktop keyboard, the
 * launcher's exit hotkey on handhelds, or the app's own exit chord: Start with the
 * function (guide) button. The app handles that itself because the launcher's hotkey
 * does not work on every firmware. Select with Start is not an exit: it asks the band
 * for a new take.
 *
 * Threads: the main thread owns SDL events, rendering and every sc_engine_post;
 * the SDL audio thread owns sc_engine_render.
 */
#define SDL_MAIN_HANDLED
#include "app.h"
#include "audio.h"
#include "bindings.h"
#include "hud.h"
#include "input.h"
#include "motion.h"
#include "route.h"
#include "ui.h"
#include "sc/sc.h"

#include <SDL.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef SC_APP_VERSION
#define SC_APP_VERSION "0.0.0"
#endif

/* HUD colours */
#define C_TITLE 0xFFC857u
#define C_LABEL 0x8FA3B8u
#define C_VALUE 0xE6EDF3u
#define C_GOOD  0x5BD69Bu
#define C_WARN  0xFF6B6Bu
#define C_HOT   0xFFB347u

#define TEMPO_STEP   5.0f
#define TEMPO_MIN    40.0f
#define TEMPO_MAX    240.0f
#define TONE_STEP    0.05f
#define LIVE_VEL     52000u
#define LIVE_PART    SC_SEAT_LEAD
#define LIVE_LEVEL   0.30f
#define LIVE_TONE    0.50f /* square wave, against the narrower pulse of the chords */

typedef struct app {
    app_options   opt;
    SDL_Window   *win;
    SDL_Renderer *ren;
    hud           hud;
    ui_state      ui;
    layout        lay;
    char          video_driver[32];
    char          renderer_name[32];
    int           vsync;
    int           refresh_hz;
    int           pm_w, pm_h; /* display size passed by the launcher, 0 if none */

    audio_state   audio;
    int           audio_ok;
    input_state   input;

    /* Songs: `edit` is the app's working copy. `slots` are the two buffers handed
     * to the engine; a posted slot stays untouched until song_serial advances. */
    sc_song       edit;
    sc_song       slots[2];
    int           next_slot;
    int           song_pending;
    uint32_t      serial_at_post;
    int           song_dirty;
    uint64_t      dirty_us;         /* since when the edit copy waits to be posted */
    uint32_t      songs_posted;

    int           transport_playing;
    int           test_mode;
    uint8_t       chord_notes[4]; /* South, West, North, East */
    uint8_t       chord_seat[4];  /* seat each held note was sent to */
    uint8_t       chord_on[4];    /* a note was started by this face button */
    uint32_t      post_failures;

    sc_stats      stats;
    audio_snapshot snap;
    float         meter[2];      /* smoothed for the bars */
    float         peak_win[2];   /* max over the current one-second window */
    float         peak_shown[2]; /* max over the last full window */
    uint16_t      voices_max_seen;
    uint64_t      last_snap_us;

    /* Interval between event pump iterations. */
    uint64_t      last_pump_us;
    double        pump_min, pump_max, pump_sum;
    uint32_t      pump_n;
    double        pump_shown_min, pump_shown_max, pump_shown_avg;
    uint64_t      pump_window_start;

    uint64_t      frames_drawn;
    int           running;
    int           guide_held;

    /* Band audition (debug screen): style -1 is the plain demo. */
    int           band_style, band_tier, band_rich, band_drums, band_prog, band_take;
    /* Picked on the Stage, on top of the style. The chairs and mutes belong to the band that
     * is playing: another style brings its own players, all of them heard. */
    int           band_engine;               /* sc_engine_id for every seat */
    int8_t        chair_role[SC_MAX_SEATS];  /* a role, or one of the two below */
    uint32_t      band_mutes;                /* a bit per seat */
    float         band_tone;                 /* Tone of the chords seat, below 0 = the demo's */
    int           out_index;     /* -1 = system default, else index in SDL's output list */
    uint64_t      audio_started_us;
    /* Output routing through the firmware's sound server (see route.h). */
    int           route_ok;
    int           route_tries;       /* remaining attempts to move to a USB output */
    uint64_t      route_next_us;     /* when to try or refresh next */
    char          route_name[ROUTE_NAME_MAX];
    char          route_home[ROUTE_NAME_MAX]; /* the default output when the app started */
    int           route_volume;
} app;

enum { CHAIR_AS_STYLE = -1, CHAIR_NOBODY = -2 };

/* ---- Engine commands -------------------------------------------------------- */

static void post(app *a, const sc_cmd *c)
{
    if (!a->audio_ok) return;
    if (!sc_engine_post(a->audio.engine, c))
        ++a->post_failures; /* ring full (256 commands); the HUD shows the count */
}

static void post_simple(app *a, uint8_t type)
{
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = type;
    post(a, &c);
}

static void post_live(app *a, uint8_t type, uint8_t seat, uint8_t pitch)
{
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = type;
    c.u.live.seat = seat;
    c.u.live.pitch = pitch;
    c.u.live.velocity = type == SC_CMD_NOTE_ON ? (uint16_t)LIVE_VEL : 0;
    post(a, &c);
}

/* The seat that plays the face buttons: the lead, or the chords when nobody sits there. */
static uint8_t live_seat(const app *a)
{
    if (a->edit.seats[LIVE_PART].enabled && a->edit.seats[LIVE_PART].role == SC_SEAT_LEAD)
        return LIVE_PART;
    int i = sc_song_find_seat(&a->edit, SC_SEAT_LEAD);
    if (i < 0) i = sc_song_find_seat(&a->edit, SC_SEAT_CHORDS);
    return (uint8_t)(i < 0 ? LIVE_PART : i);
}

/* Whether a changed song should go to the engine now. The engine holds one waiting song and
 * takes it at the bar line, so while the band plays the post waits until shortly before
 * that: everything picked during a bar lands together on the next one, the last choice
 * included. */
static int post_now(const app *a)
{
    if (!a->stats.playing) return 1;
    if (clock_us() - a->dirty_us > 8000000u) return 1; /* never lose an edit to a bad clock */
    double beat = motion_beat_ms(a->edit.tempo_bpm);
    double left = 4.0 - (double)a->stats.beat - (double)a->stats.tick_in_beat / SC_PPQ;
    return picker_post_window(left * beat);
}

/* Posts the edit copy when the previous post has taken effect. */
static void song_service(app *a)
{
    if (!a->audio_ok) return;
    if (!a->song_dirty)
        a->dirty_us = clock_us();
    if (a->song_pending && a->stats.song_serial != a->serial_at_post) {
        a->song_pending = 0;
        a->next_slot ^= 1; /* the slot before the one now playing is free */
    }
    if (!a->song_dirty || a->song_pending || !post_now(a)) return;
    sc_song *slot = &a->slots[a->next_slot];
    *slot = a->edit;
    sc_song_compile(slot); /* frames are built here, never on the audio thread */
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_SONG;
    c.u.song = slot;
    if (sc_engine_post(a->audio.engine, &c)) {
        a->song_pending = 1;
        a->serial_at_post = a->stats.song_serial;
        a->song_dirty = 0;
        ++a->songs_posted;
        /* one song is posted at a time and each one is adopted, so the count is its serial */
        ui_song_posted(&a->ui, slot, a->songs_posted, a->band_style, a->band_tier);
    } else {
        ++a->post_failures; /* try again next frame */
    }
}

static void chord_notes_from_demo(app *a)
{
    const sc_harmony_frame *f = &a->edit.frames[0];
    const uint8_t *tones = f->tone_iv;
    int n = f->tone_count > 0 ? f->tone_count : 1;
    /* An octave above the chord part, so played notes stand clear of the demo. */
    int base = 72 + f->root_pc;
    if (base > 78) base -= 12;
    for (int i = 0; i < 4; ++i) {
        int t = i < n ? tones[i] : tones[i - n] + 12;
        a->chord_notes[i] = (uint8_t)(base + t);
    }
}

/* Testing (--lineup): fills the band to 4, 6 or 8 players, so the Stage can be looked at
 * with each number of chairs. The last of eight is muted. */
static void lineup_fill(app *a)
{
    static const uint8_t on[3] = { 0x8B, 0x9F, 0xFF }; /* a bit per seat of the demo song */
    int n = a->opt.lineup;
    if (n < 4) return;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        sc_seat *s = &a->edit.seats[i];
        s->enabled = (uint8_t)((on[(n - 4) / 2] >> i) & 1u);
        if (!s->enabled) continue;
        s->muted = i == 6;
        if (s->role == SC_SEAT_SECTION && !(s->level > 0.0f)) s->level = 0.05f;
        if (s->role == SC_SEAT_SECTION && !s->feel.pattern) s->feel.pattern = 1;
        if (s->role == SC_SEAT_DRUMS && !(s->level > 0.0f)) s->level = 0.3f;
    }
}

/* Seats whoever was picked by hand, then the mutes and the cartridge. */
static void band_apply_picks(app *a)
{
    int style = a->band_style;
    for (int i = 0; style < 0 && i < sc_style_count(); ++i)
        if (!strcmp(sc_style_id(i), "pop"))
            style = i; /* the plain demo borrows its extra players from a plain style */
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        sc_seat *s = &a->edit.seats[i];
        if (a->chair_role[i] == CHAIR_NOBODY) {
            s->enabled = 0;
        } else if (a->chair_role[i] >= 0) {
            sc_song_seat_player(&a->edit, i, (uint8_t)a->chair_role[i], style, a->band_tier);
            if (a->band_rich >= 0)
                s->richness = (uint8_t)a->band_rich;
        }
        if (s->enabled && ((a->band_mutes >> i) & 1u))
            s->muted = 1;
    }
    sc_song_set_engine(&a->edit, (uint8_t)a->band_engine);
}

/* Rebuilds the edited song from the band audition settings, keeping tempo and the
 * chords seat's tone. */
static void band_apply(app *a)
{
    float tempo = a->edit.tempo_bpm;
    sc_song_demo(&a->edit);
    if (tempo > 0.0f)
        a->edit.tempo_bpm = tempo;
    if (a->band_tone >= 0.0f)
        a->edit.seats[SC_SEAT_CHORDS].patch.macros[SC_MACRO_TONE] = a->band_tone;
    if (a->band_prog >= 0)
        sc_song_apply_progression(&a->edit, a->band_prog);
    if (a->band_style >= 0) {
        sc_song_apply_style(&a->edit, a->band_style, 0, a->band_tier, false);
        a->edit.seats[SC_SEAT_ARP].enabled = 0; /* the arp has no band patterns yet */
    }
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        if (a->band_rich >= 0 || a->band_style < 0) /* -1: the style's own level */
            a->edit.seats[i].richness = (uint8_t)(a->band_rich < 0 ? 0 : a->band_rich);
        if (a->edit.seats[i].role == SC_SEAT_DRUMS && !a->band_drums)
            a->edit.seats[i].enabled = 0;
    }
    if (a->band_take > 0) /* same chords, a different performance */
        for (int i = 0; i < SC_MAX_SEATS; ++i)
            a->edit.seats[i].take_seed ^= (uint32_t)a->band_take * 0x9e3779b9u;
    /* Played notes get their own seat and sound so they can be told from the band. */
    a->edit.seats[SC_SEAT_LEAD].enabled = 1;
    a->edit.seats[SC_SEAT_LEAD].level = LIVE_LEVEL;
    a->edit.seats[SC_SEAT_LEAD].muted = 0;
    a->edit.seats[SC_SEAT_LEAD].patch.macros[SC_MACRO_TONE] = LIVE_TONE;
    lineup_fill(a);
    band_apply_picks(a);
    sc_song_compile(&a->edit);
    chord_notes_from_demo(a);
    a->song_dirty = 1;
    printf("band: %s, style %s, tier %d, richness %d, drums %s, take %d, progression %s\n",
           sc_engine_label((uint8_t)a->band_engine), a->band_style >= 0 ? sc_style_id(a->band_style) : "(demo)", a->band_tier,
           a->band_rich, a->band_drums ? "on" : "off", a->band_take,
           a->band_prog >= 0 ? sc_progression_id(a->band_prog) : "(demo)");
}

static int step_wrap(int v, int d, int lo, int hi) /* lo..hi inclusive */
{
    v += d;
    if (v > hi) v = lo;
    if (v < lo) v = hi;
    return v;
}

/* Another style: its own players, nobody muted. */
static void band_set_style(app *a, int style)
{
    a->band_style = style;
    memset(a->chair_role, CHAIR_AS_STYLE, sizeof a->chair_role);
    a->band_mutes = 0;
    band_apply(a);
}

/* Applies the changes the pages over the Stage ask for. */
static void band_requests(app *a)
{
    picker_request r;
    while (ui_take_request(&a->ui, &r)) {
        switch (r.type) {
        case REQ_ENGINE:
            a->band_engine = step_wrap(a->band_engine, r.dir, 0, SC_ENGINE_COUNT - 1);
            break;
        case REQ_DENSITY:
            a->band_tier = step_wrap(a->band_tier, r.dir, 0, 2);
            break;
        case REQ_PLAYER: {
            const sc_seat *s = &a->edit.seats[r.seat % SC_MAX_SEATS];
            int role = picker_next_role(s->enabled ? s->role : -1, picker_home_role(r.seat), r.dir);
            a->chair_role[r.seat % SC_MAX_SEATS] = (int8_t)(role < 0 ? CHAIR_NOBODY : role);
            a->band_mutes &= ~(1u << r.seat); /* somebody new is heard */
            break;
        }
        case REQ_STYLE:
            band_set_style(a, step_wrap(a->band_style, r.dir, 0, sc_style_count() - 1));
            continue;
        case REQ_MUTES:
            for (int i = 0; i < SC_MAX_SEATS; ++i)
                if (((r.seats >> i) & 1u) && a->edit.seats[i].enabled)
                    a->band_mutes ^= 1u << i;
            break;
        default:
            continue;
        }
        band_apply(a);
    }
}

static int face_index(int b)
{
    switch (b) {
    case BTN_SOUTH: return 0;
    case BTN_WEST:  return 1;
    case BTN_NORTH: return 2;
    case BTN_EAST:  return 3;
    default:        return -1;
    }
}

/* ---- Behaviour -------------------------------------------------------------- */

/* Steps through the output devices by hand: default, then each listed one. */
static void output_step(app *a, int dir)
{
    if (!a->audio_ok) return;
    if (a->route_ok) {
        char names[ROUTE_MAX_OUTPUTS][ROUTE_NAME_MAX];
        int cnt = route_list(names), cur = -1;
        for (int k = 0; k < cnt; ++k)
            if (!strcmp(names[k], a->route_name)) cur = k;
        if (cnt > 0) {
            int nx = ((cur < 0 ? 0 : cur) + (dir > 0 ? 1 : cnt - 1)) % cnt;
            printf("route: manual step to %s (%s)\n", names[nx],
                   route_set_default(names[nx]) == 0 ? "ok" : "failed");
            a->route_tries = 0;
            a->route_next_us = 0;
        }
        return;
    }
    int n = SDL_GetNumAudioDevices(0);
    int i = a->out_index + dir;
    if (i >= n) i = -1;
    if (i < -1) i = n - 1;
    a->out_index = i;
    printf("audio: manual output step to %d\n", i);
    audio_switch(&a->audio, i < 0 ? NULL : SDL_GetAudioDeviceName(i, 0));
}

static void on_button(app *a, const input_event *e)
{
    int act = ui_button(&a->ui, e, a->input.mask), fi = face_index(e->button);
    band_requests(a);
    if (!e->down) {
        if (fi >= 0 && a->chord_on[fi]) {
            a->chord_on[fi] = 0;
            post_live(a, SC_CMD_NOTE_OFF, a->chord_seat[fi], a->chord_notes[fi]);
        }
        return;
    }
    /* What the button does here comes from the binding table (bindings.c). */
    switch (act) {
    case ACT_NOTE:
        if (fi < 0) break;
        a->chord_on[fi] = 1;
        a->chord_seat[fi] = live_seat(a);
        post_live(a, SC_CMD_NOTE_ON, a->chord_seat[fi], a->chord_notes[fi]);
        break;
    case ACT_PLAY:
        if (a->guide_held) {
            a->running = 0; /* exit chord */
            break;
        }
        a->transport_playing = !a->transport_playing;
        post_simple(a, a->transport_playing ? SC_CMD_PLAY : SC_CMD_STOP);
        break;
    case ACT_TEMPO_UP:
    case ACT_TEMPO_DOWN: {
        float t = a->edit.tempo_bpm + (act == ACT_TEMPO_UP ? TEMPO_STEP : -TEMPO_STEP);
        if (t < TEMPO_MIN) t = TEMPO_MIN;
        if (t > TEMPO_MAX) t = TEMPO_MAX;
        a->edit.tempo_bpm = t;
        a->song_dirty = 1;
        break;
    }
    case ACT_LESS:
    case ACT_MORE: {
        if (a->band_style >= 0) { /* with a band: density tier */
            a->band_tier = step_wrap(a->band_tier, act == ACT_MORE ? 1 : -1, 0, 2);
            band_apply(a);
            break;
        }
        float *tone = &a->edit.seats[SC_SEAT_CHORDS].patch.macros[SC_MACRO_TONE];
        float v = *tone + (act == ACT_MORE ? TONE_STEP : -TONE_STEP);
        if (v < 0.0f) v = 0.0f;
        if (v > 1.0f) v = 1.0f;
        *tone = a->band_tone = floorf(v * 100.0f + 0.5f) / 100.0f;
        a->song_dirty = 1;
        break;
    }
    case ACT_STYLE_PREV:
    case ACT_STYLE_NEXT:
        band_set_style(a, step_wrap(a->band_style, act == ACT_STYLE_NEXT ? 1 : -1, -1,
                                    sc_style_count() - 1));
        break;
    case ACT_OUT_PREV: output_step(a, -1); break;
    case ACT_OUT_NEXT: output_step(a, 1); break;
    case ACT_TAKE: /* lands at the next bar */
        a->band_take = (a->band_take + 1) % 100;
        band_apply(a);
        break;
    case ACT_RICH_LESS:
    case ACT_RICH_MORE:
        a->band_rich = step_wrap(a->band_rich, act == ACT_RICH_MORE ? 1 : -1, -1,
                                 SC_RICHNESS_LEVELS - 1);
        band_apply(a);
        break;
    case ACT_DRUMS:
        a->band_drums = !a->band_drums;
        band_apply(a);
        break;
    case ACT_CHORDS:
        a->band_prog = step_wrap(a->band_prog, 1, -1, sc_progression_count() - 1);
        band_apply(a);
        break;
    case ACT_TEST_PREV:
    case ACT_TEST_NEXT:
        a->test_mode = (a->test_mode + (act == ACT_TEST_NEXT ? 1 : TEST_MODE_COUNT - 1)) %
                       TEST_MODE_COUNT;
        if (a->audio_ok) SDL_AtomicSet(&a->audio.test_mode, a->test_mode);
        break;
    default:
        break; /* the interface's own, or nothing */
    }
}

/* ---- Measurements ------------------------------------------------------------ */

static void pump_measure(app *a, uint64_t now)
{
    if (a->last_pump_us) {
        double d = (double)(now - a->last_pump_us) / 1000.0;
        if (a->pump_n == 0 || d < a->pump_min) a->pump_min = d;
        if (a->pump_n == 0 || d > a->pump_max) a->pump_max = d;
        a->pump_sum += d;
        ++a->pump_n;
    }
    a->last_pump_us = now;
    if (now - a->pump_window_start >= 1000000u && a->pump_n) {
        a->pump_shown_min = a->pump_min;
        a->pump_shown_max = a->pump_max;
        a->pump_shown_avg = a->pump_sum / a->pump_n;
        a->pump_n = 0;
        a->pump_sum = 0.0;
        a->pump_window_start = now;
    }
}

static void stats_update(app *a, uint64_t now)
{
    if (!a->audio_ok) return;
    sc_engine_stats(a->audio.engine, &a->stats);
    if (a->stats.voices_active > a->voices_max_seen) a->voices_max_seen = a->stats.voices_active;
    float pk[2];
    audio_peaks_take(&a->audio, pk);
    for (int c = 0; c < 2; ++c) {
        a->meter[c] = pk[c] > a->meter[c] * 0.88f ? pk[c] : a->meter[c] * 0.88f;
        if (pk[c] > a->peak_win[c]) a->peak_win[c] = pk[c];
    }
    if (now - a->last_snap_us >= 1000000u) {
        audio_snapshot_take(&a->audio, &a->snap);
        a->peak_shown[0] = a->peak_win[0];
        a->peak_shown[1] = a->peak_win[1];
        a->peak_win[0] = a->peak_win[1] = 0.0f;
        a->last_snap_us = now;
    }
}

static double to_db(float x)
{
    double db = x > 1e-6f ? 20.0 * log10((double)x) : -99.9;
    return db < -99.9 ? -99.9 : db; /* keeps the readout at a fixed width */
}

/* ---- Video --------------------------------------------------------------------- */

static void layout_update(app *a)
{
    int w = 0, h = 0;
    if (SDL_GetRendererOutputSize(a->ren, &w, &h) != 0 || w <= 0 || h <= 0)
        SDL_GetWindowSize(a->win, &w, &h);
    layout_compute(&a->lay, w, h, a->opt.cell);
    hud_set_layout(&a->hud, &a->lay);
    printf("display: output %dx%d, cell %d, grid %dx%d, margins %d,%d%s\n", w, h, a->lay.cell,
           a->lay.cols, a->lay.rows, a->lay.origin_x, a->lay.origin_y,
           a->lay.too_small ? " (below 640x480: showing the too-small message)" : "");
}

static int video_open(app *a)
{
    Uint32 flags = SDL_WINDOW_SHOWN;
    flags |= a->opt.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : SDL_WINDOW_RESIZABLE;
    a->win = SDL_CreateWindow("sidecartridge", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                              a->opt.win_w, a->opt.win_h, flags);
    if (!a->win) {
        fprintf(stderr, "video: cannot create window: %s\n", SDL_GetError());
        return -1;
    }
    a->ren = SDL_CreateRenderer(a->win, -1, SDL_RENDERER_ACCELERATED |
                                (a->opt.fast_input ? 0u : (Uint32)SDL_RENDERER_PRESENTVSYNC));
    if (!a->ren) {
        fprintf(stderr, "video: no accelerated renderer (%s), trying software\n", SDL_GetError());
        a->ren = SDL_CreateRenderer(a->win, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!a->ren) {
        fprintf(stderr, "video: cannot create renderer: %s\n", SDL_GetError());
        return -1;
    }
    SDL_RendererInfo info;
    SDL_GetRendererInfo(a->ren, &info);
    SDL_strlcpy(a->renderer_name, info.name, sizeof a->renderer_name);
    SDL_strlcpy(a->video_driver, SDL_GetCurrentVideoDriver(), sizeof a->video_driver);
    a->vsync = (info.flags & SDL_RENDERER_PRESENTVSYNC) != 0;
    SDL_DisplayMode mode;
    a->refresh_hz = 60;
    if (SDL_GetCurrentDisplayMode(SDL_GetWindowDisplayIndex(a->win), &mode) == 0 && mode.refresh_rate > 0)
        a->refresh_hz = mode.refresh_rate;
    printf("video: driver %s, renderer %s, vsync %s, refresh %d Hz, display mode %dx%d\n",
           a->video_driver, a->renderer_name, a->vsync ? "on" : "off (frame cap by timer)",
           a->refresh_hz, mode.w, mode.h);
    if (hud_init(&a->hud, a->ren) != 0)
        return -1;
    if (ui_init(&a->ui, a->ren, &a->opt, a->refresh_hz) != 0)
        return -1;
    layout_update(a);
    if (a->pm_w && (a->pm_w != a->lay.out_w || a->pm_h != a->lay.out_h))
        printf("display: launcher reported %dx%d but SDL reports %dx%d; using SDL's size\n",
               a->pm_w, a->pm_h, a->lay.out_w, a->lay.out_h);
    return 0;
}

/* Moves to a USB output when one shows up, and keeps the readout's output line fresh. */
static void route_service(app *a, uint64_t now)
{
    if (!a->route_ok || now < a->route_next_us) return;
    a->route_next_us = now + (a->route_tries > 0 ? 700000u : 2000000u);
    if (a->route_tries > 0) {
        char names[ROUTE_MAX_OUTPUTS][ROUTE_NAME_MAX], cur[ROUTE_NAME_MAX] = "";
        int cnt = route_list(names);
        route_get_default(cur, sizeof cur);
        --a->route_tries;
        for (int k = 0; k < cnt; ++k) {
            if (!route_is_usb(names[k])) continue;
            if (strcmp(names[k], cur) != 0)
                printf("route: USB output %s found, making it the default (%s)\n", names[k],
                       route_set_default(names[k]) == 0 ? "ok" : "failed");
            else
                printf("route: USB output %s is already the default\n", names[k]);
            a->route_tries = 0;
            break;
        }
    }
    char cur[ROUTE_NAME_MAX];
    if (route_get_default(cur, sizeof cur) == 0) {
        if (strcmp(cur, a->route_name) != 0) printf("route: output is now %s\n", cur);
        strcpy(a->route_name, cur);
    }
    a->route_volume = route_default_volume();
}

/* The buttons of this screen, as many as fit in the rows from r down. */
static void hud_hints(app *a, int r)
{
    const layout *l = &a->lay;
    char line[96] = "";
    for (int i = 0;; ++i) {
        const ui_binding *b = binding_shown(CTX_HUD, i);
        char keys[40], one[80];
        if (b) {
            binding_keys(b, keys, sizeof keys);
            snprintf(one, sizeof one, "%s %s", keys,
                     binding_label(b, a->transport_playing, a->band_style >= 0));
        }
        size_t have = strlen(line);
        /* A row holds at most `cols` characters and `line` keeps one fewer than its size. */
        size_t room = (size_t)l->cols < sizeof line - 1 ? (size_t)l->cols : sizeof line - 1;
        if (!b || have + strlen(one) + 2 > room) { /* this row is full */
            if (r >= l->rows) return;
            hud_text(&a->hud, 0, r++, C_LABEL, "%s", line);
            have = 0;
            if (!b) return;
        }
        snprintf(line + have, sizeof line - have, "%s%s", have ? "  " : "", one);
    }
}

static void draw_hud(app *a)
{
    hud *h = &a->hud;
    const layout *l = &a->lay;
    hud_clear(h);
    if (l->too_small) {
        hud_too_small(h);
        return;
    }
    int r = 0;
    const sc_stats *st = &a->stats;
    const audio_state *au = &a->audio;

    hud_text(h, 0, r++, C_TITLE, "sidecartridge %s  core %s  DEBUG", SC_APP_VERSION, sc_version());
    hud_text(h, 0, r++, C_VALUE, "screen %dx%d cell %d grid %dx%d", l->out_w, l->out_h, l->cell,
             l->cols, l->rows);
    hud_text(h, 0, r++, C_LABEL, "video %s/%s vsync %s %dHz", a->video_driver, a->renderer_name,
             a->vsync ? "on" : "off", a->refresh_hz);
    if (a->audio_ok) {
        double per_ms = au->period_us / 1000.0;
        uint32_t ov = a->snap.overruns, late = a->snap.late;
        hud_text(h, 0, r++, C_LABEL, "audio %s: %s", au->driver, au->device_name);
        if (a->route_ok) {
            const char *nm = a->route_name;
            if (!strncmp(nm, "alsa_output.", 12)) nm += 12;
            size_t len = strlen(nm);
            if (len > 26) nm += len - 26; /* the end of the name tells outputs apart */
            hud_text(h, 0, r++, a->route_volume >= 0 && a->route_volume < 100 ? C_WARN : C_VALUE,
                     "out %s %d%%", nm, a->route_volume);
        }
        hud_text(h, 0, r++, C_VALUE, "%dHz buf %d = %.2fms (x2 %.2f)", au->have.freq,
                 au->have.samples, per_ms, per_ms * 2.0);
        hud_text(h, 0, r++, a->snap.cb_max_us > au->period_us * 0.5 ? C_HOT : C_GOOD,
                 "cb avg %.0fus max %.0fus %.1f%%/%.1f%%", a->snap.cb_avg_us, a->snap.cb_max_us,
                 100.0 * a->snap.cb_avg_us / au->period_us, 100.0 * a->snap.cb_max_us / au->period_us);
        hud_text(h, 0, r++, ov || late ? C_WARN : C_VALUE, "cb worst %.0fus %.1f%% over %u late %u",
                 a->snap.cb_worst_us, 100.0 * a->snap.cb_worst_us / au->period_us, ov, late);
    } else {
        hud_text(h, 0, r++, C_WARN, "audio: NOT OPEN (see log)");
        r += 3;
    }
    ++r;
    static const char *modes[] = { "off", "1kHz -12dBFS", "silence" };
    if (st->playing)
        hud_text(h, 0, r++, C_GOOD, "PLAYING bar %u beat %u  %.0f bpm", st->bar + 1, st->beat + 1,
                 (double)a->edit.tempo_bpm);
    else
        hud_text(h, 0, r++, C_VALUE, "STOPPED  %.0f bpm", (double)a->edit.tempo_bpm);
    {
        static const char *tiers[] = { "sparse", "groove", "full" };
        hud_text(h, 0, r++, C_TITLE, "band %s %s rich %d drums %s take %d",
                 a->band_style >= 0 ? sc_style_id(a->band_style) : "(demo)",
                 tiers[a->band_tier], a->band_rich, a->band_drums ? "on" : "off", a->band_take);
        hud_text(h, 0, r++, C_LABEL, "chords %s",
                 a->band_prog >= 0 ? sc_progression_id(a->band_prog) : "(demo)");
    }
    hud_text(h, 0, r++, a->test_mode ? C_HOT : C_VALUE, "tone %.2f  test %s",
             (double)a->edit.seats[SC_SEAT_CHORDS].patch.macros[SC_MACRO_TONE], modes[a->test_mode]);
    hud_text(h, 0, r++, st->commands_dropped || a->post_failures ? C_WARN : C_VALUE,
             "voices %u stolen %u drop %u fail %u", st->voices_active, st->voices_stolen,
             st->commands_dropped, a->post_failures);

    int bar_w = l->cols - 2 - 9;
    for (int c = 0; c < 2; ++c) {
        /* full scale is 0 dBFS; the engine limits to 0.95 */
        float m = a->meter[c];
        hud_text(h, 0, r, C_LABEL, c ? "R" : "L");
        hud_bar(h, 2, r, bar_w, m, m > 0.89f ? C_HOT : C_GOOD);
        hud_text(h, l->cols - 8, r, C_VALUE, "%6.1fdB", to_db(a->peak_shown[c]));
        ++r;
    }

    /* Held buttons, by name. */
    {
        static char held[160];
        size_t n = (size_t)snprintf(held, sizeof held, "held:");
        for (int b = 0; b < BTN_COUNT; ++b)
            if (input_held(&a->input, b) && n < sizeof held)
                n += (size_t)snprintf(held + n, sizeof held - n, " %s", button_name(b));
        hud_text(h, 0, r++, C_VALUE, "%s", held);
    }
    hud_text(h, 0, r++, C_LABEL, "poll ms min %.1f max %.1f avg %.1f", a->pump_shown_min,
             a->pump_shown_max, a->pump_shown_avg);
    if (a->input.pad_count)
        hud_text(h, 0, r++, C_LABEL, "pads %d: %s", a->input.pad_count, a->input.pads[0].name);
    else
        hud_text(h, 0, r++, C_LABEL, "pads 0 (keyboard %s)", a->input.keyboard ? "on" : "off");
    hud_text(h, 0, r++, C_LABEL, "last events (ms):");
    for (int i = 0; i < INPUT_HISTORY && r < l->rows - 9; ++i) {
        if (i < a->input.history_count) {
            int idx = (a->input.history_head - 1 - i + INPUT_HISTORY) % INPUT_HISTORY;
            const input_event *e = &a->input.history[idx];
            hud_text(h, 1, r, i == 0 ? C_VALUE : C_LABEL, "%10.3f %-6s %-4s %s",
                     (double)e->t_us / 1000.0, button_name(e->button), e->down ? "down" : "up",
                     e->source == SRC_PAD ? "pad" : e->source == SRC_KEYBOARD ? "kb" : "sim");
        }
        ++r;
    }
    hud_hints(a, r);
}

static int save_screenshot(app *a, const char *path)
{
    int w = a->lay.out_w, h = a->lay.out_h;
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!s) return -1;
    int rc = SDL_RenderReadPixels(a->ren, NULL, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch);
    if (rc == 0) rc = SDL_SaveBMP(s, path);
    SDL_FreeSurface(s);
    if (rc == 0) printf("screenshot: wrote %s (%dx%d)\n", path, w, h);
    else fprintf(stderr, "screenshot: failed: %s\n", SDL_GetError());
    return rc;
}

/* ---- Self test ------------------------------------------------------------------ */

static void self_test_script(app *a, double t, int *step)
{
    /* Simulated presses go through the same behaviour code as real buttons. */
    static const struct { double at; uint8_t button, down; } script[] = {
        { 0.05, BTN_START, 1 }, { 0.10, BTN_START, 0 },
        { 0.50, BTN_SOUTH, 1 }, { 0.50, BTN_NORTH, 1 },
        { 0.80, BTN_SOUTH, 0 }, { 0.80, BTN_NORTH, 0 },
        { 1.00, BTN_UP, 1 },    { 1.05, BTN_UP, 0 },
        { 1.10, BTN_RIGHT, 1 }, { 1.15, BTN_RIGHT, 0 },
        { 1.30, BTN_R2, 1 },    { 1.32, BTN_R2, 0 },   /* output: first listed device */
        { 1.60, BTN_L2, 1 },    { 1.62, BTN_L2, 0 },   /* output: back to the default */
    };
    while (*step < (int)(sizeof script / sizeof script[0]) && t >= script[*step].at) {
        input_event out[INPUT_MAX_EVENTS];
        int n = input_inject(&a->input, script[*step].button, script[*step].down, clock_us(), out);
        for (int i = 0; i < n; ++i)
            on_button(a, &out[i]);
        ++*step;
    }
}

/* --script: a time in ms and an action per line; see options.c. Lines are read as their
 * time comes, so a script can be as long as it likes. */
typedef struct script_run {
    FILE *f;
    int   have;           /* a line is waiting */
    double at;
    char  what[APP_PATH_MAX];
    char  shot[APP_PATH_MAX]; /* save the frame being drawn here */
    int   up_button;      /* released again a moment after a tap, -1 = none */
    double up_at;
    uint64_t up_us;
} script_run;

static void script_press(app *a, int button, int down, uint64_t t_us)
{
    input_event out[INPUT_MAX_EVENTS];
    int n = input_inject(&a->input, button, down, t_us, out);
    for (int i = 0; i < n; ++i)
        on_button(a, &out[i]);
}

/* Returns 0 when the script is over. */
static int script_service(app *a, script_run *s, double ms)
{
    uint64_t t_us = clock_us();
    if (s->up_button >= 0 && ms >= s->up_at) {
        script_press(a, s->up_button, 0, s->up_us);
        s->up_button = -1;
    }
    while (s->up_button < 0 && !s->shot[0]) {
        if (!s->have) {
            char line[APP_PATH_MAX + 32];
            if (!fgets(line, sizeof line, s->f))
                return 0;
            s->have = sscanf(line, " %lf %511[^\r\n]", &s->at, s->what) == 2;
            continue;
        }
        if (ms < s->at)
            return 1;
        s->have = 0;
        if (!strncmp(s->what, "shot ", 5)) {
            memcpy(s->shot, s->what + 5, strlen(s->what + 5) + 1);
            break;
        }
        size_t len = strlen(s->what);
        char sign = len ? s->what[len - 1] : '\0';
        if (sign == '+' || sign == '-')
            s->what[len - 1] = '\0';
        for (int b = 0; b < BTN_COUNT; ++b) {
            if (strcmp(s->what, button_name(b)) != 0)
                continue;
            script_press(a, b, sign != '-', t_us);
            if (sign != '+' && sign != '-') {
                s->up_button = b;
                s->up_at = ms + 50.0;
                s->up_us = t_us + 50000u;
            }
        }
    }
    return 1;
}

static int self_test_report(app *a)
{
    const audio_state *au = &a->audio;
    audio_snapshot s;
    if (a->audio_ok) audio_snapshot_take(&a->audio, &s); else memset(&s, 0, sizeof s);
    printf("\n---- self-test report ----\n");
    printf("version        %s (core %s)\n", SC_APP_VERSION, sc_version());
    printf("screen         %dx%d, cell %d, grid %dx%d\n", a->lay.out_w, a->lay.out_h, a->lay.cell,
           a->lay.cols, a->lay.rows);
    printf("video          %s / %s, vsync %s, %d Hz, frames drawn %llu\n", a->video_driver,
           a->renderer_name, a->vsync ? "on" : "off", a->refresh_hz,
           (unsigned long long)a->frames_drawn);
    if (a->audio_ok) {
        printf("audio          %s: %s\n", au->driver, au->device_name);
        printf("audio format   %d Hz, %d ch, buffer %d frames = %.2f ms%s\n", au->have.freq,
               au->have.channels, au->have.samples, au->period_us / 1000.0,
               a->opt.quiet ? " (output muted)" : "");
        printf("callbacks      %u, avg %.1f us (last window), worst %.0f us = %.1f%% of period\n",
               s.callbacks, a->snap.cb_avg_us, s.cb_worst_us, 100.0 * s.cb_worst_us / au->period_us);
        printf("overruns/late  %u / %u\n", s.overruns, s.late);
        printf("engine         frames %llu, bar %u beat %u, playing %u, voices max %u, stolen %u, "
               "dropped %u\n", (unsigned long long)a->stats.frames_rendered, a->stats.bar + 1,
               a->stats.beat + 1, a->stats.playing, a->voices_max_seen, a->stats.voices_stolen,
               a->stats.commands_dropped);
        printf("songs          posted %u, serial %u, tempo %.0f, tone %.2f\n", a->songs_posted,
               a->stats.song_serial, (double)a->edit.tempo_bpm,
               (double)a->edit.seats[SC_SEAT_CHORDS].patch.macros[SC_MACRO_TONE]);
        printf("peak           L %.1f dBFS, R %.1f dBFS (last window)\n", to_db(a->peak_shown[0]),
               to_db(a->peak_shown[1]));
    } else {
        printf("audio          NOT OPEN\n");
    }
    printf("input poll     min %.2f max %.2f avg %.2f ms\n", a->pump_shown_min, a->pump_shown_max,
           a->pump_shown_avg);
    printf("post failures  %u\n", a->post_failures);

    int ok = a->audio_ok && s.callbacks > 0 && a->stats.frames_rendered > 0 &&
             a->stats.playing && a->voices_max_seen > 0 && a->frames_drawn > 0 &&
             (a->peak_shown[0] > 0.0f || a->meter[0] > 0.0f);
    printf("result         %s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}

/* Puts the default output back to what it was at the start, if that output still exists. */
static void route_go_home(const char *home)
{
    char names[ROUTE_MAX_OUTPUTS][ROUTE_NAME_MAX], cur[ROUTE_NAME_MAX] = "";
    int cnt = route_list(names);
    if (route_get_default(cur, sizeof cur) != 0) cur[0] = '\0';
    const char *now = *cur ? cur : "unknown";
    route_home_plan plan = route_plan_home(home, cur, names, cnt);
    /* The list can be empty or incomplete: it holds a fixed number of names, and listing
     * can fail. An output missing from it may still exist, so ask for it by name. */
    if (plan == ROUTE_HOME_GONE && route_exists(home))
        plan = ROUTE_HOME_SET;
    switch (plan) {
    case ROUTE_HOME_SET:
        printf("route: at exit: default output %s restored to %s\n",
               route_set_default(home) == 0 ? "was" : "could NOT be", home);
        break;
    case ROUTE_HOME_ALREADY:
        printf("route: at exit: default output is still %s, nothing to restore\n", home);
        break;
    case ROUTE_HOME_GONE:
        printf("route: at exit: %s is not there any more, the sound server keeps %s\n", home, now);
        break;
    default:
        printf("route: at exit: the output at the start was not known, left at %s\n", now);
        break;
    }
}

/* ---- Main ---------------------------------------------------------------------- */

static void print_env(void)
{
    static const char *vars[] = { "DISPLAY_WIDTH", "DISPLAY_HEIGHT", "DEVICE_ARCH", "CFW_NAME",
                                  "SDL_AUDIODRIVER", "SDL_VIDEODRIVER" };
    for (size_t i = 0; i < sizeof vars / sizeof vars[0]; ++i) {
        const char *v = SDL_getenv(vars[i]);
        if (v && *v) printf("env: %s=%s\n", vars[i], v);
    }
}

/* Handles every waiting event: quit, devices, window changes and buttons. */
static void pump_events(app *a_)
{
#define a (*a_)
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_QUIT) {
            a.running = 0;
        } else if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE && a.opt.keyboard) {
            a.running = 0; /* desktop quit key */
        } else if ((ev.type == SDL_CONTROLLERBUTTONDOWN || ev.type == SDL_CONTROLLERBUTTONUP) &&
                   ev.cbutton.button == SDL_CONTROLLER_BUTTON_GUIDE) {
            a.guide_held = ev.type == SDL_CONTROLLERBUTTONDOWN;
            if (a.guide_held && input_held(&a.input, BTN_START)) a.running = 0;
        } else if (ev.type == SDL_AUDIODEVICEADDED && !ev.adevice.iscapture) {
            const char *nm = SDL_GetAudioDeviceName((int)ev.adevice.which, 0);
            int startup = clock_us() - a.audio_started_us < 2000000u;
            printf("audio: output device appeared: %s%s\n", nm ? nm : "(unnamed)",
                   startup ? " (present at start)" : "");
            /* A device plugged in while running takes over the output. */
            if (a.route_ok && !startup) {
                a.route_tries = 8; /* the sound server may list it a moment later */
                a.route_next_us = 0;
            } else if (a.audio_ok && !startup && nm) {
                a.out_index = (int)ev.adevice.which;
                audio_switch(&a.audio, nm);
            }
        } else if (ev.type == SDL_AUDIODEVICEREMOVED && !ev.adevice.iscapture) {
            printf("audio: output device removed (id %u, ours %u)\n", (unsigned)ev.adevice.which,
                   (unsigned)a.audio.dev);
            /* Ours went away: fall back to the system default. */
            if (a.audio_ok && ev.adevice.which == a.audio.dev) {
                a.out_index = -1;
                audio_switch(&a.audio, NULL);
            }
        } else if (ev.type == SDL_WINDOWEVENT &&
                   (ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
                    ev.window.event == SDL_WINDOWEVENT_RESIZED)) {
            layout_update(&a);
        } else if (ev.type == SDL_RENDER_TARGETS_RESET || ev.type == SDL_RENDER_DEVICE_RESET) {
            hud_destroy(&a.hud);
            hud_init(&a.hud, a.ren);
            hud_set_layout(&a.hud, &a.lay);
            ui_reset(&a.ui);
        } else {
            input_event out[INPUT_MAX_EVENTS];
            int n = input_handle(&a.input, &ev, clock_us(), out);
            for (int i = 0; i < n; ++i)
                on_button(&a, &out[i]);
        }
    }
#undef a
}

int main(int argc, char **argv)
{
    static app a; /* large; keep it off the stack */
#ifndef _WIN32
    /* The launcher pipes stdout to a log and may kill us; flush every line. */
    setvbuf(stdout, NULL, _IOLBF, 0);
#endif
    printf("sidecartridge %s (core %s)\n", SC_APP_VERSION, sc_version());
    int pr = options_parse(&a.opt, argc, argv);
    if (pr == 1) return 0;
    if (pr == 2) return 2;

    SDL_SetMainReady();
    SDL_version cv, lv;
    SDL_VERSION(&cv);
    SDL_GetVersion(&lv);
    printf("SDL: built with %d.%d.%d, running %d.%d.%d\n", cv.major, cv.minor, cv.patch, lv.major,
           lv.minor, lv.patch);

    if (a.opt.list_audio) {
        if (SDL_Init(0) != 0) return 1;
        audio_list(a.opt.audio_driver);
        SDL_Quit();
        return 0;
    }

    options_print(&a.opt, stdout);
    print_env();
    {
        const char *w = SDL_getenv("DISPLAY_WIDTH"), *h = SDL_getenv("DISPLAY_HEIGHT");
        if (w && h) { a.pm_w = atoi(w); a.pm_h = atoi(h); }
    }

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS | SDL_INIT_TIMER) != 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    clock_init();

    a.band_style = -1;
    a.band_tier = 1;
    a.band_drums = 1;
    a.band_rich = -1; /* the style's own fullness until changed */
    a.band_prog = -1;
    a.band_tone = -1.0f;
    memset(a.chair_role, CHAIR_AS_STYLE, sizeof a.chair_role);
    for (int i = 0; a.opt.style[0] && i < sc_style_count(); ++i)
        if (!strcmp(a.opt.style, sc_style_id(i)))
            a.band_style = i;
    if (a.opt.style[0] && a.band_style < 0)
        fprintf(stderr, "band: unknown style '%s', using the demo\n", a.opt.style);
    for (int i = 0; a.opt.progression[0] && i < sc_progression_count(); ++i)
        if (!strcmp(a.opt.progression, sc_progression_id(i)))
            a.band_prog = i;
    if (a.opt.progression[0] && a.band_prog < 0)
        fprintf(stderr, "band: unknown progression '%s', using the demo\n", a.opt.progression);
    band_apply(&a);
    printf("live notes: South %u, West %u, North %u, East %u (seat %d)\n", a.chord_notes[0],
           a.chord_notes[1], a.chord_notes[2], a.chord_notes[3], LIVE_PART);

    input_init(&a.input, a.opt.face_swap, a.opt.keyboard, a.opt.log_input);

    if (video_open(&a) != 0) {
        SDL_Quit();
        return 1;
    }

    a.audio_ok = audio_open(&a.audio, &a.opt) == 0;
    if (a.audio_ok) {
        a.song_dirty = 1;
        song_service(&a); /* first song goes in before the device starts */
        ui_attach(&a.ui, a.audio.engine, a.audio.have.freq, a.audio.have.samples);
        if (a.opt.quiet) {
            SDL_AtomicSet(&a.audio.mute, 1);
            printf("audio: quiet self-test, output muted (measurements unaffected)\n");
        }
        SDL_PauseAudioDevice(a.audio.dev, 0);
        a.audio_started_us = clock_us();
        a.out_index = -1;
        a.route_ok = !a.opt.self_test && route_available();
        a.route_tries = a.route_ok ? 1 : 0; /* prefer a USB output already present */
        a.route_volume = -1;
        printf("route: sound-server routing %s\n", a.route_ok ? "available" : "not available");
        if (a.route_ok && route_get_default(a.route_home, sizeof a.route_home) != 0)
            a.route_home[0] = '\0';
    } else {
        fprintf(stderr, "audio: running without sound\n");
    }

    a.running = 1;
    uint64_t start = clock_us();
    a.pump_window_start = start;
    a.last_snap_us = start;
    int st_step = 0;
    static script_run script;
    script.up_button = -1;
    if (a.opt.script[0]) {
        script.f = fopen(a.opt.script, "r");
        if (!script.f) fprintf(stderr, "script: cannot open %s\n", a.opt.script);
    }
    uint64_t frame_us = 1000000u / (uint64_t)(a.refresh_hz > 0 ? a.refresh_hz : 60);

    while (a.running) {
        uint64_t now = clock_us();
        pump_measure(&a, now);

        pump_events(&a);

        double t = (double)(clock_us() - start) / 1e6;
        if (script.f) {
            if (!script_service(&a, &script, 1000.0 * t)) a.running = 0;
        } else if (a.opt.self_test) {
            self_test_script(&a, t, &st_step);
            if (t >= a.opt.self_test_seconds) a.running = 0;
        }

        stats_update(&a, now);
        route_service(&a, now);
        band_requests(&a); /* from a direction held on a page */
        song_service(&a);
        const ui_band band = { &a.edit, a.band_style, a.band_tier };
        if (!ui_frame(&a.ui, &a.lay, &band, &a.stats, a.audio_ok))
            draw_hud(&a);
        if (script.shot[0]) {
            save_screenshot(&a, script.shot);
            script.shot[0] = '\0';
        }
        if (!a.running && a.opt.self_test && a.opt.screenshot[0])
            save_screenshot(&a, a.opt.screenshot);
        SDL_RenderPresent(a.ren);
        ++a.frames_drawn;

        if (!a.vsync) {
            /* Frame cap by timer. With fast input the wait is spent reading buttons
             * every millisecond, so a press reaches the engine without waiting for
             * the next frame. */
            for (;;) {
                uint64_t spent = clock_us() - now;
                if (spent >= frame_us || !a.running) break;
                if (!a.opt.fast_input) {
                    SDL_Delay((Uint32)((frame_us - spent) / 1000u));
                    break;
                }
                SDL_Delay(1);
                pump_measure(&a, clock_us());
                pump_events(&a);
            }
        }
    }

    /* Fade out first so neither quitting nor the end of a self-test cuts off sound. */
    if (a.audio_ok)
        audio_fade_out(&a.audio);

    int rc = 0;
    if (a.opt.self_test) {
        a.last_snap_us = 0;
        stats_update(&a, clock_us());
        rc = self_test_report(&a);
    }

    if (script.f) fclose(script.f);
    printf("shutting down\n");
    /* The app moves the system's default output (USB audio, the manual step). Put it
     * back, or the firmware stays on that output after the app has gone. */
    if (a.route_ok)
        route_go_home(a.route_home);
    if (a.audio_ok) {
        SDL_PauseAudioDevice(a.audio.dev, 1);
        audio_close(&a.audio);
    }
    input_shutdown(&a.input);
    hud_destroy(&a.hud);
    ui_destroy(&a.ui);
    SDL_DestroyRenderer(a.ren);
    SDL_DestroyWindow(a.win);
    SDL_Quit();
    return rc;
}
