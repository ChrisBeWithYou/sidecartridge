/* The Stage's state and geometry, without any drawing. No SDL, unit tested.
 *
 * What the picture shows is decided here: how many chairs, who sits in them (by the
 * seat's role, never by its index), which petals the chord flower has, and how far each
 * hit has decayed. stage.c turns this into shapes through a material.
 *
 * All times are interface milliseconds of the moment something is heard. */
#ifndef SC_STAGE_MODEL_H
#define SC_STAGE_MODEL_H

#include "sc/sc.h"
#include "sc/sc_events.h"

#include <stdint.h>

/* ---- Players ------------------------------------------------------------------- */

typedef enum {
    PLAYER_KEYS = 0, PLAYER_PAD, PLAYER_STRINGS, PLAYER_HORNS, PLAYER_BASS, PLAYER_ARP,
    PLAYER_LEAD, PLAYER_DRUMS, PLAYER_KINDS
} player_kind;

/* Which player a seat role is drawn as. The core has one section role; it is a pad until
 * strings and horns can be told apart. Unknown roles are keys. */
player_kind stage_player_for_role(uint8_t role);

#define STAGE_MAX_CHAIRS SC_MAX_SEATS

typedef enum { CHAIR_EMPTY = 0, CHAIR_PLAYING, CHAIR_MUTED } chair_state;

typedef struct stage_chair {
    uint8_t state;  /* chair_state */
    uint8_t seat;   /* index into sc_song.seats, also of an empty chair */
    uint8_t kind;   /* player_kind, valid unless empty */
} stage_chair;

/* Every chair belongs to one seat for good, so an emptied one leaves a gap and nobody
 * slides. From the left: chords, bass, drums, lead, section, arp and the two spare seats,
 * which fills the first four chairs in most styles and the first five in the rest. */
int stage_chair_seat(int chair);
int stage_seat_chair(int seat);

/* Seats everyone in the lineup and returns the number of chairs to show: 4, 6 or 8, the
 * fewest that hold them all. */
int stage_seat_players(const sc_song *song, stage_chair out[STAGE_MAX_CHAIRS]);

/* Players that are muted live (a bit per seat), on top of what the song says. */
void stage_mute_players(stage_chair chairs[STAGE_MAX_CHAIRS], uint32_t seats);

/* ---- Layout -------------------------------------------------------------------- */

#define STAGE_HOP   12.0f
#define STAGE_EMPTY 40

typedef struct stage_layout {
    float cx, cy;       /* flower centre */
    float scale;        /* on the flower's radii: 1, or 1.5 on tall screens */
    int   chairs, pitch;
    int   rest, hit;    /* player size at rest and at the top of a hit */
    int   feet_y, number_y;
    int   chair_x[STAGE_MAX_CHAIRS]; /* centre of each chair; those past `chairs` lie on
                                        beyond the last, out of the picture */
    int   left, right;  /* text margins */
} stage_layout;

void stage_layout_compute(stage_layout *l, int w, int h, int chairs);
/* Between two chair counts, u from 0 to 1: the row draws together or spreads out, and
 * everyone keeps their place in it. */
void stage_layout_blend(stage_layout *l, int w, int h, int from, int to, double u);

/* ---- The chord flower ---------------------------------------------------------- */

typedef enum { HUE_HOME = 0, HUE_AWAY, HUE_TENSE, HUE_BORROWED, HUE_COUNT } flower_hue;

typedef struct flower_spec {
    int     petals;                     /* inner row: one per stated tone; 0 = no flower */
    int     added;                      /* outer pairs filled, one per tone richness adds */
    int     hue;                        /* flower_hue: distance from home */
    int     density;                    /* 0 sparse, 1 groove, 2 full */
    uint8_t pc[SC_MAX_CHORD_NOTES];     /* pitch class of each inner petal */
    uint8_t add_pc[SC_MAX_CHORD_NOTES]; /* pitch class of each filled outer pair */
    int     root;                       /* inner petal that is the root, -1 if none */
    int     style;                      /* whose flower it is (flower_look.h): 1 + the style's number, 0 = none */
} flower_spec;

/* The flower of chord slot i, from its compiled frame. */
void stage_flower_spec(const sc_song *song, int i, int density, flower_spec *out);

/* How far petal i of an opening or folding flower is out, 0..1, t ms after the chord
 * changed. The old flower folds away while the new one opens petal by petal. */
double stage_petal_open(int i, double t_ms);
double stage_petal_fold(double t_ms);
/* Until the new flower is fully open. */
double stage_open_length(int petals);

/* ---- Where the song is --------------------------------------------------------- */

typedef struct stage_position {
    int    chord, next;  /* slot sounding, slot after it; -1 when there are none */
    double since;        /* ticks since the slot started */
    double to_next;      /* ticks until the next slot starts */
    double at, loop;     /* ticks since the loop began, and its length; 0 without chords */
} stage_position;

/* Position at `tick` (any non-negative value; the loop wraps). A chord with a push starts
 * early by it, like the band plays it. */
void stage_position_at(const sc_song *song, double tick, stage_position *out);

