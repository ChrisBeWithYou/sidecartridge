/* sidecartridge core: internal types shared by the engine's translation units.
 * Not part of the public contract. Tests may include it through sc_core_internal.
 */
#ifndef SC_INTERNAL_H
#define SC_INTERNAL_H

#include "sc/sc.h"
#include "sc/sc_engine_api.h"
#include "band/band_plan.h"
#include "sc/sc_events.h"
#include "sc_amounts.h"
#include "sc_echo.h"
#include "sc_ensemble.h"
#include "sc_hardware.h"
#include "sc_harmony.h"
#include "sc_probe.h"
#include "sc_ring.h"
#include "sc_rng.h"
#include "sc_room.h"
#include "sc_shape.h"
#include "sc_stereo.h"
#include "sc_tape.h"
#include "sc_tone.h"
#include "sc_vinyl.h"

#define SC_VERSION_STRING "0.1.0"

#define SC_CHUNK        256  /* internal processing span, frames */
#define SC_EVENT_CAP    512  /* pending note events */
#define SC_TICKS_PER_BAR SC_TICKS_PER_BAR_44
#define SC_STEP_TICKS   SC_TICKS_PER_16
#define SC_MIX_CENTRE   0.70710678f  /* equal-power centre: cos(pi/4) */
/* How loud the band leaves the engine: +6 dB on the finished mix, for the line input of a sampler. Applied
 * once, in master() in sc_engine.c. A power of two, so it is exact: below the limiter every sample is just
 * twice what it was. Another value can be given to a build to compare (1.0f: the level before this). */
#ifndef SC_OUTPUT_GAIN
#define SC_OUTPUT_GAIN  2.0f
#endif

/* ---- Song timing helpers (sc_song.c) ------------------------------------ */

/* Tempo clamped to a safe range. */
double  sc__song_bpm(const sc_song *s);
int     sc__song_chord_count(const sc_song *s);
/* Total ticks of the loop, clamped to SC_MAX_LOOP_BARS; an empty song counts as one
 * silent bar. */
int64_t sc__song_total_ticks(const sc_song *s);
/* Frame of `tick` measured from the loop start: double precision, rounded once.
 * sc_song_loop_frames() is exactly sc__tick_frames(s, sr, total_ticks). */
int64_t sc__tick_frames(const sc_song *s, uint32_t sr, int64_t tick);
/* Its inverse: the last tick whose frame is at or before `rel` (0 or more). */
int64_t sc__tick_at(const sc_song *s, uint32_t sr, int64_t rel);

/* ---- Chord model (sc_chord.c) -------------------------------------------- */

/* Signature of everything the harmony frames depend on; sc_song_compile() stores
 * it in frames_sig. */
uint32_t sc__song_frames_sig(const sc_song *s);
/* sc_song_compile() for a song that has its first chord in every slot. */
void     sc__song_compile_same(sc_song *s);

/* ---- Feel (sc_feel.c) ---------------------------------------------------- */

/* Applies a seat's feel to notes generated for one step: velocity (from the accent if the
 * note has none, else the note's own, scaled so that full scale is a strong accent),
 * length_pct, and loose_ms as a bounded offset from the stateless note hash (never
 * early on an anchor note). Pure: the same notes always get the same result. */
void sc_feel_apply(const sc_feel *feel, sc_note *notes, int count, uint32_t take_seed,
                   uint32_t sample_rate);
/* Its velocity and length half: offsets are left alone. */
void sc_feel_dynamics(const sc_feel *feel, sc_note *notes, int count);
/* The length alone, where the velocities are final (band/band_dynamics.h). */
void sc_feel_lengths(const sc_feel *feel, sc_note *notes, int count);

/* ---- The instrument bank (sc_voices.c) */
uint8_t sc__voice_home(uint8_t engine, uint8_t id);
bool    sc__seat_set_bank(sc_seat *seat, uint8_t id);

/* ---- Voices (sc_voice.c) ------------------------------------------------- */

