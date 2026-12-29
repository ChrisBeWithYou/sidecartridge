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
 * Threads: the main thread owns SDL events and rendering; the SDL audio thread owns
 * sc_engine_render. MIDI keyboards are read and played on a thread of their own (midi_in.h). It and the
 * main thread both post to the engine, one at a time, through the desk (desk.h). The firmware's sound server
 * is asked about outputs and volume by one more thread (route_watch.h): no program is started from this one.
 */
#if defined(__linux__)
#define _POSIX_C_SOURCE 200809L /* clock_gettime, for the benchmark */
#endif
#define SDL_MAIN_HANDLED
#include "app.h"
#include "chip_order.h"
#include "style_order.h"
#include "audio.h"
#include "band_state.h"
#include "bindings.h"
#include "chord_edit.h"
#include "chord_flip.h"
#include "desk.h"
#include "feel_tempo.h"
#include "follow.h"
#include "from_top.h"
#include "sc_bench.h"
#include "hud.h"
#include "input.h"
#include "melody.h"
#include "midi_in.h"
#include "motion.h"
#include "hear_fx.h"
#include "printer.h"
#include "route_watch.h"
#include "song_view.h"
#include "song_worker.h"
#include "stage_stills.h"
#include "title_loops.h"
#include "ui.h"
#include "sc/sc.h"

#include <SDL.h>
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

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

#define TONE_STEP    0.05f
#define LIVE_VEL     52000u

/* A chord played so that it is heard, outside the loop. */
typedef struct audition {
    uint8_t  note[CHORD_VOICES], seat;
    int      n;
    int      button;    /* it lasts at least as long as this one is held */
    uint32_t hand;      /* it is the chord held on the low keys, as of this desk.hand_serial; 0 = no */
    int      by_itself; /* the band plays: it waits for the beat and ends on its own */
    uint64_t until_us;  /* and at least until then */
} audition;

/* The start screen's cartridges (title_loops.h). Nothing of this is the song the app has: that one lies
 * under the start screen until START puts the cartridge's band in its place. */
typedef struct title_play {
    int        on;                   /* they are heard: there is a sound output, and the setting says so */
    title_loop loop[SC_ENGINE_COUNT];
    title_band now;                  /* the band of the one plugged in, or about to be */
    int        made;                 /* its chip, -1 = none */
    int        posted;               /* the chip whose band the engine has, -1 = none */
} title_play;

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
    int           leave_asked;      /* this press asked for something of the songs */
    uint64_t      dirty_us;         /* since when the edit copy waits to be posted */
    uint32_t      songs_posted;

    int           transport_playing;
    int           test_mode;
    uint8_t       chord_notes[4]; /* South, West, North, East */
    melody_hold   melody;         /* notes held with R1 */
    midi_in       midi;
    desk          desk;           /* every command goes through it */
    int           keyboards;      /* connected */
    uint64_t      keys_us;        /* the last melody key */
    sc_held_chord hand_now;       /* the chord held last */
    uint32_t      hand_seen;      /* desk.hand_serial */
    int           keys_low, keys_lost; /* low keys are down; they make no chord */
    const char   *midi_say;       /* for the Stage, once it is there */
    uint8_t       lead;           /* seat they play on */
    int           lead_hidden;    /* nobody sits there; the engine's copy has a silent player */
    int           melody_chip;    /* of that player, which is heard too; FX_NO_MELODY without one */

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

    /* What the band was put together from. Together with `chords` it is the song: every change
     * builds `edit` anew from the two. */
    band_state    band;
    /* The progression, the key and the mode, with their history: the one place they are kept. */
    chord_edit    chords;
    chord_flip    flip;                      /* the player's own among the chords one can flip through */
    from_top      top;                       /* whether the next song starts from its first chord */
    follow        follow;                    /* whether that and the tempo go along with the style */
    feel_tempo    feel_tempo;                /* the tempo moved with the feel and is not heard yet */
    float         tempo_next, tempo_played;  /* of the song posted last, and of the one the engine has */
    audition      hear;
    uint32_t      mute_want;                 /* seats asked to be muted live, a bit each. The
                                                engine keeps the mutes, not the song */
    int           fill_held, fill_asked;     /* the fill button is down; a further bar is ordered */
    int           fill_bars;                 /* ordered since it went down */
    uint64_t      fill_us;
    title_play    carts;
    uint32_t      mutes_left;                /* seats whose mute the engine has not taken yet */
    int           mutes_due;                 /* another song: its mutes go to the engine with it */
    int           play_due;                  /* the band starts once that song is posted */
    int           hush;                      /* the engine falls silent: nothing is posted before it has */
    uint64_t      hush_us;

    /* Songs on the card. */
    song_session  songs;
    song_worker   worker;
    uint64_t      worker_us;                 /* when its job began */
    song_doc      seen, doc;                 /* the song as last looked at, and one to compare */

    /* Prints. A live one takes the output over: its song goes in a slot of its own and the
     * edit copy waits until it is done. */
    int           live_print;                /* live_state */
    sc_song       print_song;
    sc_song       notes_song; /* song_to_print() */
    print_job     print_req;
    print_status  print;
    printer       printer;
    hear_fx       effects;                   /* the effect hits, played by the Print page */
    uint32_t      prints_seen;             /* live prints that have ended, as far as was looked */
    uint32_t      print_cut;               /* one was stopped after so many 16ths, whole bars; 0 = none */
    uint64_t      cut_us;                  /* since when that waits for the engine to stop */
    double        result_row, result_nudge;  /* the page as it was when a file was done */

    int           out_index;     /* -1 = system default, else index in SDL's output list */
    uint64_t      audio_started_us;
    /* Output routing through the firmware's sound server, and its volume (see route_watch.h). */
    route_watch   watch;
    route_state   route;         /* as last heard from it; in a script, what the script says */
} app;

typedef enum { LIVE_OFF = 0, LIVE_ASKED, LIVE_RUNNING } live_state;

/* ---- Engine commands -------------------------------------------------------- */

/* 0: the engine has not taken it. */
static const char *drummer_word(const band_state *b)
{
    const drummer_state who = band_drummer(b);
    return who == DRUMMER_OUT ? "off" : who == DRUMMER_PLAIN ? "plain" : "on";
}