/* The form of a song, for the strip of letters. It stands under the style and the tempo; FROM THE NEXT BAR
 * comes under it, and the volume meter (volume.h) begins below both. */
#define STAGE_FORM_Y 112
#define STAGE_FORM_H 18
typedef struct stage_form {
    int    count;        /* sections, 0 = no form */
    char   letter[SC_MAX_SECTIONS];
    int    now;          /* the section of this bar */
    int    next;         /* the one after it, in its last bar; else -1 */
    double beat;         /* how much of the beat is over, 0..1 */
} stage_form;

/* At `tick`, as above. Sections change on the bar line, also where the first chord is pushed. */
void stage_form_at(const sc_song *song, double tick, stage_form *out);

/* Splits a chord symbol for display: root with its accidental, the rest, and the slash
 * bass including the slash. Buffers of SC_SYMBOL_MAX. */
void stage_split_symbol(const char *sym, char root[SC_SYMBOL_MAX], char rest[SC_SYMBOL_MAX],
                        char bass[SC_SYMBOL_MAX]);

/* ---- Hits ---------------------------------------------------------------------- */

#define STAGE_COPIES   32
#define STAGE_COPY_MS  250.0
#define STAGE_SHED     12
#define STAGE_BUD_MS   250.0

typedef enum { MOTION_OFF = 0, MOTION_CALM, MOTION_FULL } motion_level;

typedef struct stage_copy {  /* the small copy a note throws upwards */
    double  t;
    uint8_t seat, pitch, used;
} stage_copy;

typedef struct stage_model {
    double     t_seat[SC_MAX_SEATS];    /* last note of each seat */
    float      v_seat[SC_MAX_SEATS];    /* its strength 0..1 */
    double     t_pc[12];                /* last chord note per pitch class */
    double     t_bass, t_beat, t_bar;
    double     t_walk[SC_MAX_SEATS];    /* when this player walks on */
    double     t_skin;                  /* when the sound of the band last changed */
    uint32_t   beats;                   /* beats heard, turns the flower */
    stage_copy copy[STAGE_COPIES];
    int        copy_next;
    int        fill;                    /* the drummer is playing a fill */
    double     t_fill;                  /* when it began or ended */
    uint32_t   hits;                    /* drum hits heard, turns the star of a fill */
    uint32_t   fill_hits;               /* those of the fill that goes on, or of the last one */
    double     t_fill_hit[STAGE_SHED];  /* when: hit i at i % STAGE_SHED */

    flower_spec cur, old;
    int        chord;                   /* slot shown, -1 before the first */
    double     t_change;
} stage_model;

void stage_init(stage_model *m);
/* Feeds one heard event. `song` is the song that is being heard (its seats give the
 * roles); at_ms is when the event sounded. */
void stage_event(stage_model *m, const sc_ui_event *ev, const sc_song *song, double at_ms);
/* Shows chord slot `chord` with this flower. Starts the change when either differs from
 * what is shown. at_ms: when the chord started. */
void stage_show_chord(stage_model *m, int chord, const flower_spec *spec, double at_ms);

/* The band walks on, one after another from the left: everyone in `seats` (a bit each). */
#define STAGE_WALK_STAGGER 30.0
void stage_walk_on(stage_model *m, uint32_t seats, double at_ms);
/* How far a player has fallen towards the floor: 0 not in the picture yet, 1 landed. */
double stage_walk(const stage_model *m, int seat, double now_ms);
/* Another cartridge is heard: the flower folds and opens again in the new material. */
void stage_reskin(stage_model *m, double at_ms);

/* Decay of a hit that happened at t0, 1 at the hit and falling with the beat; 0 before it
 * and when it is too small to see. */
double stage_hit(double now_ms, double t0, double beat_ms);
/* Player at hit strength u (0..1): size in pixels and height above the floor. */
float  stage_player_size(const stage_layout *l, double u);
float  stage_player_hop(double u);
/* How high a note's copy flies: 0 for the lowest notes, 1 for the highest. */
double stage_pitch_height(uint8_t pitch);
/* A drum hit's blocks: distance from the player's edge in pixels, t ms after the hit. They
 * fly out and are back after STAGE_COPY_MS. */
double stage_burst(double t_ms);
/* The star behind a drummer who plays a fill: how far it is out, 0..1. It opens when the fill
 * begins and closes when it lands. */
double stage_fill_star(const stage_model *m, double now_ms);

/* How loud parts of the band are, 0..1, guessed from their last notes: the engine reports no
 * level per seat. */
typedef struct stage_levels {
    float chords, bass, drums;
    float loudest; /* of everything with a tune: chords, section, arp and lead */
} stage_levels;

/* Now, for the song that is heard; seats muted live (a bit each) are silent. */
void stage_levels_at(const stage_model *m, const sc_song *song, uint32_t muted, double now_ms,
                     double beat_ms, stage_levels *out);
/* Moves *l towards `want` for dt ms, so that a note does not make the scenery jump. */
#define STAGE_LEVEL_MS 45.0
void stage_levels_follow(stage_levels *l, const stage_levels *want, double dt_ms);

#endif /* SC_STAGE_MODEL_H */