typedef struct sc_voice {
    union {
        uint8_t     bytes[SC_VOICE_STATE_MAX];
        double      align_d;
        uint64_t    align_u;
    } state;
    const sc_engine_api *api;
    int64_t  off_frame;     /* absolute frame of the scheduled note off; INT64_MAX = none */
    uint64_t start_order;
    uint64_t release_order;
    uint8_t  active;
    uint8_t  released;
    uint8_t  live;          /* started by SC_CMD_NOTE_ON */
    uint8_t  seat;          /* index into sc_song.seats: which buffer it mixes into */
    uint8_t  pitch;
    uint8_t  engine;
    uint8_t  hardware;      /* the note began in hardware mode */
    uint32_t fade_len;      /* 0, or fading to silence over this many frames on top of the
                               engine's own release */
    uint32_t fade_left;
    float    place, place_to; /* in the seat's own width, -1 left .. 1 right (sc_stereo.h) */
    float    move_step;       /* on the way there for move_left more frames */
    uint32_t move_left;
    float    room;            /* a drum: how much of it its seat sends to the room (sc_room.h) */
    int64_t  grid;            /* of a sequenced note, as in its sc_event */
    uint8_t  layer;
    sc_arp   arp;             /* count 0: a plain note */
    uint32_t arp_hz;
    int64_t  arp_step;        /* the one it stands on, from note on, */
    int64_t  arp_age;         /* and the frames it has played */
} sc_voice;

typedef struct sc_voice_pool {
    sc_voice voices[SC_MAX_VOICES];
    uint64_t order;
    uint32_t stolen;
    uint32_t sample_rate;
} sc_voice_pool;

void      sc_voice_pool_init(sc_voice_pool *p, uint32_t sample_rate);
/* Returns a voice already started, stealing if needed. Never NULL.
 * Same-pitch re-strike: a voice of this seat still holding `pitch` (same live/sequenced
 * kind) is released first. With voice_cap > 0 and the seat already holding that many
 * voices (released ones, already fading, do not count), the seat's own oldest held voice is
 * taken. `role` goes to the
 * engine's note_on. `place`: left or right within the seat, +-SC_PLACE_FULL. */
sc_voice *sc_voice_start(sc_voice_pool *p, const sc_patch *patch, uint8_t seat, uint8_t role,
                         uint8_t voice_cap, uint8_t pitch, uint16_t velocity,
                         int64_t off_frame, bool live, int8_t place);
/* Right after sc_voice_start(): whether the note is played in hardware mode. */
void      sc_voice_set_hardware(sc_voice *v, bool on);
/* And, for a timed effect sound, how long it lasts. Any other `role`, and a note without an end, is left alone. */
void      sc_voice_set_span(sc_voice *v, uint8_t role, int64_t frames);
/* And how it glides; no frames: not at all. */
void      sc_voice_set_glide(sc_voice *v, int semis, int64_t frames);
/* After these two: the note is a whole chord (sc_arp.h). A plain note is left as it is. */
void      sc_voice_set_arp(sc_voice *v, const sc_arp *arp);
/* As the engine's render(), with the steps of such a note on their exact frames. */
bool      sc_voice_render(sc_voice *v, uint32_t sample_rate, float *buf, uint32_t frames);
void      sc_voice_release(sc_voice_pool *p, sc_voice *v);
/* Ends what the band plays in a seat within a few milliseconds: a note that glides takes over from it, and
 * two low notes a little apart would beat. */
void      sc_voice_hand_over(sc_voice_pool *p, uint8_t seat);
/* Releases the voice and ends it `frames` later. A fade already running goes on. */
void      sc_voice_fade(sc_voice_pool *p, sc_voice *v, uint32_t frames);
int       sc_voice_count_active(const sc_voice_pool *p);

/* ---- Event queue and sequencer (sc_seq.c) -------------------------------- */

enum { SC_EV_NOTE = 1, SC_EV_MARKER };