static int post(app *a, const sc_cmd *c)
{
    return desk_post(&a->desk, c);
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

/* The same for a button, at the time it moved. */
static void post_played(app *a, uint8_t type, uint8_t seat, uint8_t pitch, uint64_t t_us)
{
    desk_note(&a->desk, type == SC_CMD_NOTE_ON, seat, pitch, (uint16_t)LIVE_VEL, t_us);
}

/* Finds the seat that plays the face buttons and the melody, by the rule the prints of single notes
 * have too, or a free seat for a player nobody sees. */
static uint8_t lead_seat(const sc_song *song, int *hidden)
{
    const sc_seat *s = song->seats;
    int i = sc_song_melody_seat(song);
    *hidden = i < 0 || s[i].role != SC_SEAT_LEAD;
    for (int k = 0; i < 0 && k < SC_MAX_SEATS; ++k) {
        const int seat = ((int)LIVE_PART + k) % SC_MAX_SEATS;
        if (!s[seat].enabled) i = seat;
    }
    return (uint8_t)(i < 0 ? LIVE_PART : i);
}

/* The chip of the melody's player where it is not among the seats, FX_NO_MELODY where it is. */
static int melody_chip_of(const band_state *b, const sc_song *song)
{
    int hidden;
    const uint8_t seat = lead_seat(song, &hidden);
    if (!hidden || song->seats[seat].enabled)
        return FX_NO_MELODY;
    sc_seat player = song->seats[seat];
    band_lead_make(b, song, &player);
    return player.patch.engine;
}

static void lead_find(app *a)
{
    a->lead = lead_seat(&a->edit, &a->lead_hidden);
    a->melody_chip = melody_chip_of(&a->band, &a->edit);
}

/* The player of the melody when no lead sits on the Stage is only in the engine's copy of the song. */
static void lead_hide(const app *a, sc_song *song)
{
    sc_seat *s = &song->seats[a->lead];
    if (a->lead_hidden && !s->enabled)
        band_lead_make(&a->band, song, s);
}

/* The song the Print page is about. A print of the melody's notes has the player who is
 * heard, and the effects are on his chip and go through his echo and room. */
static const sc_song *song_to_print(app *a)
{
    if (!a->lead_hidden || (!print_page_notes(&a->ui.print) && !print_page_effects(&a->ui.print)))
        return &a->edit;
    a->notes_song = a->edit;
    lead_hide(a, &a->notes_song);
    return &a->notes_song;
}

/* The name of what the melody sounds like. */
static const char *lead_sound(const app *a)
{
    sc_seat s = a->edit.seats[a->lead];
    if (!s.enabled)
        band_lead_make(&a->band, &a->edit, &s);
    const char *name = sc_voice_name(s.patch.engine, sc_seat_voice(&s));
    return name ? name : "";
}

/* By hand, so many BPM up or down. */
static void tempo_step(app *a, int steps)
{
    const float t = tempo_by_hand(a->edit.tempo_bpm, steps);
    if (!tempo_differs(t, a->edit.tempo_bpm))
        return;
    a->edit.tempo_bpm = t;
    a->song_dirty = 1;
}

/* The tempo the band is playing at now: another one waits for the bar line like everything else. */
static float tempo_now(const app *a)
{
    return a->stats.playing && a->tempo_played > 0.0f ? a->tempo_played : a->edit.tempo_bpm;
}

/* Whether a changed song should go to the engine now. The engine holds one waiting song and
 * takes it at the bar line, so while the band plays the post waits until shortly before
 * that: everything picked during a bar lands together on the next one, the last choice
 * included. */
static int post_now(const app *a)
{
    if (!a->stats.playing) return 1;
    if (clock_us() - a->dirty_us > 8000000u) return 1; /* never lose an edit to a bad clock */
    double beat = motion_beat_ms(tempo_now(a));
    double left = 4.0 - (double)a->stats.beat - (double)a->stats.tick_in_beat / SC_PPQ;
    return picker_post_window(left * beat);
}

static int send_mute(app *a, int seat, int on, uint8_t quantize)
{
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_SEAT_MUTE;
    c.u.mute.seat = (uint8_t)seat;
    c.u.mute.on = (uint8_t)on;
    c.u.mute.quantize = quantize;
    return post(a, &c);
}

static void post_mute(app *a, int seat, int on, uint8_t quantize)
{
    a->mute_want = (a->mute_want & ~(1u << seat)) | ((uint32_t)on << seat);
    if (send_mute(a, seat, on, quantize))
        a->mutes_left &= ~(1u << seat);
    else
        a->mutes_left |= 1u << seat;
}

static int mute_with_song(void *to, int seat, int on)
{
    app *a = to;
    return send_mute(a, seat, on, a->stats.playing ? SC_QUANT_BAR : SC_QUANT_NOW);
}

/* The engine has taken a slot that was filled for it. */
static void song_posted(app *a, const sc_song *shown, const band_state *b, float tempo)
{
    a->song_pending = 1;
    a->tempo_next = tempo;
    a->serial_at_post = a->stats.song_serial;
    ++a->songs_posted;
    /* one song is posted at a time and each one is adopted, so the count is its serial */
    ui_song_posted(&a->ui, shown, a->songs_posted, b->style, b->tier, b->engine, melody_chip_of(b, shown));
}

/* Posts the edit copy when the previous post has taken effect. */
static void song_service(app *a)
{
    if (!a->audio_ok) return;
    mutes_send(&a->mutes_left, a->mute_want, mute_with_song, a); /* the queue was full */
    if (!a->song_dirty)
        a->dirty_us = clock_us();
    if (a->song_pending && a->stats.song_serial != a->serial_at_post) {
        a->song_pending = 0;
        a->tempo_played = a->tempo_next;
        if (!a->song_dirty)
            feel_tempo_settled(&a->feel_tempo);
        if (a->stats.playing) /* within a frame of its bar line */
            printf("song: %u is in, the loop is at bar %u beat %u\n", (unsigned)a->stats.song_serial,
                   (unsigned)a->stats.bar + 1u, (unsigned)a->stats.beat + 1u);
        a->next_slot ^= 1; /* the slot before the one now playing is free */
    }
    if (a->carts.on && ui_title(&a->ui)) return; /* the cartridges have the engine */
    if (!a->song_dirty || a->song_pending || a->live_print || a->hush || !post_now(a)) return;
    sc_song *slot = &a->slots[a->next_slot];
    *slot = a->edit;
    lead_hide(a, slot);
    sc_song_compile(slot); /* frames are built here, never on the audio thread */
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_SONG;
    c.from_top = a->top.on != 0;
    c.u.song = slot;
    if (post(a, &c)) {
        if (a->stats.playing)
            printf("song: %u posted at bar %u beat %u, %s\n", (unsigned)a->songs_posted + 1u, (unsigned)a->stats.bar + 1u,
                   (unsigned)a->stats.beat + 1u, c.from_top ? "from the top" : "the loop keeps its place");
        from_top_posted(&a->top, &a->chords);
        a->song_dirty = 0;
        a->dirty_us = clock_us(); /* a tempo that is still running is dirty again before the next look */
        song_posted(a, &a->edit, &a->band, slot->tempo_bpm);
        if (a->mutes_due) /* off as well as on */
            a->mutes_left = (1u << SC_MAX_SEATS) - 1u;
        a->mutes_due = 0;
        mutes_send(&a->mutes_left, a->mute_want, mute_with_song, a);
    } /* else again next frame */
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

/* Builds the edited song from the band and the chords. Only the tempo stays as it was. */
static void band_apply(app *a)
{
    band_build(&a->band, &a->chords, a->opt.lineup, &a->edit);
    flip_look(&a->flip, &a->chords, a->band.style);
    lead_find(a);
    chord_notes_from_demo(a);
    a->song_dirty = 1;
    const char *feel = sc_style_feel_id(a->band.style, a->band.feel);
    printf("band: %s, style %s, feel %s, tier %d, richness %d, drums %s, take %d, progression %s\n",
           sc_engine_label((uint8_t)a->band.engine), a->band.style >= 0 ? sc_style_id(a->band.style) : "(demo)",
           feel ? feel : "-", a->band.tier,
           a->band.rich, drummer_word(&a->band), a->band.take, chord_source_name(a->chords.now.source));
    for (int i = 0; i < FX_COUNT; ++i)
        printf("effects: %s %s %d of 100, the style's own %d, song value %d\n", fx_name(i),
               a->band.fx_pick[i] == FX_FOLLOW ? "goes along at" : "set to", fx_now(&a->edit, i), fx_home(&a->edit, i),
               fx_value(&a->edit, i));
    printf("effects: hardware mode %s, %s\n", a->edit.hardware ? "on" : "off", fx_state(&a->edit, a->melody_chip, FX_HARD, 0, a->band.style));
}

static int step_wrap(int v, int d, int lo, int hi) /* lo..hi inclusive */
{
    v += d;
    if (v > hi) v = lo;
    if (v < lo) v = hi;
    return v;
}

/* Somebody new on these seats is heard, from the bar line they come in on. */
static void unmute_new(app *a, uint32_t seats)
{
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (((a->mute_want & seats) >> i) & 1u)
            post_mute(a, i, 0, SC_QUANT_BAR);
}

/* Another style: its own players with its own sounds, nobody muted; and its opening progression as long
 * as the song is the app's. */
static void band_set_style(app *a, int style)
{
    band_restyle(&a->band, style);
    if (follow_style(&a->follow, style, a->band.feel, a->band.drums_next, &a->chords, &a->edit.tempo_bpm)) {
        from_top_new(&a->top);
        printf("follow: the style brings its chords, %.0f bpm\n", (double)a->edit.tempo_bpm);
    }
    unmute_new(a, ~0u);
    band_apply(a);
}

/* The feel has changed and the tempo was `was`: says so when that moved with it, and nothing when not. */
static void tempo_say(app *a, float was, int back)
{
    const float now = a->edit.tempo_bpm;
    const char *feel = sc_style_feel_id(a->band.style, a->band.feel);
    char line[sizeof a->ui.note];
    const int moved = now < was || now > was;
    printf("feel: %s, tempo %.0f%s%.0f\n", feel ? feel : "-", (double)was, moved ? " > " : " stays ", (double)now);
    if (!moved)
        return;
    if (back)
        snprintf(line, sizeof line, "TEMPO BACK TO %.0f", (double)now);
    else if (!(now < a->feel_tempo.from) && !(now > a->feel_tempo.from)) /* a feel in between was never heard */
        snprintf(line, sizeof line, "TEMPO STAYS AT %.0f", (double)now);
    else
        snprintf(line, sizeof line, "TEMPO GOES TO %.0f TO SUIT THE FEEL", (double)now);
    ui_say(&a->ui, line);
}

/* The next chords or the ones before: the row and the Stage's shortcut go the same round. Returns 0 when
 * there are no others. */
static int chords_flip(app *a, int dir)
{
    if (!flip_go(&a->flip, &a->chords, a->band.style, dir)) {
        ui_say(&a->ui, a->band.style < 0 ? "PICK A STYLE: IT BRINGS CHORDS" : "THIS STYLE HAS NO OTHER CHORDS");
        return 0;
    }
    const float was = a->edit.tempo_bpm;
    feel_tempo_chords(&a->feel_tempo, &a->band, &a->chords, &a->edit.tempo_bpm);
    tempo_say(a, was, 0);
    follow_mine(&a->follow);
    from_top_new(&a->top);
    band_apply(a);
    printf("flip: stop %d of %d, '%s'\n", flip_place(&a->flip, &a->chords, a->band.style) + 1,
           flip_stops(&a->flip, a->band.style), flip_name(&a->flip, &a->chords));
    return 1;
}

/* Applies the changes the pages over the Stage ask for. */
static void band_requests(app *a)
{
    picker_request r;
    while (ui_take_request(&a->ui, &r)) {
        switch (r.type) {
        case REQ_ENGINE:
            a->band.engine = chip_step(a->band.engine, r.dir);
            sound_picks_join(a->band.sounds, SC_MAX_SEATS);
            break;
        case REQ_DENSITY:
            if (a->band.tier + r.dir < SC_TIER_SPARSE || a->band.tier + r.dir > SC_TIER_FULL)
                continue;
            a->band.tier += r.dir;
            break;
        case REQ_FEEL: { /* the chords stay, and so does who sits where; the tempo if the feel allows it */
            const float was = a->edit.tempo_bpm;
            if (!feel_tempo_next(&a->feel_tempo, &a->band, &a->edit.tempo_bpm))
                continue;
            follow_tempo(&a->follow, a->edit.tempo_bpm);
            tempo_say(a, was, 0);
            break;
        }
        case REQ_CHORDS:
            if (!chords_flip(a, r.dir))
                label_slide_reset(&a->ui.pick.chords, 0); /* the name stays put */
            continue;
        case REQ_PLAYER: {
            const sc_seat *s = &a->edit.seats[r.seat % SC_MAX_SEATS];
            int role = picker_next_role(s->enabled ? s->role : -1, picker_home_role(r.seat), r.dir);
            a->band.chair_role[r.seat % SC_MAX_SEATS] = (int8_t)(role < 0 ? CHAIR_NOBODY : role);
            unmute_new(a, 1u << r.seat);
            break;
        }
        case REQ_STYLE:
            band_set_style(a, style_step(a->band.style, r.dir));
            continue;
        case REQ_STYLE_FAMILY:
            band_set_style(a, style_jump(a->band.style, r.dir));
            continue;
        case REQ_SOUND:
        case REQ_FAMILY:
        case REQ_FAMILY_PREV:
        case REQ_CHIP:
        case REQ_STYLE_SOUND: {
            const sc_seat *s = &a->edit.seats[r.seat % SC_MAX_SEATS];
            if (s->enabled && sound_pick_change(&a->band.sounds[r.seat % SC_MAX_SEATS], s, a->band.engine,
                                                a->band.style, a->edit.feel, r.type))
                break;
            label_slide_reset(&a->ui.pick.sound, 0); /* nothing else there: the name stays put */
            continue;
        }
        case REQ_FX:
            if (!fx_heard(&a->edit, a->melody_chip, r.seat)) {
                ui_say(&a->ui, r.seat == FX_HARD ? "NOBODY HERE PLAYS AN OLD CHIP" : "NOT HEARD WITH " FX_HARD_NAME " ON");
                picker_effect_refused(&a->ui.pick);
                continue;
            }
            if (r.seat == FX_HARD && hard_change(&a->band.hardware, hard_who(&a->edit, a->melody_chip), r.dir))
                break;
            if (r.seat < FX_COUNT && fx_change(a->band.fx_pick, r.seat, r.dir, fx_home(&a->edit, r.seat)))
                break;
            picker_effect_refused(&a->ui.pick);
            continue;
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
    if (a->route.available) {
        route_watch_step(&a->watch, dir);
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

/* `held`: whole bars the button has been down for. A tap is as loud as the band is busy, holding on
 * makes the drummer dig in. */
static void post_fill(app *a, uint8_t length, int held)
{
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_FILL;
    c.u.fill.length = length;
    c.u.fill.energy = held >= 2 ? 2 : held == 0 && a->band.tier == 0 ? 0 : 1;
    post(a, &c);
}

/* Keeps the drummer filling, a bar at a time, while the button stays down. */
static void fill_service(app *a)
{
    if (!a->fill_held || !a->stats.playing) return;
    const double beat = motion_beat_ms(tempo_now(a));
    const double since = beat * ((double)a->stats.beat + (double)a->stats.tick_in_beat / SC_PPQ);
    if (picker_fill_more(&a->fill_asked, (double)(clock_us() - a->fill_us) / 1000.0, since,
                         4.0 * beat - since))
        post_fill(a, SC_FILL_ONE_BAR, ++a->fill_bars);
}

static void melody_down(app *a, int button, uint64_t t_us)
{
    const int slot = melody_slot(button);
    melody_map map;
    melody_note end;
    if (slot < 0) return;
    melody_map_now(ui_heard_song(&a->ui, &a->edit), ui_heard_frame(&a->ui, &a->edit), a->band.frozen,
                   ui_octave(&a->ui), &map);
    desk_lock(&a->desk); /* keyboards play the same instrument */
    if (melody_press(&a->melody, slot, a->lead, map.pitch[slot], &end) &&
        !desk_holds(&a->desk, end.seat, end.pitch))
        post_played(a, SC_CMD_NOTE_OFF, end.seat, end.pitch, t_us);
    post_played(a, SC_CMD_NOTE_ON, a->lead, map.pitch[slot], t_us);
    desk_unlock(&a->desk);
}

static void melody_up(app *a, int button, uint64_t t_us)
{
    melody_note end;
    desk_lock(&a->desk);
    for (int i = 0; i < MELODY_SLOTS; ++i) /* R1 itself ends them all */
        if ((button == BTN_R1 || melody_button(i) == button) && melody_release(&a->melody, i, &end) &&
            !desk_holds(&a->desk, end.seat, end.pitch))
            post_played(a, SC_CMD_NOTE_OFF, end.seat, end.pitch, t_us);
    desk_unlock(&a->desk);
}

/* ---- MIDI keyboards ------------------------------------------------------------ */

/* What the threads that play have to know of the app. */
static void desk_service(app *a)
{
    const sc_stats *st = &a->stats;
    desk_scene s;
    memset(&s, 0, sizeof s);
    s.deaf = ui_title(&a->ui);
    s.octave = ui_octave(&a->ui);
    s.lead = a->lead;
    s.key_root = a->edit.key_root;
    s.key_mode = a->edit.key_mode;
    if (a->audio_ok && st->playing) {
        const double bpm = a->live_print == LIVE_RUNNING ? (double)a->print.plan.tempo_bpm : (double)tempo_now(a);
        const double beat = 60.0 * (double)a->audio.have.freq / bpm;
        s.beat.playing = 1;
        s.beat.long_us = 60e6 / bpm;
        s.beat.at_us = audio_time_of(&a->audio, (double)st->frames_rendered - beat * (double)st->tick_in_beat / SC_PPQ);
    }
    desk_lock(&a->desk);
    desk_set_scene(&a->desk, &s);
    a->keys_low = a->desk.hand.held || midi_keys_peek(&a->desk.keys) != 0;
    a->keys_lost = a->desk.hand.lost;
    desk_unlock(&a->desk);
}

static void play_log(const desk_line *l)
{
    char name[SC_SYMBOL_MAX];
    sc_chord c;
    if (l->kind == DESK_NOTE) {
        printf("play: seat %u note %u %s, velocity %u, posted %.1f ms after the key for frame %llu\n", (unsigned)l->seat,
               (unsigned)l->pitch, l->on ? "on" : "off", (unsigned)l->velocity,
               (double)(int64_t)(l->posted_us - l->t_us) / 1000.0, (unsigned long long)l->frame);
        return;
    }
    if (l->kind == DESK_RELEASE) {
        printf("play: chord let go\n");
        return;
    }
    memset(&c, 0, sizeof c);
    memcpy(c.h, l->chord.h, sizeof c.h);
    sc_chord_symbol(&c, l->chord.key_root, l->chord.key_mode, SC_SYMBOL_FULL, name, NULL);
    printf("play: chord %s, keys", l->kind == DESK_LOST ? "not found" : name);
    for (int i = 0; i < MIDI_SPLIT; ++i)
        if ((l->keys >> i) & 1u)
            printf(" %d", i);
    if (l->t_us)
        printf(", posted %.1f ms after the first\n", (double)(int64_t)(l->posted_us - l->t_us) / 1000.0);
    else
        printf(", for the next beat\n");
}

/* What the keyboards did, for the log and the screen. It has been played already. */
static void midi_service(app *a)
{
    static const char *const kinds[] = { "nothing", "on", "off", "pedal", "let go", "arrived", "gone", "ignored" };
    const int log = a->opt.log_input[0] || a->opt.script[0];
    midi_event e;
    desk_line l;
    desk_service(a);
    a->keyboards = SDL_AtomicGet(&a->midi.connected);
    while (midi_in_take(&a->midi, &e)) {
        if (log)
            printf("midi: %llu us, keyboard %u, %s, key %u, velocity %u\n", (unsigned long long)e.t_us,
                   (unsigned)e.keyboard, kinds[e.kind], (unsigned)e.note, (unsigned)e.velocity);
        if (e.kind == MIDI_ARRIVED) {
            a->midi_say = "KEYBOARD: CHORDS BELOW MIDDLE C, MELODY ABOVE";
        } else if (e.kind == MIDI_GONE) {
            a->midi_say = "KEYBOARD GONE";
        } else if (e.kind == MIDI_IGNORED && !a->keyboards) {
            a->midi_say = "KEYS IGNORED: THAT DEVICE ALSO PLAYS SOUND";
        } else if (e.kind == MIDI_ON && e.note >= MIDI_SPLIT) {
            a->keys_us = clock_us();
        }
    }
    while (desk_take_line(&a->desk, &l))
        if (log)
            play_log(&l);
    if (a->midi_say && !ui_title(&a->ui)) { /* the start screen has one line, and it is in use */
        ui_say(&a->ui, a->midi_say);
        a->midi_say = NULL;
    }
}

/* ---- Writing chords ------------------------------------------------------------ */

static void hear_end(app *a)
{
    for (int i = 0; i < a->hear.n; ++i) /* one that still waits for its beat is taken back */
        post_live(a, SC_CMD_NOTE_OFF, a->hear.seat, a->hear.note[i]);
    a->hear.n = 0;
}

/* Lets a chord be heard on the chords seat: at once and while `button` is held when the band is
 * stopped, for a beat on the next beat when it plays. Never during a live print, which would have
 * it: the buttons that ask for one do nothing then. */
static void hear_chord(app *a, const sc_chord *c, int button)
{
    audition *h = &a->hear;
    sc_harmony_frame f;
    int seat = sc_song_find_seat(&a->edit, SC_SEAT_CHORDS);
    const int rich = seat >= 0 ? sc_seat_richness(&a->edit, seat) : 0;
    if (seat < 0 || a->edit.seats[seat].muted)
        seat = a->lead; /* nobody at the keys: the lead's sound, which is always there */
    hear_end(a);
    sc_harmony_compile_one(a->edit.key_root, a->edit.key_mode, c, NULL, &f);
    h->n = chord_voicing(&f, rich, h->note);
    h->seat = (uint8_t)seat;
    h->button = button;
    h->hand = 0;
    h->by_itself = a->transport_playing;
    const uint64_t beat = (uint64_t)(1000.0 * motion_beat_ms(tempo_now(a)));
    h->until_us = clock_us() + (h->by_itself ? 2 * beat : beat);
    for (int i = 0; i < h->n; ++i) {
        sc_cmd cmd;
        memset(&cmd, 0, sizeof cmd);
        cmd.type = SC_CMD_NOTE_ON;
        cmd.u.live.seat = h->seat;
        cmd.u.live.pitch = h->note[i];
        cmd.u.live.velocity = LIVE_VEL;
        cmd.u.live.quantize = h->by_itself ? SC_QUANT_BEAT : SC_QUANT_NOW;
        cmd.u.live.length_16ths = h->by_itself ? 4 : 0;
        post(a, &cmd);
    }
}

/* While the band is stopped the engine only remembers a chord held on the low keys, for Start. So it is
 * played like one that is written: at once, and for as long as it is held. One that is still held when the band
 * stops stays silent until a key is struck: who presses stop wants silence. */
static void hear_hand(app *a)
{
    audition *h = &a->hear;
    sc_chord c;
    memset(&c, 0, sizeof c);
    desk_lock(&a->desk);
    const uint32_t serial = a->desk.hand_serial;
    const int held = a->desk.hand.held;
    a->hand_now = a->desk.hand.now;
    memcpy(c.h, a->desk.hand.now.h, sizeof c.h);
    desk_unlock(&a->desk);
    if (h->n && h->hand && (a->transport_playing || a->live_print))
        hear_end(a); /* the band has it now */
    if (serial == a->hand_seen)
        return;
    a->hand_seen = serial;
    const int mine = h->n && h->hand;
    if (held && !a->transport_playing && !a->live_print && !ui_title(&a->ui)) {
        hear_chord(a, &c, -1);
        h->hand = serial;
        if (a->opt.log_input[0] || a->opt.script[0])
            printf("play: the band is stopped, so the chord sounds by itself, %d notes\n", h->n);
    } else if (mine) {
        hear_end(a);
    }
}

static void hear_service(app *a)
{
    audition *h = &a->hear;
    hear_hand(a);
    if (h->hand)
        return;
    if (!h->n || clock_us() < h->until_us)
        return;
    if (h->by_itself)
        h->n = 0;
    else if (!input_held(&a->input, h->button))
        hear_end(a);
}

/* What an edit did to a form, when that is news. */
static int form_say(app *a, const char *fault_before)
{
    char fault[40];
    chord_form_fault(&a->chords, fault, sizeof fault);
    const int news = fault[0] && strcmp(fault, fault_before) != 0;
    if (news)
        ui_say(&a->ui, fault);
    return news;
}

/* Why nothing was done, for what needs no more than a sentence. */
static const char *refusal(chord_result r)
{
    switch (r) {
    case CHORD_MANY:     return "32 CHORDS IS THE MOST";
    case CHORD_NOT_BARS: return "A FORM NEEDS WHOLE BARS";
    case CHORD_SHORT:    return "PARTS NEED 2 BARS OR MORE";
    case CHORD_OFF_BAR:  return "A PART STARTS ON A BAR LINE";
    case CHORD_PARTS:    return "8 PARTS IS THE MOST";
    case CHORD_NO_FORM:  return "NO PARTS YET: SEE FORM OR PART";
    case CHORD_ONLY:     return "NO OTHER PART HAS THIS LETTER";
    case CHORD_ALIKE:    return "THEY ARE ALIKE ALREADY";
    default:             return NULL;
    }
}

/* A press on the Chords screen; ui.gesture says which button it was and what was held with it. */
static void chords_button(app *a, int act, int button)
{
    chord_edit *e = &a->chords;
    const chord_press *p = &a->ui.gesture;
    const int key = KEY_BUTTON(p->key), up = key == BTN_UP ? 1 : -1;
    chord_result r = CHORD_NOTHING;
    const int change = act == ACT_VALUE || act == ACT_AUTO;
    const int whole = change && e->on_key && e->column == KEY_BARS, form = change && e->on_key && e->column == KEY_FORM;
    const int part = change && !e->on_key && e->column == COL_PART;
    char line[sizeof a->ui.note], was[24], is[24], fault[40];
    sc_chord heard;
    memset(&heard, 0, sizeof heard);
    bars_text(chord_edit_bars16(e), was, sizeof was);
    chord_form_fault(e, fault, sizeof fault);

    switch (act) {
    case ACT_PLACE:
        r = p->late ? chord_recolour(e, chord_colour_of(p->hold), &heard)
                    : chord_place(e, key, p->hold == BTN_L2 ? !e->bank : e->bank, p->hold == BTN_SELECT,
                                  chord_colour_of(p->hold), &heard);
        if (r == CHORD_NOTHING)
            return;
        if (r == CHORD_FULL || r == CHORD_LONG)
            ui_say(&a->ui, r == CHORD_LONG ? "32 BARS IS THE MOST" : "LOOP FULL: MOVE THE CURSOR TO REPLACE");
        else
            band_apply(a);
        form_say(a, fault);
        hear_chord(a, &heard, key); /* the face button, also when a late direction coloured it */
        return;
    case ACT_SLOT:     chord_move(e, key); return;
    case ACT_BANK:     chord_lock(e); return;
    case ACT_DETAIL:   chord_detail_toggle(e); return;
    case ACT_POINT:    chord_detail_move(e, key); return;
    case ACT_KEY_LINE: chord_detail_key(e); return;
    case ACT_UNDO:
    case ACT_REDO: {
        const int swap = chord_step_whole(e, act == ACT_REDO);
        const float tempo = a->edit.tempo_bpm;
        feel_tempo_undo(&a->feel_tempo, &a->band, e, act == ACT_REDO, &a->edit.tempo_bpm);
        if (act == ACT_UNDO ? chord_undo(e) : chord_redo(e)) {
            from_top_back(&a->top, e, swap, a->ui.sheet.kind != SHEET_CHORDS); /* the list, or writing */
            hear_end(a);
            tempo_say(a, tempo, act == ACT_UNDO);
            band_apply(a);
            form_say(a, fault);
        } else {
            ui_say(&a->ui, act == ACT_UNDO ? "NOTHING TO UNDO" : "NOTHING TO REDO");
        }
        return;
    }
    case ACT_DELETE:
        r = chord_delete(e);
        if (r == CHORD_DONE) {
            hear_end(a);
            band_apply(a);
            form_say(a, fault);
            return;
        }
        break;
    case ACT_PART:  r = chord_part(e, chord_colour_of(key)); break;
    case ACT_VALUE: r = chord_detail_change(e, up); break;
    case ACT_HALF:  r = chord_detail_half(e, up); break;
    case ACT_AUTO:  r = chord_detail_reset(e); break;
    case ACT_COPY:  r = chord_detail_copy(e); break;
    case ACT_COPY_PART: r = chord_part_copy(e); break;
    default: return;
    }
    if (r == CHORD_NO_SLOT)
        ui_say(&a->ui, "NOTHING TO EDIT");
    if (r == CHORD_FULL)
        ui_say(&a->ui, "LOOP FULL: DELETE A CHORD FIRST");
    if (r == CHORD_LONG)
        ui_say(&a->ui, "32 BARS IS THE MOST");
    if (r == CHORD_ODD) {
        snprintf(line, sizeof line, "CHORD %d CAN'T BE HALVED", chord_edit_odd(e) + 1);
        ui_say(&a->ui, line);
    }
    if (refusal(r))
        ui_say(&a->ui, refusal(r));
    if (r != CHORD_DONE)
        return;
    band_apply(a);
    if (form_say(a, fault) && (whole || part)) /* the marks are kept, the band plays without a form */
        return;
    if (act == ACT_COPY_PART) {
        snprintf(line, sizeof line, "ALL %c LIKE THIS NOW", 'A' + chord_part_letter(e) - 1);
        ui_say(&a->ui, line);
        return;
    }
    if (part)
        return;
    if (form) { /* the new length with it: a loop may have grown */
        form_text(e->now.chord, e->now.count, 0, line, sizeof line);
        text_caps(line);
        ui_say(&a->ui, line);
        return;
    }
    if (whole) { /* the same chords: nothing new to hear */
        bars_text(chord_edit_bars16(e), is, sizeof is);
        snprintf(line, sizeof line, "%s > %s", was, is);
        text_caps(line);
        ui_say(&a->ui, line);
        return;
    }
    if (e->now.count) /* another key is heard on the first chord */
        hear_chord(a, &e->now.chord[e->detail && e->on_key ? 0 : e->cursor], button);
}

/* ---- Songs --------------------------------------------------------------------- */

/* The band starts, after a song that still waits to be posted. */
static void play_begin(app *a)
{
    a->transport_playing = 1;
    if (a->song_dirty)
        song_service(a);
    a->play_due = a->song_dirty && a->audio_ok;
    if (!a->play_due)
        post_simple(a, SC_CMD_PLAY);
}

static void play_service(app *a)
{
    if (!a->play_due || a->song_dirty)
        return;
    a->play_due = 0;
    post_simple(a, SC_CMD_PLAY);
}

/* Nothing sounds from here on, not even an echo. */
static void hush(app *a)
{
    sc_cmd c;
    if (!a->audio_ok)
        return;
    post_simple(a, SC_CMD_LIVE_RESET);
    desk_let_go(&a->desk);
    hush_begin(&c);
    post(a, &c);
    a->hush = 1;
    a->hush_us = clock_us();
}

static void hush_service(app *a)
{
    if (!a->hush || (!hush_done(&a->stats) && clock_us() - a->hush_us < 1000000u))
        return;
    post_simple(a, SC_CMD_STOP);
    a->hush = 0;
}

/* A song that was loaded takes the place of the one there is. It goes to the engine like any other
 * change, at the bar line, and its mutes with it. */
static void song_take_over(app *a, const song_doc *d)
{
    hear_end(a);
    band_from_doc(d, &a->band, &a->chords, &a->edit, &a->mute_want);
    feel_tempo_settled(&a->feel_tempo);
    follow_mine(&a->follow);
    flip_from_doc(&a->flip, &a->chords, d);
    flip_look(&a->flip, &a->chords, a->band.style);
    from_top_new(&a->top);
    a->mutes_due = a->song_dirty = 1;
    lead_find(a);
    chord_notes_from_demo(a);
    printf("songs: opened '%s': %s, style %s, %d chords, %.0f bpm, mutes 0x%02x\n", d->name,
           sc_engine_label((uint8_t)a->band.engine), a->band.style >= 0 ? sc_style_id(a->band.style) : "(demo)",
           a->edit.chord_count, (double)a->edit.tempo_bpm, (unsigned)a->mute_want);
}

typedef enum {
    BEGIN_PLAIN = 0, /* past the start screen, for tests and scripts: the demo, or what the command line says */
    BEGIN_READY,     /* START: a band that plays the opening progression of its style */
    BEGIN_BLANK      /* NEW: no chords */
} begin_kind;

#define READY_STYLE "soul"

static int style_find(const char *id)
{
    for (int i = 0; i < sc_style_count(); ++i)
        if (!strcmp(id, sc_style_id(i)))
            return i;
    return -1;
}

/* A new song. What the command line asks for comes before what each kind has of its own. */
static void song_begin(app *a, begin_kind kind, int engine)
{
    const app_options *o = &a->opt;
    const int prog = kind != BEGIN_BLANK && o->progression[0] ? chord_source_find(o->progression) : CHORD_SOURCE_DEMO;
    float tempo = 0.0f; /* the demo's */
    sc_style_prog own;
    hear_end(a);
    band_init(&a->band, engine);
    a->band.hardware = kind != BEGIN_PLAIN; /* START and NEW sound as their chip did; a saved song as it was */
    chord_edit_init(&a->chords);
    follow_mine(&a->follow);
    flip_new(&a->flip);
    from_top_new(&a->top); /* NEW can be asked for while the band plays */
    int style = o->style[0] ? style_find(o->style) : -1;
    if (o->style[0] && style < 0)
        fprintf(stderr, "band: unknown style '%s', using the %s\n", o->style, kind == BEGIN_READY ? "ready band" : "demo");
    if (kind != BEGIN_BLANK && o->progression[0] && prog < 0)
        fprintf(stderr, "band: unknown progression '%s', using the %s\n", o->progression,
                kind == BEGIN_READY ? "style's" : "demo");
    const bool styled = sc_style_prog_info(prog, &own);
    if (style < 0 && styled)
        style = own.style;
    if (style < 0 && kind == BEGIN_READY)
        style = style_find(READY_STYLE);
    a->band.style = style;
    if (styled) { /* as it was written: its key, a feel it suits, its tempo */
        if (style == own.style)
            band_set_feel(&a->band, own.feels[0]);
        chord_load_with_style(&a->chords, prog, own.key_root);
        tempo = (float)(style == own.style ? sc_style_prog_tempo(prog, a->band.feel, false) : own.tempo_bpm);
    } else if (prog >= 0) {
        chord_load(&a->chords, prog);
    } else if (kind == BEGIN_BLANK) {
        chord_load(&a->chords, CHORD_SOURCE_EMPTY);
    } else if (kind == BEGIN_READY) {
        follow_start(&a->follow, style, a->band.feel, a->band.drums_next, &a->chords, &tempo);
    }
    a->chords.undos = 0; /* that is how it begins */
    a->edit.tempo_bpm = tempo;
    feel_tempo_settled(&a->feel_tempo);
    a->mute_want = 0;
    a->mutes_due = 1;
    session_adopt(&a->songs, "", "", 0);
    if (kind != BEGIN_BLANK)
        session_loose(&a->songs); /* to play with; SAVE makes a song of it */
    band_apply(a);
}

/* A blank song is for writing, so the Chords screen comes with it. */
static void song_begin_blank(app *a, int engine)
{
    song_begin(a, BEGIN_BLANK, engine);
    ui_show(&a->ui, SCREEN_CHORDS);
}

static int printing_now(const app *a)
{
    return a->printer.running || a->live_print != LIVE_OFF;
}

static void songs_watch(app *a);

static void songs_ask(app *a, int ask, const char *file)
{
    songs_watch(a); /* what the presses just before this one changed counts too */
    if (!a->songs.on && ask != ASK_NEW && ask != ASK_HOME) {
        ui_say(&a->ui, "SONGS ARE OFF");
        return;
    }
    char line[LEAVE_TEXT_MAX];
    a->leave_asked = 1;
    switch (session_leave(&a->songs, ask, file, printing_now(a))) {
    case LEAVE_WARN:
        session_leave_text(&a->songs, line);
        ui_say(&a->ui, line);
        break;
    case LEAVE_PRINTING: ui_say(&a->ui, "NOT WHILE A PRINT IS BEING MADE"); break;
    default:
        a->ui.t_note = -1e9; /* the question is answered */
        session_ask(&a->songs, ask, file);
        break;
    }
    if (ask == ASK_SAVE || ask == ASK_COPY) /* somebody wants to keep it, also when the card is full */
        follow_mine(&a->follow);
}

static void songs_say(app *a, session_say what, const song_job *j)
{
    static const char *const text[] = {
        [SAY_SAVED] = "SAVED", [SAY_COPIED] = "YOU ARE NOW IN THE COPY", [SAY_KEPT] = "SAVED AS A COPY",
        [SAY_OPENED] = "", [SAY_DELETED] = "DELETED: R2 BRINGS IT BACK", [SAY_RESTORED] = "IT IS BACK",
        [SAY_NOT_SAVED] = "COULD NOT SAVE: IS THE CARD FULL?",
        [SAY_NOT_LEFT] = "",
        [SAY_NOT_OPENED] = "THIS SONG CANNOT BE READ", [SAY_NOT_DELETED] = "COULD NOT DELETE IT",
        [SAY_NOT_RESTORED] = "COULD NOT BRING IT BACK", [SAY_OFF] = "SONGS ARE OFF",
        [SAY_CHANGED] = "",
    };
    char line[sizeof a->ui.note];
    if (what == SAY_NOTHING || what == SAY_STAYED)
        return;
    if (what == SAY_NOT_LEFT || what == SAY_CHANGED)
        session_leave_text(&a->songs, line);
    else if (what == SAY_OPENED && j->report.warnings) /* this build does not know all that is in it */
        snprintf(line, sizeof line, "NOT ALL OF IT IS UNDERSTOOD: SAVES TO A COPY");
    else if (what == SAY_NOT_OPENED && j->report.error.line > 0)
        snprintf(line, sizeof line, "LINE %d: %.36s", j->report.error.line, j->report.error.text);
    else if (what == SAY_OPENED || what == SAY_SAVED)
        snprintf(line, sizeof line, "%s: %.40s", what == SAY_SAVED ? "SAVED" : "OPENED", j->info.name);
    else
        snprintf(line, sizeof line, "%s", text[what]);
    ui_say(&a->ui, line);
}

static double songs_now(void) { return (double)clock_us() / 1000.0; }

/* The song as it goes into a file. */
static void song_to_doc(const app *a, const char *name, song_doc *d)
{
    band_to_doc(&a->band, &a->chords, &a->edit, a->mute_want, name, d);
    flip_to_doc(&a->flip, &a->chords, a->band.style, d);
}

/* Tells the session what the song is now, when it is not what it was. */
static void songs_watch(app *a)
{
    static char text[SONG_TEXT_MAX];
    if (!a->songs.on)
        return;
    song_to_doc(a, "", &a->doc);
    if (!a->songs.adopt && !memcmp(&a->doc, &a->seen, sizeof a->doc))
        return;
    a->seen = a->doc;
    const size_t n = song_write(&a->doc, text, sizeof text);
    uint64_t h = 1469598103934665603u;
    for (size_t i = 0; i < n; ++i)
        h = (h ^ (unsigned char)text[i]) * 1099511628211u;
    session_content(&a->songs, h, songs_now());
}

static void songs_job_fill(app *a, const song_order *o)
{
    song_job *j = &a->worker.job;
    j->order = *o;
    a->worker_us = clock_us();
    if (o->task == TASK_SAVE || o->task == TASK_SAVE_NEW)
        song_to_doc(a, o->name, &j->doc);
}

/* What there is when the app begins: the last song, or a band; the ready one under the start screen. */
static void songs_begin(app *a, last_song last, int fresh, int title)
{
    const song_job *j = &a->worker.job;
    if (last == LAST_FOUND && !fresh) {
        session_adopt(&a->songs, j->info.file, j->info.name, j->report.warnings > 0);
        song_take_over(a, &j->doc);
    } else {
        song_begin(a, title ? BEGIN_READY : BEGIN_PLAIN, a->opt.engine);
    }
    if (a->songs.on)
        printf("songs: in %s, last song %s\n", j->dir,
               last == LAST_FOUND ? j->info.file : last == LAST_BROKEN ? "cannot be read" : last == LAST_UNKNOWN ? "not known" : "none yet");
}

/* chip: the cartridge that arrives. */
static void title_begin(app *a, last_song last, int saved, int chip)
{
    title_chips(&a->ui.title, chip, a->band.engine);
    a->ui.title.music = a->carts.on;
    a->carts.made = a->carts.posted = -1;
    title_offer(&a->ui.title, a->songs.file[0] != 0, saved);
    if (last == LAST_BROKEN)
        ui_say(&a->ui, "YOUR LAST SONG CANNOT BE READ");
    else if (a->songs.foreign)
        ui_say(&a->ui, "NOT ALL OF IT IS UNDERSTOOD: SAVES TO A COPY");
}

/* Back to the start screen, with everything as it is when the app starts. What was to be kept has been
 * saved, and the last song has been looked for, or there are no songs. */
static void home(app *a)
{
    const int chip = a->band.engine;
    const last_song last = a->songs.on ? a->worker.job.last : LAST_FIRST_TIME;
    if (printing_now(a)) { /* begun since it was asked for */
        ui_say(&a->ui, "NOT WHILE A PRINT IS BEING MADE");
        return;
    }
    melody_up(a, BTN_R1, clock_us());
    for (int i = 0; i < DESK_FACES; ++i)
        desk_face_off(&a->desk, i, clock_us());
    a->fill_held = a->transport_playing = a->play_due = 0;
    songs_begin(a, last, 0, 1);
    hush(a);
    ui_home(&a->ui);
    title_begin(a, last, a->songs.on && a->worker.job.count > 0, chip);
    printf("songs: back on the start screen (songs posted %u, engine serial %u, commands lost %u)\n",
           (unsigned)a->songs_posted, (unsigned)a->stats.song_serial, (unsigned)desk_failures(&a->desk));
}

static void songs_done(app *a)
{
    const song_job *j = &a->worker.job;
    static const char *const did[] = { "", "list", "save", "save new", "load", "delete", "restore", "new",
                                       "last song" };
    printf("songs: %s %s: %s%s%s, %.1f ms\n", did[j->order.task], j->order.task == TASK_LIST ? j->dir : j->order.file,
           j->result == SONG_OK ? "ok" : "FAILED", j->info.file[0] ? ", " : "", j->info.file,
           (double)(clock_us() - a->worker_us) / 1000.0);
    for (int i = 0; i < j->report.warnings && i < (int)(sizeof j->report.warning / sizeof j->report.warning[0]); ++i)
        printf("songs:   line %d: %s\n", j->report.warning[i].line, j->report.warning[i].text);
    if (j->report.error.text[0])
        printf("songs:   line %d: %s\n", j->report.error.line, j->report.error.text);
    sheet_mark mark; /* the lists may change under what they point at */
    ui_mark(&a->ui, &mark);
    if (j->order.task == TASK_LIST)
        session_listed(&a->songs, j->list, j->count);
    songs_watch(a); /* the player went on while the card was at work */
    const session_say what = session_done(&a->songs, j->result, j->info.file[0] ? &j->info : NULL,
                                          j->report.warnings, songs_now());
    ui_find(&a->ui, &mark);
    if (j->order.task == TASK_HOME && what == SAY_NOTHING)
        home(a);
    if (what == SAY_OPENED) {
        song_take_over(a, &j->doc);
        ui_show(&a->ui, SCREEN_STAGE);
        if (ui_title(&a->ui)) { /* picked over the start screen: go */
            ui_cartridge(&a->ui, NULL, -1, 0, 0);
            title_leave(&a->ui.title, (double)(clock_us() - a->ui.t0_us) / 1000.0,
                        a->band.engine); /* its own cartridge comes in */
            play_begin(a);
        }
    }
    if ((what == SAY_DELETED || what == SAY_RESTORED) && ui_title(&a->ui))
        title_offer(&a->ui.title, a->songs.file[0] != 0, a->songs.count > 0);
    songs_say(a, what, j);
}

static void songs_service(app *a)
{
    song_order o;
    if (song_worker_poll(&a->worker))
        songs_done(a);
    songs_watch(a);
    if (a->worker.running)
        return;
    const int task = session_next(&a->songs, songs_now(), a->live_print != LIVE_OFF, a->edit.key_root,
                                  a->edit.key_mode, &o);
    if (task == TASK_NEW) {
        song_begin_blank(a, a->opt.engine);
    } else if (task == TASK_STAY) {
        songs_say(a, SAY_CHANGED, &a->worker.job);
    } else if (task == TASK_HOME && !a->songs.on) {
        home(a);
    } else if (task != TASK_NONE) {
        songs_job_fill(a, &o);
        song_worker_start(&a->worker);
    }
}

/* The last save, before the app ends. It waits for the card: the sound has faded out by now. */
static void songs_close(app *a)
{
    song_order o;
    if (song_worker_wait(&a->worker) && a->worker.job.order.task != TASK_LOAD)
        songs_done(a);
    songs_watch(a);
    if (session_last(&a->songs, a->edit.key_root, a->edit.key_mode, &o) == TASK_NONE)
        return;
    songs_job_fill(a, &o);
    song_job_run(&a->worker.job);
    songs_done(a);
}

/* Before the window opens: the last song, or the ready band. */
static last_song songs_open(app *a, int *saved)
{
    song_job *j = &a->worker.job;
    last_song last = LAST_FIRST_TIME;
    snprintf(j->dir, sizeof j->dir, "%s", a->opt.songs_dir);
    session_init(&a->songs, a->opt.songs_dir[0] != 0);
    if (a->songs.on)
        last = song_job_last(j);
    *saved = j->count;
    songs_begin(a, last, a->opt.fresh, a->opt.start_screen == START_TITLE);
    return last;
}

/* A list of songs opens: what is in the folder now is what it shows. */
static void list_open(app *a, int kind)
{
    session_reread(&a->songs);
    ui_sheet(&a->ui, kind);
}

/* South on the SONG row. */
static void song_row_go(app *a)
{
    char name[SONG_NAME_MAX];
    switch (a->ui.pick.act) {
    case SONG_OPEN:   list_open(a, SHEET_SONGS); break;
    case SONG_SAVE:   songs_ask(a, ASK_SAVE, NULL); break;
    case SONG_COPY:   songs_ask(a, ASK_COPY, NULL); break;
    case SONG_NEW:    songs_ask(a, ASK_NEW, NULL); break;
    case SONG_RENAME:
        snprintf(name, sizeof name, "%s", a->songs.name);
        if (!name[0])
            session_new_name(&a->songs, a->edit.key_root, a->edit.key_mode, name);
        ui_sheet(&a->ui, SHEET_NAME);
        sheet_name_begin(&a->ui.sheet, name, a->ui.sheet.t_open);
        break;
    case SONG_HOME:   songs_ask(a, ASK_HOME, NULL); break;
    default: break;
    }
}

/* South on a sheet: what it points at. */
static void sheet_choose(app *a)
{
    song_sheet *s = &a->ui.sheet;
    char name[SONG_NAME_MAX];
    switch (s->kind) {
    case SHEET_SONGS:
        if (s->song >= a->songs.count)
            break;
        if (a->songs.list[s->song].bad)
            ui_say(&a->ui, a->songs.list[s->song].why[0] ? a->songs.list[s->song].why : "THIS SONG CANNOT BE READ");
        else
            songs_ask(a, ASK_OPEN, a->songs.list[s->song].file);
        break;
    case SHEET_DELETE:
        if (s->song < a->songs.count)
            songs_ask(a, ASK_DELETE, a->songs.list[s->song].file);
        sheet_back(s);
        break;
    case SHEET_CHORDS: {
        const chord_line l = ui_chord_line(&a->ui);
        hear_end(a);
        if (l.song >= 0) {
            const song_info *i = &a->songs.list[l.song];
            chord_take(&a->chords, i->chord, i->chords, i->mode);
            flip_taken(&a->flip, &a->chords, i->name);
        } else {
            chord_load(&a->chords, l.source);
        }
        const float was = a->edit.tempo_bpm;
        feel_tempo_chords(&a->feel_tempo, &a->band, &a->chords, &a->edit.tempo_bpm);
        tempo_say(a, was, 0);
        follow_mine(&a->follow);
        from_top_new(&a->top);
        band_apply(a);
        if (l.source == CHORD_SOURCE_EMPTY && l.song < 0)
            ui_show(&a->ui, SCREEN_CHORDS); /* it says so: write your own. There R2 brings them back */
        break;
    }
    case SHEET_NAME:
        sheet_name_end(s, name);
        session_rename(&a->songs, name, songs_now());
        sheet_back(s);
        break;
    default: break;
    }
}

/* ---- Prints ------------------------------------------------------------------ */

/* The log of a live print: what was asked, every change of phase, and once a second what the
 * engine plays and how loud it is. For finding out why a print was silent on a device. */
static double to_db(float x);

#define CAPTURE_SECONDS 180u
#ifdef _WIN32
#include <direct.h>
#define make_dir(p) _mkdir(p)
#else
#include <sys/stat.h>
#define make_dir(p) mkdir(p, 0777)
#endif

static const char *print_phase_name(uint8_t phase)
{
    static const char *const names[] = { "off", "pre-roll", "loop", "tail", "done" };
    return phase < sizeof names / sizeof names[0] ? names[phase] : "?";
}

static void print_log_asked(const app *a)
{
    const sc_print *p = &a->print_req.p;
    const sc_print_plan *plan = &a->print.plan;
    printf("print: live asked: what %d, loops %u, regions %u, start %u, end %u, drums %u, "
           "count-in %u, pre-roll %u bars / %u ms, stem 0x%02x\n",
           a->ui.print.what, (unsigned)p->loops, (unsigned)p->regions, (unsigned)p->start,
           (unsigned)p->end, (unsigned)p->drums, (unsigned)p->count_in, (unsigned)p->preroll_bars,
           (unsigned)p->preroll_ms, (unsigned)p->stem);
    printf("print: plan: tempo %.4f, pre-roll %llu frames, loop %llu frames x %u, heard seats "
           "0x%02x, wanted mutes 0x%02x, engine mutes 0x%02x\n",
           (double)plan->tempo_bpm, (unsigned long long)plan->preroll_frames,
           (unsigned long long)plan->loop_frames, (unsigned)plan->loops, (unsigned)plan->seats,
           (unsigned)a->mute_want, (unsigned)a->stats.live_mutes);
    for (int i = 0; i < FX_COUNT; ++i)
        printf("print:   %s %d (song value %d)\n", fx_name(i), fx_now(&a->print_song, i), fx_value(&a->print_song, i));
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        const sc_seat *s = &a->print_song.seats[i];
        if (s->enabled || s->print)
            printf("print:   seat %d: role %u, engine %u, voice %u, on %u, print %u, muted %u, "
                   "level %.3f, pattern %u\n",
                   i, (unsigned)s->role, (unsigned)s->patch.engine, (unsigned)s->patch.voice,
                   (unsigned)s->enabled, (unsigned)s->print, (unsigned)s->muted, (double)s->level,
                   (unsigned)s->feel.pattern);
    }
    printf("print: the engine prints notes played from the downbeat on; the melody is on seat %u (%s)\n",
           (unsigned)a->lead, a->lead_hidden ? "nobody sits there" : "the lead's");
    printf("print: engine now: playing %u, phase %s, song pending %d, serial %u\n",
           (unsigned)a->stats.playing, print_phase_name(a->stats.print_phase), a->song_pending,
           (unsigned)a->stats.song_serial);
}

/* With capture_prints: keeps the live print that just ended as a WAV file in the captures
 * folder. It holds what was sent to the sound output from the press on, silence included. An
 * older file is never replaced. */
static void print_capture_save(app *a)
{
    const float *x = NULL;
    const uint32_t n = audio_capture_stop(&a->audio, &x);
    if (n == 0)
        return;
    const unsigned rate = (unsigned)a->audio.have.freq;
    double sum = 0.0, diff = 0.0;
    float pk = 0.0f;
    for (uint32_t i = 0; i < n; ++i) {
        const float l = x[2 * i], r = x[2 * i + 1];
        sum += (double)l * (double)l + (double)r * (double)r;
        if (fabsf(l) > pk) pk = fabsf(l);
        if (fabsf(r) > pk) pk = fabsf(r);
        diff += fabs((double)l - (double)r);
    }
    printf("print: sent to the output: %u frames, peak %.1f dBFS, rms %.1f dBFS, left and right "
           "differ by %.6f (width %u; 0 = they should be the same)\n",
           (unsigned)n, to_db(pk), to_db((float)sqrt(sum / (2.0 * n))), diff / n,
           (unsigned)a->print_song.width);

    char base[SC_PRINT_NAME_MAX], path[APP_PATH_MAX + SC_PRINT_NAME_MAX + 16];
    print_job j = a->print_req;
    wav_file w;
    wav_result res = WAV_CANNOT_OPEN;
    j.kind = PRINT_LIVE;
    j.style = sc_style_id(a->band.style);
    print_job_name(base, &j, &a->print_song, rate, NULL);
    if (make_dir(a->opt.captures_dir) != 0 && errno != EEXIST) {
        printf("print: cannot make the folder %s\n", a->opt.captures_dir);
        return;
    }
    for (int k = 1; k < 1000; ++k) {
        if (k == 1)
            snprintf(path, sizeof path, "%s/%s.wav", a->opt.captures_dir, base);
        else
            snprintf(path, sizeof path, "%s/%s-%d.wav", a->opt.captures_dir, base, k);
        res = wav_open(&w, path, rate, 24, 1);
        if (res != WAV_EXISTS)
            break;
    }
    if (res != WAV_OK) {
        printf("print: could not write %s\n", path);
        return;
    }
    for (uint32_t i = 0; i < n; i += WAV_BLOCK)
        wav_put(&w, x + 2 * (size_t)i, n - i < WAV_BLOCK ? n - i : WAV_BLOCK);
    printf("print: capture %s %s\n", path, wav_close(&w) == 0 ? "written" : "FAILED");
}

static void print_log_service(app *a)
{
    static int      was_live = LIVE_OFF, voices_max;
    static uint8_t  was_phase;
    static uint64_t said_us, asked_us;
    static float    peak_max;
    const sc_stats *st = &a->stats;
    const uint64_t now = clock_us();

    if (a->live_print == LIVE_OFF && was_live == LIVE_OFF)
        return;
    if (was_live == LIVE_OFF) {
        was_phase = st->print_phase;
        asked_us = said_us = now;
        voices_max = 0;
        peak_max = 0.0f;
    }
    if (st->voices_active > voices_max)
        voices_max = st->voices_active;
    for (int c = 0; c < 2; ++c)
        if (a->peak_win[c] > peak_max)
            peak_max = a->peak_win[c];

    const int changed = st->print_phase != was_phase || a->live_print != was_live;
    const int busy = a->live_print == LIVE_ASKED ||
                     (st->print_phase != SC_PRINT_OFF && st->print_phase != SC_PRINT_DONE);
    if (changed || (busy && now - said_us >= 1000000u)) {
        printf("print: %s%5.1f s: app %d, phase %s, playing %u, bar %u beat %u, loop %u/%u, "
               "voices %u (max %d), peak %.1f dBFS, engine mutes 0x%02x, to go %llu, done %u\n",
               changed ? "* " : "  ", (double)(now - asked_us) / 1.0e6, a->live_print,
               print_phase_name(st->print_phase), (unsigned)st->playing, (unsigned)st->bar,
               (unsigned)st->beat, (unsigned)st->print_loop, (unsigned)st->print_loops,
               (unsigned)st->voices_active, voices_max, to_db(peak_max),
               (unsigned)st->live_mutes, (unsigned long long)st->print_frames_to_go,
               (unsigned)st->prints_done);
        if (a->live_print == LIVE_ASKED && now - asked_us >= 1000000u)
            printf("print:   still waiting to start: song pending %d, playing %u, phase %s\n",
                   a->song_pending, (unsigned)st->playing, print_phase_name(st->print_phase));
        said_us = now;
        voices_max = 0;
        peak_max = 0.0f;
    }
    if ((changed && st->print_phase == SC_PRINT_DONE) ||
        (a->live_print == LIVE_OFF && was_live != LIVE_OFF))
        print_capture_save(a);
    was_phase = st->print_phase;
    was_live = a->live_print;
}

/* South on the Print page: starts what it shows, or stops a file that is being written. */
static void print_go(app *a)
{
    const print_page *p = &a->ui.print;
    print_summary sum;
    /* until print_keep() has them it needs that print's song, its job and the notes in the engine */
    const int waiting = a->print_cut && clock_us() - a->cut_us < 1000000u;
    switch (print_page_press(a->printer.running, a->printer.job.live, waiting)) {
    case PRINT_PRESS_STOP:
        printer_stop(&a->printer);
        return;
    case PRINT_PRESS_NOTHING:
        printf("print: not now, %s\n", waiting ? "the stopped one is still to be saved" : "what was played is being saved");
        return;
    case PRINT_PRESS_START:
        break;
    }
    a->print_cut = 0; /* the sound output has gone: nothing will come of that one */
    print_page_summary(p, song_to_print(a), a->mute_want, sc_style_id(a->band.style),
                       (uint32_t)a->audio.have.freq, &sum);
    if (!sum.ok) return; /* the button says why */
    if (print_page_to_file(p)) {
        printer_start(&a->printer, p, song_to_print(a), a->mute_want, sc_style_id(a->band.style),
                      a->opt.prints_dir);
        a->result_row = p->t_row;
        a->result_nudge = p->t_nudge;
        return;
    }
    if (!a->audio_ok) {
        ui_say(&a->ui, "NO SOUND OUTPUT: PRINT TO A FILE");
        return;
    }
    /* Silence first. The song and the print follow once the engine has let go of the last one. */
    print_page_song(&a->edit, a->mute_want, &a->print_song);
    print_page_job(p, &a->print_song, a->mute_want, NULL, &a->print_req);
    lead_hide(a, &a->print_song); /* as in playback; only what is played on it is printed */
    memset(&a->print, 0, sizeof a->print);
    sc_print_plan_make(&a->print_song, &a->print_req.p, (uint32_t)a->audio.have.freq, &a->print.plan);
    a->print.count_in = a->print_req.p.count_in;
    post_simple(a, SC_CMD_STOP);
    a->transport_playing = 0;
    a->live_print = LIVE_ASKED;
    print_log_asked(a);
    if (a->opt.capture_prints) /* the longest live print is far longer; this is what is kept */
        audio_capture_start(&a->audio, CAPTURE_SECONDS);
}

static void print_live_end(app *a)
{
    printf("print: stopped by a button or the page (was %s, engine phase %s)\n",
           a->live_print == LIVE_ASKED ? "waiting to start" :
           a->live_print == LIVE_RUNNING ? "running" : "off",
           print_phase_name(a->stats.print_phase));
    if (a->live_print == LIVE_RUNNING)
        a->print_cut = print_live_cut(a->audio.engine, &a->print.plan, &a->stats);
    a->cut_us = clock_us();
    post_simple(a, SC_CMD_STOP);
    a->live_print = LIVE_OFF;
    a->song_dirty = 1; /* the engine still has the print's song */
}

/* A live print has reached its end, or was stopped after a bar or more: if somebody played in it, it
 * is saved as far as it went in whole bars, and the line alone too.
 * The worker renders both again from the notes, so the audio thread has nothing to do with it. */
static void print_keep(app *a)
{
    const uint8_t phase = a->stats.print_phase;
    print_job job = a->print_req;
    if (a->stats.prints_done != a->prints_seen) {
        a->prints_seen = a->stats.prints_done;
    } else if (a->print_cut && phase != SC_PRINT_PREROLL && phase != SC_PRINT_LOOP && phase != SC_PRINT_TAIL) {
        job.cut_16ths = a->print_cut;
    } else {
        return;
    }
    a->print_cut = 0;
    if (a->printer.running)
        return; /* never: a live print does not start before the worker is done */
    const int n = sc_engine_played(a->audio.engine, a->printer.job.played, SC_PLAYED_MAX);
    if (n < 0)
        printf("print: too many notes were played to save them\n");
    if (printer_start_live(&a->printer, &job, &a->print_song, (uint32_t)a->audio.have.freq, n,
                           sc_style_id(a->band.style), a->opt.prints_dir))
        printf("print: %d notes and releases were played, saving the print and the line alone\n", n);
}

static void print_service(app *a)
{
    const sc_stats *st = &a->stats;
    if (a->audio_ok)
        print_keep(a);
    if (a->live_print == LIVE_ASKED && !a->song_pending && !st->playing &&
        st->print_phase == SC_PRINT_OFF) {
        sc_cmd c;
        sc_song_compile(&a->print_song);
        memset(&c, 0, sizeof c);
        c.type = SC_CMD_SONG;
        c.u.song = &a->print_song;
        if (post(a, &c)) {
            ++a->songs_posted;
            ui_song_posted(&a->ui, &a->edit, a->songs_posted, a->band.style, a->band.tier,
                           a->band.engine, a->melody_chip); /* without the melody's hidden player */
            memset(&c, 0, sizeof c);
            c.type = SC_CMD_PRINT;
            c.u.print = a->print_req.p;
            post(a, &c);
            a->live_print = LIVE_RUNNING;
            printf("print: song and print posted (songs posted %u, engine serial %u, frames %llu)\n",
                   (unsigned)a->songs_posted, (unsigned)st->song_serial,
                   (unsigned long long)st->frames_rendered);
        } else {
            printf("print: the engine did not take the song, trying again\n");
        }
    }
    print_log_service(a);
    a->print.live = a->live_print != LIVE_OFF;
    const int known = a->live_print == LIVE_RUNNING && st->print_phase != SC_PRINT_OFF;
    a->print.downbeat = known ? st->print_downbeat : 0;
    a->print.end = known ? st->print_end : 0;

    printer *w = &a->printer;
    const print_page *p = &a->ui.print;
    const char *const style = sc_style_id(a->band.style);
    if (!p->open || !print_page_effects(p) || !a->audio_ok)
        hear_fx_stop(&a->effects);
    if (a->audio_ok && hear_fx_service(&a->effects, p, song_to_print(a), a->mute_want, style,
                                       (uint32_t)a->audio.have.freq) != 0)
        ui_say(&a->ui, "CANNOT PLAY THE EFFECTS");
    a->print.hearing = a->effects.wanted;
    a->print.sound = a->effects.wanted ? hear_fx_at(&a->effects, &a->print.word, &a->print.sounds) : 0;
    if (printer_poll(w)) {
        a->result_row = p->t_row;
        a->result_nudge = p->t_nudge;
        if (!p->open) {
            char line[sizeof a->ui.note];
            snprintf(line, sizeof line, "%s %s", save_text(w->job.result),
                     w->job.result == SAVE_OK ? w->job.name : "");
            ui_say(&a->ui, line);
        }
    }
    /* the result stays until something else is chosen */
    if (w->has_result && (a->result_row < p->t_row || a->result_nudge < p->t_nudge || !p->open))
        w->has_result = 0;
    a->print.saving = w->running;
    a->print.keeping = w->running && w->job.live;
    a->print.saved = (double)SDL_AtomicGet(&w->permille) / 1000.0;
    a->print.result = w->has_result;
    a->print.name = w->job.name;
    if (!w->running) { /* until then the worker writes them */
        a->print.how = (int)w->job.result;
        a->print.files = w->job.files;
        a->print.folders = w->job.folders;
        a->print.line = w->job.live && w->job.line[0];
    }
}

/* ---- The start screen's cartridges ------------------------------------------------ */

#define CART_AHEAD_MS 60.0 /* a band is posted this long before its cartridge sits, for the frame it sits on.
                              Less than SC_CMD_AHEAD_MS, more than a frame and a buffer */

/* Once, when the app starts. A style or a progression that was asked for is on every chip. */
static void carts_draw(app *a)
{
    title_play *c = &a->carts;
    const app_options *o = &a->opt;
    const uint32_t seed = o->title_seed >= 0 ? (uint32_t)o->title_seed
                                             : (uint32_t)time(NULL) ^ (uint32_t)SDL_GetPerformanceCounter();
    int lines;
    const title_line *line = title_lines(&lines);
    const uint64_t t = clock_us();
    title_loops_draw(line, lines, seed, c->loop);
    printf("title: drawn with seed %u in %.2f ms\n", (unsigned)seed, (double)(clock_us() - t) / 1000.0);
    const int style = o->style[0] ? style_find(o->style) : -1, prog = o->progression[0] ? chord_source_find(o->progression) : -1;
    sc_style_prog own = { 0 };
    const int styled = prog >= 0 && sc_style_prog_info(prog, &own);
    for (int e = 0; e < SC_ENGINE_COUNT; ++e) {
        title_loop *l = &c->loop[e];
        if (style >= 0 || prog >= 0) {
            l->style = style >= 0 ? style : styled ? own.style : style_find(READY_STYLE);
            l->feel = styled && own.style == l->style ? own.feels[0] : 0;
            l->prog = prog >= 0 ? prog : sc_style_prog_opening(l->style, 0);
            l->tempo = prog >= 0 && !styled ? 0.0f : styled && own.style != l->style ? (float)own.tempo_bpm
                                                   : (float)sc_style_prog_tempo(l->prog, l->feel, false);
        }
        printf("title: %s has %s, feel %s, %s, %.0f bpm\n", sc_engine_label((uint8_t)e), sc_style_id(l->style),
               sc_style_feel_id(l->style, l->feel), chord_source_name(l->prog), (double)l->tempo);
    }
    c->made = c->posted = -1;
}

static void cart_make(app *a, int chip)
{
    title_play *c = &a->carts;
    const uint64_t t = clock_us();
    title_band_make(&c->loop[chip], chip, a->opt.lineup, &c->now);
    if (a->opt.progression[0])
        follow_mine(&c->now.follow); /* somebody picked it */
    c->made = chip;
    ui_cartridge(&a->ui, &c->now.song, c->now.band.style, c->now.band.tier, chip);
    printf("title: the band of %s is made, %.2f ms\n", sc_engine_label((uint8_t)chip), (double)(clock_us() - t) / 1000.0);
}

/* The band goes to the engine: from the next bar line on, or from `frame` on, whatever plays there. */
static void cart_post(app *a, int at_bar, uint64_t frame)
{
    title_play *c = &a->carts;
    sc_song *slot = &a->slots[a->next_slot];
    sc_seat *s;
    sc_cmd cmd;
    int hidden;
    *slot = c->now.song;
    s = &slot->seats[lead_seat(slot, &hidden)];
    if (hidden && !s->enabled) /* as lead_hide(): the engine's song is START's to the last byte */
        band_lead_make(&c->now.band, slot, s);
    sc_song_compile(slot);
    memset(&cmd, 0, sizeof cmd);
    cmd.type = SC_CMD_SONG;
    cmd.from_top = 1;
    cmd.frame = frame;
    cmd.u.song = slot;
    if (!post(a, &cmd))
        return; /* again next frame */
    if (!at_bar) {
        memset(&cmd, 0, sizeof cmd);
        cmd.type = SC_CMD_PLAY;
        cmd.frame = frame;
        post(a, &cmd);
    }
    song_posted(a, &c->now.song, &c->now.band, slot->tempo_bpm);
    a->ui.cart.serial = a->songs_posted;
    c->posted = c->made;
    printf("title: %u posted, %s on %s, %s\n", (unsigned)a->songs_posted, sc_style_id(c->now.band.style),
           sc_engine_label((uint8_t)c->made), at_bar ? "for the bar line" : "for when it sits");
}

/* The cartridges fall silent: the notes end, and an echo rings out. */
static void carts_stop(app *a)
{
    if (a->carts.posted < 0)
        return;
    post_simple(a, SC_CMD_STOP);
    a->carts.posted = -1;
    title_silent(&a->ui.title, ui_now(&a->ui));
}

/* Keeps the band of the cartridge that is plugged in playing. */
static void carts_service(app *a)
{
    title_play *c = &a->carts;
    const title_state *t = &a->ui.title;
    const double now = ui_now(&a->ui), seat = title_seat(t);
    if (!ui_title(&a->ui))
        return;
    const int chip = title_wants(t, now);
    if (c->made != chip)
        cart_make(a, chip);
    if (!c->on || a->hush || a->song_pending || a->ui.sheet.kind || c->posted == chip)
        return;
    if (c->posted >= 0 && !t->stopped) {
        cart_post(a, 1, 0);
    } else if (seat >= 0.0 && now >= seat - CART_AHEAD_MS) {
        const uint64_t frame = ui_frame_heard_at(&a->ui, seat);
        cart_post(a, 0, seat > now && frame > a->stats.frames_rendered ? frame : 0);
    }
}

/* START: what the cartridge plays is the song now, and it is still the app's. If it is heard already, it
 * simply goes on. */
static void cart_take(app *a)
{
    title_play *c = &a->carts;
    const int chip = a->ui.title.chip, plays = c->on && c->posted == chip;
    if (c->made != chip)
        cart_make(a, chip);
    hear_end(a);
    a->band = c->now.band;
    a->chords = c->now.chords;
    a->follow = c->now.follow;
    a->edit = c->now.song;
    flip_new(&a->flip);
    flip_look(&a->flip, &a->chords, a->band.style);
    feel_tempo_settled(&a->feel_tempo);
    a->mute_want = a->mutes_left = 0;
    a->mutes_due = !plays;
    session_adopt(&a->songs, "", "", 0);
    session_loose(&a->songs); /* to play with; SAVE makes a song of it */
    lead_find(a);
    chord_notes_from_demo(a);
    printf("title: START takes %s on %s, feel %s, %s, %.0f bpm, %s at bar %u beat %u\n", sc_style_id(a->band.style),
           sc_engine_label((uint8_t)a->band.engine), sc_style_feel_id(a->band.style, a->band.feel),
           chord_source_name(a->chords.now.source), (double)a->edit.tempo_bpm, plays ? "which plays on" : "which begins",
           (unsigned)a->stats.bar + 1u, (unsigned)a->stats.beat + 1u);
    if (plays) {
        from_top_posted(&a->top, &a->chords);
        a->song_dirty = a->play_due = 0;
        a->transport_playing = 1;
        a->ui.title.heard = 1;
        c->posted = -1;
        return;
    }
    carts_stop(a);
    a->ui.cart.serial = a->songs_posted + 1u;
    from_top_new(&a->top);
    a->song_dirty = 1;
    play_begin(a);
}

/* Where the chords are written, said once after the first START: a hint bar is easily overlooked. */
static void write_tip(app *a)
{
    static int said;
    const ui_binding *b = binding_find(CTX_STAGE, BTN_R1, BTN_SELECT);
    char keys[32], line[sizeof a->ui.note];
    if (said || !b)
        return;
    said = 1;
    binding_keys(b, keys, sizeof keys);
    snprintf(line, sizeof line, "%s: write your own chords", keys);
    ui_tip(&a->ui, line);
}

static void button_act(app *a, const input_event *e)
{
    int act = ui_button(&a->ui, e, a->input.mask), fi = face_index(e->button);
    band_requests(a);
    if (!e->down) {
        melody_up(a, e->button, e->t_us);
        if (e->button == BTN_R2)
            a->fill_held = 0;
        if (fi >= 0)
            desk_face_off(&a->desk, fi, e->t_us);
        if (act != ACT_NONE)
            chords_button(a, act, e->button); /* only the Chords screen acts on a button let go */
        return;
    }
    if (act != ACT_HEAR) /* whatever else is pressed, the band is wanted back */
        hear_fx_stop(&a->effects);
    /* What the button does here comes from the binding table (bindings.c). */
    switch (act) {
    case ACT_NOTE:
        if (fi < 0) break;
        desk_face_on(&a->desk, fi, a->lead, a->chord_notes[fi], (uint16_t)LIVE_VEL, e->t_us);
        break;
    case ACT_MELODY: melody_down(a, e->button, e->t_us); break;
    case ACT_FREEZE: /* notes held go on: each button ends the one it began */
        a->band.frozen = !a->band.frozen;
        printf("melody: %s\n", a->band.frozen ? "frozen to the key's scale" : "follows the chord");
        break;
    case ACT_MUTE: {
        const int seat = picker_mute_seat(e->button);
        if (seat >= 0 && a->edit.seats[seat].enabled)
            post_mute(a, seat, !((a->mute_want >> seat) & 1u), SC_QUANT_NOW);
        break;
    }
    case ACT_FILL:
        post_fill(a, SC_FILL_TO_BAR, 0);
        a->fill_bars = 0;
        a->fill_held = 1;
        a->fill_asked = 0;
        a->fill_us = clock_us();
        break;
    case ACT_HOME:
        post_simple(a, SC_CMD_LIVE_RESET);
        desk_let_go(&a->desk);
        a->mute_want = 0;
        ui_say(&a->ui, "EVERYONE IS BACK IN");
        break;
    case ACT_HEAR:
        if (!a->audio_ok)
            ui_say(&a->ui, "NO SOUND OUTPUT");
        else if (!a->printer.running) /* one thing at a time for the processor */
            hear_fx_toggle(&a->effects);
        break;
    case ACT_PRINT_GO:   print_go(a); break;
    case ACT_PRINT_STOP:
        if (a->guide_held && e->button == BTN_START)
            a->running = 0; /* exit chord */
        else
            print_live_end(a);
        break;
    case ACT_PLAY:
        if (a->guide_held) {
            a->running = 0; /* exit chord */
            break;
        }
        if (ui_title(&a->ui)) { /* in the list over the start screen it is one more way to say yes */
            sheet_choose(a);
            break;
        }
        a->transport_playing = !a->transport_playing;
        a->play_due = 0;
        hear_end(a);
        post_simple(a, a->transport_playing ? SC_CMD_PLAY : SC_CMD_STOP);
        break;
    case ACT_BEGIN: /* any button of the start screen */
        if (a->guide_held && e->button == BTN_START) {
            a->running = 0;
            break;
        }
        if (a->ui.title.choice != TITLE_START && a->ui.title.choice != TITLE_EXIT) {
            carts_stop(a);
            a->song_dirty = 1; /* the engine has a cartridge's song */
            if (a->ui.title.choice != TITLE_LOAD)
                ui_cartridge(&a->ui, NULL, -1, 0, 0);
        }
        switch (a->ui.title.choice) {
        case TITLE_LOAD:
            list_open(a, SHEET_SONGS);
            break;
        case TITLE_EXIT:
            a->running = 0;
            break;
        case TITLE_NEW: /* nothing to play yet: the window opens on the Chords screen */
            song_begin_blank(a, a->ui.title.chip);
            break;
        case TITLE_START:
            cart_take(a); /* the last song lay under the start screen; its file stays as it is */
            write_tip(a);
            break;
        default:
            play_begin(a);
            break;
        }
        break;
    case ACT_SONG:     song_row_go(a); break;
    case ACT_SHEET_GO: sheet_choose(a); break;
    case ACT_UNDELETE:
        if (a->songs.on && !a->songs.deleted[0])
            ui_say(&a->ui, "NOTHING DELETED TO BRING BACK");
        else
            songs_ask(a, ASK_RESTORE, NULL);
        break;
    case ACT_TEMPO_UP:
    case ACT_TEMPO_DOWN: /* held on, it runs: ui_tempo_run() */
        if ((a->input.mask >> BTN_UP) & (a->input.mask >> BTN_DOWN) & 1u)
            break;
        tempo_step(a, act == ACT_TEMPO_UP ? 1 : -1);
        feel_tempo_settled(&a->feel_tempo); /* by hand */
        break;
    case ACT_LESS:
    case ACT_MORE: {
        if (a->band.style >= 0) { /* with a band: density tier */
            a->band.tier = step_wrap(a->band.tier, act == ACT_MORE ? 1 : -1, 0, 2);
            band_apply(a);
            break;
        }
        float *tone = &a->edit.seats[SC_SEAT_CHORDS].patch.macros[SC_MACRO_TONE];
        float v = *tone + (act == ACT_MORE ? TONE_STEP : -TONE_STEP);
        if (v < 0.0f) v = 0.0f;
        if (v > 1.0f) v = 1.0f;
        *tone = a->band.tone = floorf(v * 100.0f + 0.5f) / 100.0f;
        a->song_dirty = 1;
        break;
    }
    case ACT_STYLE_PREV:
    case ACT_STYLE_NEXT: { /* with one stop more: no style */
        const int to = step_wrap(style_place(a->band.style), act == ACT_STYLE_NEXT ? 1 : -1, -1, sc_style_count() - 1);
        band_set_style(a, to < 0 ? -1 : style_at(to));
        break;
    }
    case ACT_OUT_PREV: output_step(a, -1); break;
    case ACT_OUT_NEXT: output_step(a, 1); break;
    case ACT_TAKE: /* lands at the next bar */
        if (ui_title(&a->ui))
            break; /* in the list over the start screen nothing plays yet */
        a->band.take = (a->band.take + 1) % 100;
        band_apply(a);
        break;
    case ACT_RICH_LESS:
    case ACT_RICH_MORE:
        a->band.rich = step_wrap(a->band.rich, act == ACT_RICH_MORE ? 1 : -1, -1,
                                 SC_RICHNESS_LEVELS - 1);
        band_apply(a);
        break;
    case ACT_DRUMS:
        band_next_drummer(&a->band);
        band_apply(a);
        ui_say(&a->ui, a->band.drums == DRUMMER_OUT ? "DRUMMER OUT"
                       : a->band.drums == DRUMMER_PLAIN ? "PLAIN DRUMMER: NO FILLS" : "DRUMMER IN");
        break;
    case ACT_FLIP: {
        const float was = a->edit.tempo_bpm;
        if (chords_flip(a, 1)) { /* until it is heard the Stage says NEXT before it */
            const float now = a->edit.tempo_bpm;
            char line[sizeof a->ui.note];
            int n = snprintf(line, sizeof line, "%.40s", flip_name(&a->flip, &a->chords));
            if (now < was || now > was)
                snprintf(line + n, sizeof line - (size_t)n, ", TEMPO %.0f", (double)now);
            ui_say(&a->ui, line);
        }
        break;
    }
    case ACT_FLIP_BACK: {
        const float was = a->edit.tempo_bpm;
        if (chord_flipped(&a->chords))
            feel_tempo_undo(&a->feel_tempo, &a->band, &a->chords, 0, &a->edit.tempo_bpm);
        if (!chord_flip_back(&a->chords)) {
            ui_say(&a->ui, "NOTHING FLIPPED");
            break;
        }
        tempo_say(a, was, 1);
        from_top_back(&a->top, &a->chords, 1, 0);
        follow_mine(&a->follow);
        band_apply(a);
        break;
    }
    case ACT_LIST:     list_open(a, SHEET_CHORDS); break;
    case ACT_TEST_PREV:
    case ACT_TEST_NEXT:
        a->test_mode = (a->test_mode + (act == ACT_TEST_NEXT ? 1 : TEST_MODE_COUNT - 1)) %
                       TEST_MODE_COUNT;
        if (a->audio_ok) SDL_AtomicSet(&a->audio.test_mode, a->test_mode);
        break;
    default:
        chords_button(a, act, e->button); /* or the interface's own, or nothing */
        break;
    }
}

static void on_button(app *a, const input_event *e)
{
    a->leave_asked = 0;
    button_act(a, e);
    if (e->down && !a->leave_asked)
        session_stay(&a->songs);
    follow_look(&a->follow, &a->chords, a->edit.tempo_bpm);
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
    layout_compute(&a->lay, w, h, a->opt.cell, a->opt.edge_margin);
    hud_set_layout(&a->hud, &a->lay);
    const layout *l = &a->lay;
    printf("display: output %dx%d, picture %dx%d times %d at %d,%d, cell %d, grid %dx%d, margins %d,%d%s\n",
           w, h, l->out_w, l->out_h, l->scale, l->view_x, l->view_y, l->cell, l->cols, l->rows,
           l->origin_x, l->origin_y,
           l->too_small ? " (below 640x480: showing the too-small message)" : "");
}

/* Before every frame: the size again, in case the display changed without an event, and where the
 * picture goes. The library sets the view back by itself when a window changes size. The view is set
 * at scale 1, in real pixels. Clearing reaches the bars too, so they take the background's colour. */
static void layout_apply(app *a)
{
    int w = 0, h = 0;
    if (SDL_GetRendererOutputSize(a->ren, &w, &h) == 0 && w > 0 && h > 0 &&
        (w != a->lay.screen_w || h != a->lay.screen_h))
        layout_update(a);
    const layout *l = &a->lay;
    const SDL_Rect view = { l->view_x, l->view_y, l->out_w * l->scale, l->out_h * l->scale };
    SDL_RenderSetScale(a->ren, 1.0f, 1.0f);
    SDL_RenderSetViewport(a->ren, &view);
    SDL_RenderSetScale(a->ren, (float)l->scale, (float)l->scale);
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
    /* On a TV the launcher may still pass the built-in screen's size: only the real one counts. */
    printf("display: --size asked for %dx%d, the real output is %dx%d\n", a->opt.win_w, a->opt.win_h,
           a->lay.screen_w, a->lay.screen_h);
    if (a->pm_w && (a->pm_w != a->lay.screen_w || a->pm_h != a->lay.screen_h))
        printf("display: launcher reported %dx%d but SDL reports %dx%d; using SDL's size\n",
               a->pm_w, a->pm_h, a->lay.screen_w, a->lay.screen_h);
    return 0;
}

/* What the sound server's thread has found out. */
static void route_service(app *a)
{
    route_state *r = &a->route;
    if (route_watch_take(&a->watch, r))
        ui_volume(&a->ui, &r->volume, r->output);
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
                     binding_label(b, a->transport_playing, a->band.style >= 0));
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
    char times[16] = "";
    if (l->scale > 1) snprintf(times, sizeof times, " x%d", l->scale);
    hud_text(h, 0, r++, C_VALUE, "screen %dx%d cell %d%s grid %dx%d", l->screen_w, l->screen_h,
             l->cell, times, l->cols, l->rows);
    hud_text(h, 0, r++, C_LABEL, "video %s/%s vsync %s %dHz", a->video_driver, a->renderer_name,
             a->vsync ? "on" : "off", a->refresh_hz);
    if (a->audio_ok) {
        double per_ms = au->period_us / 1000.0;
        uint32_t ov = a->snap.overruns, late = a->snap.late;
        hud_text(h, 0, r++, C_LABEL, "audio %s: %s", au->driver, au->device_name);
        if (a->route.available) {
            const volume_level *vol = &a->route.volume;
            const char *nm = a->route.name;
            if (!strncmp(nm, "alsa_output.", 12)) nm += 12;
            size_t len = strlen(nm);
            if (len > 26) nm += len - 26; /* the end of the name tells outputs apart */
            hud_text(h, 0, r++, vol->known && !volume_full(vol) ? C_WARN : C_VALUE,
                     "out %s %d%%%s", nm, vol->known ? vol->high : -1, vol->muted ? " muted" : "");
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
        hud_text(h, 0, r++, C_GOOD, "PLAYING bar %u beat %u  %.0f bpm%s", st->bar + 1, st->beat + 1,
                 (double)a->edit.tempo_bpm, tempo_differs(a->edit.tempo_bpm, tempo_now(a)) ? " from the next bar" : "");
    else
        hud_text(h, 0, r++, C_VALUE, "STOPPED  %.0f bpm", (double)a->edit.tempo_bpm);
    {
        static const char *tiers[] = { "sparse", "groove", "full" };
        hud_text(h, 0, r++, C_TITLE, "band %s %s rich %d drums %s take %d",
                 a->band.style >= 0 ? sc_style_id(a->band.style) : "(demo)",
                 tiers[a->band.tier], a->band.rich, drummer_word(&a->band), a->band.take);
        hud_text(h, 0, r++, C_LABEL, "chords %s",
                 chord_source_name(a->chords.now.source));
    }
    hud_text(h, 0, r++, a->test_mode ? C_HOT : C_VALUE, "tone %.2f  test %s",
             (double)a->edit.seats[SC_SEAT_CHORDS].patch.macros[SC_MACRO_TONE], modes[a->test_mode]);
    const uint32_t lost = desk_failures(&a->desk);
    hud_text(h, 0, r++, st->commands_dropped || lost ? C_WARN : C_VALUE,
             "voices %u stolen %u drop %u fail %u", st->voices_active, st->voices_stolen,
             st->commands_dropped, (unsigned)lost);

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
    int w = a->lay.screen_w, h = a->lay.screen_h;
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!s) return -1;
    SDL_RenderSetViewport(a->ren, NULL); /* the whole screen, bars included; set again next frame */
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

/* Everything up to now is done, posted and drawn: the sound may go on to the next line, but not far ahead of the
 * next look at the song either. Only where the clock goes by the sound. */
static void script_done(const script_run *s, uint64_t start_us, uint64_t frame_us)
{
    const uint64_t now = clock_us();
    uint64_t next = now + 2u * frame_us;
    if (s->f && s->up_button < 0 && !s->have) {
        next = now; /* a picture was taken: the line after it has not been read yet */
    } else if (s->f) {
        const double ms = s->up_button >= 0 ? s->up_at : s->at;
        const uint64_t at = start_us + (uint64_t)(1000.0 * ms + 0.999);
        if (at < next)
            next = at > now ? at : now + 1u;
    }
    clock_hold_at(CLOCK_MAIN, next);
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
        uint8_t bytes[MIDI_LINE_BYTES];
        if (midi_line(s->what, bytes) >= 0)
            continue; /* midi_in_play() reads the script too */
        if (volume_script(s->what, &a->route.volume, &a->route.output)) {
            ui_volume(&a->ui, &a->route.volume, a->route.output);
            continue;
        }
        int w, h;
        if (sscanf(s->what, "size %dx%d", &w, &h) == 2)
            SDL_SetWindowSize(a->win, w, h);
        if (!strcmp(s->what, "reset")) { /* what the library says when the textures are gone */
            SDL_Event ev;
            memset(&ev, 0, sizeof ev);
            ev.type = SDL_RENDER_DEVICE_RESET;
            SDL_PushEvent(&ev);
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
    printf("screen         %dx%d, scale %d, cell %d, grid %dx%d\n", a->lay.screen_w, a->lay.screen_h,
           a->lay.scale, a->lay.cell, a->lay.cols, a->lay.rows);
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
    printf("post failures  %u\n", (unsigned)desk_failures(&a->desk));

    int ok = a->audio_ok && s.callbacks > 0 && a->stats.frames_rendered > 0 &&
             a->stats.playing && a->voices_max_seen > 0 && a->frames_drawn > 0 &&
             (a->peak_shown[0] > 0.0f || a->meter[0] > 0.0f);
    printf("result         %s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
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
            if (a.route.available && !startup) {
                route_watch_usb(&a.watch, 8); /* the sound server may list it a moment later */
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

/* --bench: the kitchen-sink benchmark (tools/bench), at the buffer size and rate the app would
 * ask the device for. No window, no sound. */
static double bench_now_us(void)
{
    return (double)SDL_GetPerformanceCounter() * 1.0e6 / (double)SDL_GetPerformanceFrequency();
}

static int bench_run(const app_options *o)
{
    const uint32_t rate = (uint32_t)(o->sample_rate > 0 ? o->sample_rate : 48000);
    const uint32_t block = (uint32_t)(o->buffer_frames > 0 ? o->buffer_frames : 256);
    const double seconds = 20.0;
    sc_config cfg;
    cfg.sample_rate = rate;
    cfg.max_block = block;
    const size_t bytes = sc_engine_size(&cfg), cap = (size_t)(seconds * rate / block) + 2;
    void *mem = malloc(bytes);
    float *scratch = malloc(sizeof(float) * 2u * block);
    double *times = malloc(sizeof(double) * cap);
    int rc = 0;
    if (!mem || !scratch || !times) {
        fprintf(stderr, "bench: out of memory\n");
        rc = 1;
    }
    printf("bench: kitchen sink: 8 seats, full tier, every effect on, voice pool kept full; "
           "%u Hz, blocks of %u frames (%.2f ms), %.0f s of audio per run, engine %u bytes\n",
           (unsigned)rate, (unsigned)block, 1000.0 * block / rate, seconds, (unsigned)bytes);
    for (int v = 0; rc == 0 && v < SC_BENCH_VARIANTS; ++v) {
        sc_bench_result r;
        if (!sc_bench_run((sc_bench_variant)v, rate, block, seconds, mem, bytes, scratch, times, cap,
                          bench_now_us, &r)) {
            fprintf(stderr, "bench: run %d failed\n", v);
            rc = 1;
            break;
        }
        printf("bench: %-10s avg %7.1f us = %5.1f%%, p99 %7.1f us = %5.1f%%, worst %7.1f us = "
               "%5.1f%% of a block; over half %u, over whole %u of %u blocks; %.0fx real time; "
               "voices max %u, stolen %u, seats %u, peak %.1f dBFS\n",
               r.name, r.avg_us, 100.0 * r.avg_us / r.budget_us, r.p99_us,
               100.0 * r.p99_us / r.budget_us, r.worst_us, 100.0 * r.worst_us / r.budget_us,
               (unsigned)r.over_half, (unsigned)r.over, (unsigned)r.blocks, r.budget_us / r.avg_us,
               (unsigned)r.voices_max, (unsigned)r.voices_stolen, (unsigned)r.seats,
               r.peak > 1e-6f ? 20.0 * log10((double)r.peak) : -99.9);
    }
    printf("bench: done\n");
    free(mem);
    free(scratch);
    free(times);
    return rc;
}

/* The processor time this thread has had: without what the system gave to others meanwhile. */
#if defined(__linux__) && defined(CLOCK_THREAD_CPUTIME_ID)
static double bench_own_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return (double)t.tv_sec * 1.0e6 + (double)t.tv_nsec * 1.0e-3;
}
#else
#define bench_own_us NULL
#endif

/* --bench-detail: what is in the slowest blocks of it. */
static int bench_detail_run(const app_options *o)
{
    const uint32_t rate = (uint32_t)(o->sample_rate > 0 ? o->sample_rate : 48000);
    const uint32_t block = (uint32_t)(o->buffer_frames > 0 ? o->buffer_frames : 256);
    int found = 0;
    for (int v = 0; v < SC_BENCH_VARIANTS; ++v) {
        if (strcmp(o->bench_detail, "all") && strcmp(o->bench_detail, sc_bench_name((sc_bench_variant)v)))
            continue;
        found = 1;
        if (!sc_bench_detail((sc_bench_variant)v, rate, block, 20.0, bench_now_us, bench_own_us, stdout)) {
            fprintf(stderr, "bench: out of memory\n");
            return 1;
        }
    }
    if (found)
        return 0;
    fprintf(stderr, "bench: no band is called that. There are: all");
    for (int v = 0; v < SC_BENCH_VARIANTS; ++v)
        fprintf(stderr, ", %s", sc_bench_name((sc_bench_variant)v));
    fprintf(stderr, "\n");
    return 2;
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

    if (a.opt.bench)
        return bench_run(&a.opt);
    if (a.opt.bench_detail[0])
        return bench_detail_run(&a.opt);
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
    if (a.opt.stills[0] || a.opt.stage_cost) {
        const int rc = a.opt.stills[0] ? stage_stills(a.opt.stills, a.opt.style, a.opt.win_w, a.opt.win_h, a.opt.still_frames)
                                       : stage_cost(a.opt.style, a.opt.win_w, a.opt.win_h);
        SDL_Quit();
        return rc;
    }

    if (!a.opt.prints_dir[0]) {
        char *base = SDL_GetBasePath(); /* ends in a separator */
        snprintf(a.opt.prints_dir, sizeof a.opt.prints_dir, "%sprints", base ? base : "");
        SDL_free(base);
    }
    if (!a.opt.captures_dir[0]) {
        char *base = SDL_GetBasePath();
        snprintf(a.opt.captures_dir, sizeof a.opt.captures_dir, "%scaptures", base ? base : "");
        SDL_free(base);
    }
    if (!a.opt.songs_dir[0] && !a.opt.self_test) { /* a test leaves the songs alone */
        char *base = SDL_GetBasePath();
        snprintf(a.opt.songs_dir, sizeof a.opt.songs_dir, "%ssongs", base ? base : "");
        SDL_free(base);
    }
    int saved = 0;
    const last_song last = songs_open(&a, &saved);
    printf("live notes: South %u, West %u, North %u, East %u (seat %d)\n", a.chord_notes[0],
           a.chord_notes[1], a.chord_notes[2], a.chord_notes[3], LIVE_PART);

    input_init(&a.input, a.opt.face_swap, a.opt.keyboard, a.opt.log_input);

    if (video_open(&a) != 0) {
        SDL_Quit();
        return 1;
    }

    a.ui.chords = &a.chords;
    a.ui.songs = &a.songs;
    a.ui.style = &a.band.style;
    a.ui.flip = &a.flip;
    a.ui.following = &a.follow.on;
    a.ui.songs_dir = a.opt.songs_dir;
    desk_init(&a.desk, &a.melody);
    a.audio_ok = audio_open(&a.audio, &a.opt) == 0;
    a.carts.on = a.audio_ok && a.opt.title_sound && ui_title(&a.ui);
    if (ui_title(&a.ui))
        carts_draw(&a);
    title_begin(&a, last, saved > 0, a.band.engine); /* the last song's chip, or the setting's */
    if (a.audio_ok) {
        a.desk.audio = &a.audio;
        a.audio.hear = &a.effects;
        a.song_dirty = 1;
        song_service(&a); /* first song goes in before the device starts */
        ui_attach(&a.ui, a.audio.engine, a.audio.have.freq, a.audio.have.samples);
        if (a.opt.quiet) {
            SDL_AtomicSet(&a.audio.mute, 1);
            printf("audio: quiet self-test, output muted (measurements unaffected)\n");
        }
        if (a.opt.script[0] && !strcmp(a.audio.driver, "dummy")) {
            clock_by_sound(a.audio.have.freq);
            printf("script: no sound device, so its times are those of the sound rendered\n");
        }
        SDL_PauseAudioDevice(a.audio.dev, 0);
        a.audio_started_us = clock_us();
        a.out_index = -1;
        if (a.opt.self_test || !route_watch_start(&a.watch))
            printf("route: sound-server routing not available\n");
    } else {
        fprintf(stderr, "audio: running without sound\n");
    }

    a.midi.act = desk_event;
    a.midi.tick = desk_tick;
    a.midi.user = &a.desk;
    desk_service(&a);
    const int scripted = a.opt.script[0] && midi_in_scripted(a.opt.script);
    if (a.opt.midi > 0 && scripted)
        printf("midi: the script plays the keyboard, so real ones are not listened to\n");
    if (a.opt.midi && a.desk.lock && !scripted)
        midi_in_start(&a.midi, a.opt.midi_audio_devices);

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
        else if (!a.midi.thread) midi_in_play(&a.midi, a.opt.script, start);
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
        midi_service(&a);

        stats_update(&a, now);
        route_service(&a);
        band_requests(&a); /* from a direction held on a page */
        tempo_step(&a, ui_tempo_run(&a.ui, clock_us()));
        hush_service(&a);
        songs_service(&a);
        song_service(&a);
        carts_service(&a);
        play_service(&a);
        fill_service(&a);
        hear_service(&a);
        print_service(&a);
        ui_band band;
        memset(&band, 0, sizeof band);
        band.song = &a.edit;
        band.style = a.band.style;
        band.density = a.band.tier;
        band.engine = a.band.engine;
        band.muted = a.mute_want;
        for (int i = 0; i < FX_COUNT; ++i)
            band.fx_set |= (unsigned)(a.band.fx_pick[i] != FX_FOLLOW) << i;
        band.lead = a.lead;
        band.lead_sound = lead_sound(&a);
        band.lead_hidden = a.lead_hidden;
        band.keys = !a.keyboards ? 0 : KEYS_THERE | (clock_us() - a.keys_us < 120000u ? KEYS_MELODY : 0) |
                                       (a.keys_low ? KEYS_CHORD : 0);
        band.hand_lost = a.keys_lost;
        band.hand_alone = a.hear.n && a.hear.hand;
        band.hand = a.hand_now;
        band.melody_chip = a.melody_chip;
        for (int i = 0; i < MELODY_SLOTS; ++i)
            band.melody |= (unsigned)(a.melody.on[i] != 0) << i;
        band.frozen = a.band.frozen;
        band.print = &a.print;
        band.print_song = song_to_print(&a);
        layout_apply(&a);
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
        script_done(&script, start, frame_us);

        if (!a.vsync) {
            /* Frame cap by timer. With fast input the wait is spent reading buttons
             * every millisecond, so a press reaches the engine without waiting for
             * the next frame. */
            for (;;) {
                uint64_t spent = clock_us() - now;
                if (spent >= frame_us || !a.running || clock_held()) break;
                if (!a.opt.fast_input) {
                    SDL_Delay((Uint32)((frame_us - spent) / 1000u));
                    break;
                }
                SDL_Delay(1);
                pump_measure(&a, clock_us());
                pump_events(&a);
                midi_service(&a);
            }
        }
    }

    for (int i = 0; i < CLOCK_HOLDERS; ++i)
        clock_let_go(i);
    /* Fade out first so neither quitting nor the end of a self-test cuts off sound. */
    if (a.audio_ok)
        audio_fade_out(&a.audio);

    const int alone = midi_in_stop(&a.midi);
    if (a.audio_ok) {
        audio_snapshot s;
        audio_snapshot_take(&a.audio, &s);
        printf("sound: %u buffers of %.2f ms, the slowest took %.0f%% of its time, %u took too long, %u came late\n", s.callbacks,
               a.audio.period_us / 1000.0, 100.0 * s.cb_worst_us / a.audio.period_us, s.overruns, s.late);
    }
    if (a.audio_ok && (a.opt.log_input[0] || a.opt.script[0]))
        printf("play: the audio callback came up to %.1f ms before its time; notes allow for %.1f\n",
               (double)SDL_AtomicGet(&a.audio.clock_early_us) / 1000.0, AUDIO_AHEAD_US / 1000.0);

    int rc = 0;
    if (a.opt.self_test) {
        a.last_snap_us = 0;
        stats_update(&a, clock_us());
        rc = self_test_report(&a);
    }

    songs_close(&a);
    printer_close(&a.printer);
    if (script.f) fclose(script.f);
    printf("shutting down\n");
    /* The app moves the system's default output (USB audio, the manual step). Put it
     * back, or the firmware stays on that output after the app has gone. */
    route_watch_stop(&a.watch);
    if (a.audio_ok) {
        desk_lock(&a.desk);
        a.desk.audio = NULL;
        desk_unlock(&a.desk);
        SDL_PauseAudioDevice(a.audio.dev, 1);
        audio_close(&a.audio);
    }
    hear_fx_close(&a.effects);
    input_shutdown(&a.input);
    if (alone)
        desk_close(&a.desk);
    hud_destroy(&a.hud);
    ui_destroy(&a.ui);
    SDL_DestroyRenderer(a.ren);
    SDL_DestroyWindow(a.win);
    SDL_Quit();
    return rc;
}