typedef struct sc_event {
    int64_t  frame;
    int64_t  off_frame;     /* SC_EV_NOTE: absolute note-off frame */
    int64_t  origin;        /* SC_EV_MARKER: loop origin of the adopted song */
    int64_t  grid;          /* SC_EV_NOTE: frame it is written at, without its feel offset */
    uint16_t velocity;
    uint8_t  type;
    uint8_t  seat;
    uint8_t  pitch;
    uint8_t  slot;          /* SC_EV_MARKER: song slot becoming audible */
    uint8_t  from_top;      /* SC_EV_MARKER: its loop starts here, the old song's notes end */
    int8_t   place;         /* SC_EV_NOTE: of a note in its chord; a drum has its own */
    uint8_t  layer;         /* SC_EV_NOTE: 0 = the loop, else the id of a held chord (sc_hold.c) */
    uint8_t  added;         /* SC_EV_NOTE: struck because the chord changes there, not by the part */
    uint8_t  let_go;        /* SC_EV_MARKER: seats whose held notes end here (mask) */
    int64_t  order;         /* among events of one frame: the step and seat it was made for */
    int32_t  glide_frames;  /* SC_EV_NOTE: how long it glides, 0 = not */
    int8_t   glide_semis;   /* SC_EV_NOTE: from how far off its pitch */
    uint8_t  takes_over;    /* SC_EV_NOTE: the seat's notes before it end here (SC_NOTE_LEGATO) */
    sc_arp   arp;           /* SC_EV_NOTE: as in its sc_note */
} sc_event;

typedef struct sc_event_queue {
    sc_event ev[SC_EVENT_CAP];
    uint32_t count;
    uint32_t dropped;
} sc_event_queue;

void sc_queue_clear(sc_event_queue *q);
/* Sorted by frame, then by `order`, then as they came. The generator makes the loop's notes in that
 * order anyway; those of a held chord come later or earlier depending on the block size. */
bool sc_queue_push(sc_event_queue *q, const sc_event *ev);
void sc_queue_pop(sc_event_queue *q);
/* Takes out every note that would sound at `frame` or later. */
void sc_queue_cut(sc_event_queue *q, int64_t frame);
/* A song starts from its top at or before `pos`. */
bool sc_queue_restarts(const sc_event_queue *q, int64_t pos);

/* The generator runs ahead of the audio cursor by the look-ahead and turns the
 * song into timed note events. */
typedef struct sc_gen {
    int64_t  loop_origin;   /* absolute frame of tick 0 of the current iteration */
    int64_t  first;         /* no note sounds before this: where a song came in from its top */
    int64_t  tick;          /* next step to generate, within the loop */
    int64_t  total_ticks;
    int64_t  chord_start[SC_MAX_CHORDS + 1];
    int      chord_count;
    uint8_t  slot;          /* song slot being generated */
    uint8_t  running;
    sc_band_plan plan;
} sc_gen;

/* ---- Performance moves (sc_live.c) ---------------------------------------- */

#define SC_LIVE_FILL_CAP 64 /* hits in a fill; a bar of the busiest has fewer */
#define SC_NEVER INT64_MAX

/* All frames are absolute. */
typedef struct sc_live {
    int64_t  at[SC_MAX_SEATS];   /* when the waiting change lands; SC_NEVER = none */
    int64_t  from[SC_MAX_SEATS]; /* unmuted: notes written before this stay out */
    uint8_t  muted;              /* seat masks */
    uint8_t  want;               /* what the waiting changes change to */

    /* The fill playing: its own notes beside the queue, while the groove's are dropped. */
    sc_event ev[SC_LIVE_FILL_CAP];
    int      count, next;        /* count 0: no fill */
    int64_t  start, end;
    uint8_t  seat;
    uint8_t  shown;              /* its start has been reported */
    uint16_t land_mask;          /* pitches of the hits at `end` */
    uint16_t keeps;              /* pitches of the groove that play on until then */
    int64_t  armed;              /* start of a fill waiting for its bar; SC_NEVER = none */
    uint8_t  armed_energy;
    int64_t  landed;             /* where the last fill landed, and on what: the groove's */
    uint16_t landed_mask;        /* own hits there on the same drums are left out */
    uint16_t refused;

    /* Live notes waiting for their point, in the order they were asked for. */
    struct { int64_t at; uint16_t velocity; uint8_t seat, pitch, length_16ths; } note[SC_LIVE_NOTES];
    int      notes;
} sc_live;

/* A place in the loop that is heard at a frame. */
typedef struct sc_spot {
    const sc_song *song;
    int64_t base;  /* frame the loop pass being heard began at */
    int64_t rel;   /* pos from there */
    int64_t tick;  /* last tick at or before pos */
    int64_t total;
} sc_spot;

/* ---- The held chord (sc_hold.c) -------------------------------------------- */

/* A stretch of the grid: the loop (id 0) or a chord, in buffer `buf`. */
typedef struct sc_hold_part {
    uint8_t       id, buf;
    sc_held_chord chord;
} sc_hold_part;

typedef struct sc_hold {
    sc_hold_part  now, next;
    int64_t       from;      /* grid frame `now` began at */
    int64_t       at;        /* and that `next` begins at; SC_NEVER = nothing waits */
    sc_held_chord held;      /* the player's, while `down` */
    uint8_t       down;
    uint8_t       again;     /* `next` is `now` once more, for the song that comes in at `at` */
    uint8_t       ids;       /* the last one given */
    uint8_t       plain;     /* test hook: chords are planned as any song is, with nothing copied */
    sc_song       song[2];
    sc_band_plan  plan[2];
} sc_hold;

/* ---- Engine -------------------------------------------------------------- */

typedef struct sc_seat_mix {
    float   gain;           /* smoothed */
    float   send;           /* to the echo, 0..1, smoothed */
    float   room;           /* to the room, the same */
    float   pan, spread;    /* smoothed; only followed while the mix is wide */
    float   hard;           /* the same: wired to one side (sc_hardware.h) */
    float   answer;         /* smoothed: the side its repeat comes from in the hardware echo */
    uint8_t character;      /* resolved character currently initialised */
    union {
        uint8_t bytes[SC_CHAR_STATE_MAX];
        double  align_d;
    } cstate, sstate;       /* the character's state for the seat, and for its side */
    uint8_t side_on;        /* sstate is in use */
    uint8_t at_rest;        /* out of the mix, and silence no longer changes the states */
    uint8_t hardware;       /* what the character has been told */
    const sc_character_api *capi;
} sc_seat_mix;

/* A print in progress (sc_print.c). All zero but mix_mask while there is none. */
typedef struct sc_print_state {
    sc_print p;
    int64_t  fade_end;      /* while fading: the frame the old sound is gone */
    int64_t  start;         /* first pre-roll frame */
    int64_t  downbeat;
    int64_t  end;
    int64_t  loop_frames;
    int64_t  tail_check;    /* next look at the ringing voices */
    int64_t  quiet;         /* frames without a voice so far */
    int64_t  anchor_ticks;  /* notes on multiples of this are never early; 0 = none */
    int64_t  click[4];      /* absolute start frames of the count-in, INT64_MIN = none */
    int64_t  file_preroll;  /* >= 0: file print, this many frames of pre-roll */
    uint32_t done;          /* prints finished */
    uint8_t  phase;         /* sc_print_phase */
    uint8_t  fading;
    uint8_t  mix_mask;      /* seats that reach the mix; 0xFF outside prints */
    uint8_t  joined;        /* those of them that are in it for played notes only */
    uint8_t  solo;          /* stem: only these are written out; 0 = the mix */
    uint8_t  base_slot;     /* song slot to go back to afterwards */
} sc_print_state;

/* The live notes of the last print (sc_print_replay.c). */
typedef struct sc_print_log {
    sc_played   note[SC_PLAYED_MAX];
    atomic_uint count;      /* SC_PLAYED_MAX + 1: too many */
} sc_print_log;

struct sc_engine {
    uint32_t magic;
    uint32_t sample_rate;
    uint32_t max_block;
    int64_t  lookahead;     /* frames */

    sc_cmd_ring   cmds;
    sc_stats_box  stats_box;

    /* Song slots: the audio thread owns copies so posted pointers are released
     * as soon as a song is adopted. */
    sc_song  songs[2];
    uint8_t  has_song;
    uint8_t  play_slot;     /* audible song */
    uint8_t  marker_pending;
    const sc_song *pending; /* posted, waiting for a bar line */
    uint8_t  pending_top;   /* it is to start from its first chord there */
    uint32_t song_serial;

    uint8_t  playing;
    int64_t  cursor;        /* absolute frames rendered since init */
    int64_t  play_origin;   /* loop origin matching play_slot, for position display */

    sc_gen         gen;
    sc_event_queue queue;
    sc_voice_pool  pool;
    sc_seat_mix    mix[SC_MAX_SEATS];
    sc_echo        echo;    /* its lines follow this struct in the caller's memory */
    sc_ens_rack    ens;     /* and its lines follow those */
    sc_room        room;    /* and so on */
    sc_tone_rack   tone;
    sc_shape_rack  shape;
    sc_tape        tape;    /* on the whole mix; its lines come last */
    sc_vinyl       vinyl;
    sc_side_bus    side[2]; /* low cut of the side: the mix, the stem of a print */
    float          width;   /* smoothed */

    float    lim_env;
    float    lim_release;
    float    side_release;
    float    lim_narrow;    /* how much of the side the limiter holds back, 0..1 */
    float    gain_step;
    float    peak_acc[SC_CHANNELS];
    uint32_t stats_reader_seen;

    /* Test hook: constant offset added to every generated note of a seat. */
    int32_t  debug_offset[SC_MAX_SEATS];

    sc_print_state print;
    sc_live        live;
    sc_hold        hold;
    sc_print_log   played;

    /* Interface events (sc_events.c); NULL when no ring is attached. */
    sc_ui_ring *ui_ring;
    int64_t     ui_beat_key;

    sc_probe   *probe;      /* the benchmark's; NULL = nothing is measured */

    float    part_buf[SC_MAX_SEATS][SC_CHUNK];
    float    fade_buf[SC_CHUNK];
    float    side_buf[SC_MAX_SEATS][SC_CHUNK]; /* the seats' own width, before spread and pan */
    float    kit_buf[SC_CHUNK]; /* the drums again, each piece as loud as the room gets it */
    float    mid_out[2][SC_CHUNK], side_out[2][SC_CHUNK]; /* the mix, the stem */
    float    hard_out[2][SC_CHUNK]; /* the part of the side that goes around the low cut */
    /* A one-shot slice (sc_print_file.c): a loop of its own for tape and vinyl, and the start of the
     * song's loop for whatever else moves with it. `keep` is how much of
     * the song's width there is room for. len 0 = none. `effect` is the effect sound (sc_fx_id) its notes
     * have in place of the seat's own voice, 0 = none: a song cannot ask for one. */
    struct { int64_t from; int32_t len; uint32_t number; float keep; uint8_t turning, effect; } slice;
    float    noise[SC_NOISE_LEN]; /* what tape and vinyl read theirs from */
};

#define SC_ENGINE_MAGIC 0x53434531u

/* Sequencer entry points used by sc_engine.c */
void sc_gen_start(sc_engine *e, int64_t origin);
void sc_gen_run(sc_engine *e, int64_t horizon);
void sc_gen_adopt_now(sc_engine *e, const sc_song *s); /* while stopped */

/* One step of a held chord's part, for the seats that follow the chords. */
void sc__gen_held_step(sc_engine *e, const sc_song *s, const sc_band_plan *plan, int64_t origin,
                       int64_t tick, uint8_t layer);
/* Queues notes of seat `p` made for the step at `tick`. */
void sc__gen_push(sc_engine *e, const sc_song *s, int64_t origin, int64_t tick, uint8_t p,
                  const sc_note *notes, int n, uint8_t layer, bool added);

/* The held chord (sc_hold.c), audio thread. */
static inline bool sc__holding(const sc_engine *e) { return e->hold.now.id || e->hold.at != SC_NEVER; }
void sc__hold_command(sc_engine *e, const sc_cmd *c);
void sc__hold_step(sc_engine *e);              /* while sc__holding(): the generator's step again */
void sc__hold_song(sc_engine *e, int64_t line); /* the generator has taken a new song for this bar line */
void sc__hold_due(sc_engine *e, int64_t pos);   /* a change due */
/* While sc__holding(): this note belongs to the chord that is not heard there. */
bool sc__hold_drops(const sc_engine *e, const sc_event *ev);
void sc__hold_start(sc_engine *e, int64_t pos); /* the loop starts here, on the chord if it is held */
void sc__hold_stop(sc_engine *e);               /* it stops; a chord still held waits for the next start */
void sc__hold_clear(sc_engine *e);              /* nobody holds anything */
void sc__hold_stats(const sc_engine *e, sc_stats *s);
/* Makes the song of a chord held over `base`, and its plan, in buffer `buf`. */
void sc__hold_plan(sc_hold *h, int buf, const sc_song *base, const sc_held_chord *c);

/* The song heard from frame `pos` on. One whose bar line is this very frame counts already. */
sc_spot sc__spot_at(const sc_engine *e, int64_t pos);
int64_t sc__spot_frame(const sc_engine *e, const sc_spot *p, int64_t tick);
/* First multiple of `every` ticks at or after the spot, at most the loop end. */
int64_t sc__spot_line(const sc_engine *e, const sc_spot *p, int64_t every);

/* Performance moves (sc_live.c), audio thread. */
void    sc__live_clear(sc_engine *e);     /* to the state of a new engine, no events */
void    sc__live_command(sc_engine *e, const sc_cmd *c);
/* The beat is about to stop or start over: waiting mutes take effect, fills end. */
void    sc__live_settle(sc_engine *e);
int64_t sc__live_next(const sc_engine *e);    /* frame of the next change or fill hit */
void    sc__live_due(sc_engine *e, int64_t pos);  /* changes due; before the queue's notes */
void    sc__live_play(sc_engine *e, int64_t pos); /* fill hits due; after them */
/* True if this note of the queue is not to be played. */
bool    sc__live_drops(const sc_engine *e, const sc_event *ev);
void    sc__live_stats(const sc_engine *e, sc_stats *s);
/* A live note waits for its point; false if it is to be played now. */
bool    sc__live_hold(sc_engine *e, uint8_t seat, uint8_t pitch, const sc_cmd *c);
/* The downbeat of a print: the live notes that waited for it are due now. */
void    sc__live_strike(sc_engine *e, int64_t pos);
/* Takes a waiting note back; seat SC_MAX_SEATS: all of them. */
void    sc__live_unhold(sc_engine *e, uint8_t seat, uint8_t pitch);
/* Plays a live note at `frame`, for length_16ths or until it is let go (0). */
void    sc__engine_live_note(sc_engine *e, uint8_t seat, uint8_t pitch, uint16_t velocity,
                             uint8_t length_16ths, int64_t frame);

/* Prints (sc_print.c), audio thread. */
static inline bool sc__printing(const sc_engine *e)
{
    return e->print.phase >= SC_PRINT_PREROLL && e->print.phase <= SC_PRINT_TAIL;
}
void    sc__print_request(sc_engine *e, const sc_print *p, int64_t file_preroll);
/* Ends a print, cut dead, and goes back to the song as it was. */
void    sc__print_leave(sc_engine *e, uint8_t phase);
/* A live note is about to start on this seat: if the print leaves the seat out, the seat comes in
 * for played notes alone. */
void    sc__print_join(sc_engine *e, uint8_t seat);
/* Runs every change due at the cursor; returns the frame of the next one. */
int64_t sc__print_step(sc_engine *e);
/* Silences, fades or adds clicks to a chunk that has just been rendered from frame `at`. */
void    sc__print_shape(const sc_engine *e, float *out, uint32_t n, int64_t at,
                         float peak[SC_CHANNELS]);
void    sc__print_stats(const sc_engine *e, sc_stats *s);

/* The log of played notes (sc_print_replay.c), audio thread. */
void    sc__played_clear(sc_engine *e);
void    sc__played_command(sc_engine *e, const sc_cmd *c);
void    sc__played_struck(sc_engine *e, uint8_t seat, uint8_t pitch, uint16_t velocity,
                          uint8_t length_16ths);
/* A chord held or let go, first touched `before` frames ago. */
void    sc__played_chord(sc_engine *e, const sc_cmd *c, int64_t before);
/* The downbeat of a print, with this chord held. */
void    sc__played_held(sc_engine *e, const sc_held_chord *c);

/* Engine pieces prints need (sc_engine.c). */
void sc__engine_cut(sc_engine *e);        /* every voice, filter, line and the limiter to rest */
void sc__engine_settle_songs(sc_engine *e); /* while stopped: adopts what still waits */
void sc__engine_snap_gains(sc_engine *e);
void sc__engine_release(sc_engine *e);    /* releases every voice */
/* Starts the voice of a note with the audible song's sound and reports it. */
void sc__engine_play_note(sc_engine *e, const sc_event *ev);

/* Test hooks (not in the public header). */
void sc__engine_debug_offset(sc_engine *e, uint8_t seat, int32_t offset_frames);

/* Interface event emitters (sc_events.c), audio thread only. */
void sc__ui_note(sc_engine *e, uint8_t type, uint8_t seat, uint8_t pitch, uint16_t velocity,
                 int64_t frame, uint8_t flags);
/* The same for a note that may be a whole chord: one event per note of it, low to high. */
void sc__ui_chord(sc_engine *e, uint8_t type, uint8_t seat, uint8_t pitch, const sc_arp *arp,
                  uint16_t velocity, int64_t frame, uint8_t flags);
void sc__ui_live(sc_engine *e, uint8_t type, uint8_t seat, bool on, int64_t frame, uint8_t flags);
void sc__ui_beat(sc_engine *e, uint32_t bar, uint32_t beat, int64_t frame);
void sc__ui_song(sc_engine *e, int64_t frame); /* after song_serial has advanced */

/* The Shape of this seat comes from its pattern, not from its sound (band_players.c): the chords and the
 * second part, and whoever holds a note for longer than a chord. */
bool sc__pattern_has_shape(const sc_seat *st);

/* Default patch for a role, also used by live notes when no song is loaded. */
void sc__default_patch(sc_patch *p, uint8_t role);

/* Role a seat index has before any song is loaded (the demo lineup). */
uint8_t sc__default_role(uint8_t seat);

/* ---- Timeline helpers (sc_song.c) ----------------------------------------- */

/* Sounding window of every chord after pushes, in loop ticks: [start, start + len)
 * modulo the loop length (a pushed chord starts early and the previous chord ends
 * there; a push on the first chord takes the tail of the last chord). Slots of length 0
 * and slots starting at or past the loop end get len 0 and are skipped by the rules; the
 * last sounding slot is cut at the loop end. The push applied is the longest note value
 * no longer than the stated push that leaves the previous sounding slot at least a 16th
 * (spec 3.4). Returns the chord count. The band reads it through
 * sc_band_timeline_build(); the placeholder patterns ignore pushes. */
int sc__chord_windows(const sc_song *s, int64_t start[SC_MAX_CHORDS],
                      int64_t len[SC_MAX_CHORDS]);

/* Bar of a multi-bar pattern to play at this loop tick: the loop bar modulo the
 * pattern's bar count (two-bar patterns follow the loop, not the chord window). */
static inline int sc__pattern_bar(int64_t loop_tick, int pattern_bars)
{
    if (pattern_bars <= 1 || loop_tick < 0)
        return 0;
    return (int)((loop_tick / SC_TICKS_PER_BAR) % pattern_bars);
}

#endif /* SC_INTERNAL_H */
