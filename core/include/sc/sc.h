/* sidecartridge core: public contract.
 *
 * Rules for everything behind this header:
 *  - C11, no SDL, no OS calls, no file I/O, no malloc/free. The caller owns all memory.
 *  - sc_engine_render() is real-time safe: no locks, no allocation, bounded time.
 *  - Deterministic: the same config, song and command sequence produce the same output.
 */
#ifndef SC_SC_H
#define SC_SC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SC_PPQ          960   /* ticks per quarter note */
#define SC_TICKS_PER_16 (SC_PPQ / 4)
#define SC_CHANNELS     2
#define SC_MAX_SEATS    8     /* lineup slots in a song; six is the usual lineup */
#define SC_MAX_VOICES   32
#define SC_MAX_CHORDS   16
#define SC_MAX_CHORD_NOTES 6
#define SC_MACROS       4     /* Tone, Shape, Motion, Space */
#define SC_LOOKAHEAD_MS 80    /* scheduler sees at least this far ahead */
#define SC_MAX_LOOP_BARS 32   /* a loop is clamped to this many bars of 4/4 */
#define SC_TICKS_PER_BAR_44 (SC_PPQ * 4)

/* What a seat plays. The first four values keep the numbers of the old fixed parts,
 * which is also what an engine's note_on receives as its role. */
typedef enum {
    SC_SEAT_CHORDS = 0,
    SC_SEAT_BASS,
    SC_SEAT_ARP,
    SC_SEAT_LEAD,
    SC_SEAT_SECTION,        /* pad, strings, horns */
    SC_SEAT_DRUMS,          /* style-picked drummer to play along with; out of prints by default */
    SC_SEAT_ROLE_COUNT
} sc_seat_role;
typedef enum { SC_ENGINE_CHIP = 0, SC_ENGINE_FM, SC_ENGINE_COUNT } sc_engine_id;
typedef enum { SC_CHAR_NATIVE = 0, SC_CHAR_CLEAN, SC_CHAR_COUNT } sc_character_id;
typedef enum { SC_MACRO_TONE = 0, SC_MACRO_SHAPE, SC_MACRO_MOTION, SC_MACRO_SPACE } sc_macro_id;

/* ---- Notes ------------------------------------------------------------- */

enum {
    SC_NOTE_ANCHOR = 1 << 0, /* never moved early: bar one, slice boundaries */
    SC_NOTE_LEGATO = 1 << 1,
    SC_NOTE_GHOST  = 1 << 2
};

/* One note as the sequencer hands it to the voices. Grid position and feel offset
 * are kept apart so a tempo change recomputes correctly. */
typedef struct sc_note {
    int64_t  tick;          /* nominal grid position */
    int32_t  offset_frames; /* signed feel offset (push, drag, strum) */
    int32_t  length_ticks;
    uint16_t velocity;      /* 0..65535 */
    uint8_t  pitch;         /* MIDI note number */
    uint8_t  seat;          /* index into sc_song.seats */
    uint8_t  voice_index;   /* position inside its chord, low to high */
    uint8_t  voice_count;
    uint8_t  accent;        /* 0 weak, 1 medium, 2 strong */
    uint8_t  flags;
} sc_note;

/* ---- Harmony bus: chord slots ------------------------------------------ */

/* The chord model is specified in docs/design/chord-model.md. A slot stores what
 * the user stated, relative to the song key: degree, accidental, triad, seventh,
 * tensions and bass. Every mode-indexed table is sized from SC_MODE_COUNT. */

typedef enum {
    SC_MODE_MAJOR = 0,
    SC_MODE_MINOR,          /* natural minor */
    SC_MODE_DORIAN,
    SC_MODE_MIXOLYDIAN,
    SC_MODE_PHRYGIAN,
    SC_MODE_LYDIAN,
    SC_MODE_HARMONIC_MINOR,
    SC_MODE_MELODIC_MINOR,  /* ascending form */
    SC_MODE_LOCRIAN,
    SC_MODE_COUNT           /* key_mode values at or above this compile as major
                               and set SC_HF_INVALID */
} sc_mode;

typedef enum { SC_ACC_NATURAL = 0, SC_ACC_FLAT, SC_ACC_SHARP } sc_accidental;

typedef enum {
    SC_TRIAD_MAJ = 0, SC_TRIAD_MIN, SC_TRIAD_DIM, SC_TRIAD_AUG,
    SC_TRIAD_SUS2, SC_TRIAD_SUS4, SC_TRIAD_POWER, SC_TRIAD_COUNT /* 7 is reserved */
} sc_triad;

typedef enum {
    SC_SEV_NONE = 0, SC_SEV_B7, SC_SEV_MAJ7, SC_SEV_SIX, SC_SEV_DIM7,
    SC_SEV_COUNT            /* 5..7 are reserved */
} sc_seventh;

/* Slot byte 2: tension bits. */
enum {
    SC_TEN_9     = 1 << 0,  /* interval 2 */
    SC_TEN_B9    = 1 << 1,  /* 1 */
    SC_TEN_S9    = 1 << 2,  /* 3 */
    SC_TEN_11    = 1 << 3,  /* 5 */
    SC_TEN_S11   = 1 << 4,  /* 6 */
    SC_TEN_13    = 1 << 5,  /* 9 */
    SC_TEN_B13   = 1 << 6,  /* 8 */
    SC_TEN_OMIT5 = 1 << 7
};

/* Chord types (spec section 2). The first SC_CT_V1_COUNT, plus augmented, minor-major
 * 7th and augmented major 7th, are offered in v1; every type is computed and named
 * the same way. */
typedef enum {
    SC_CT_MAJOR = 0, SC_CT_MINOR, SC_CT_DIM, SC_CT_SUS2, SC_CT_SUS4, SC_CT_POWER,
    SC_CT_MAJ7, SC_CT_DOM7, SC_CT_MIN7, SC_CT_HALF_DIM, SC_CT_DIM7, SC_CT_7SUS4,
    SC_CT_SIX, SC_CT_MIN6,
    SC_CT_V1_COUNT,
    SC_CT_AUG = SC_CT_V1_COUNT, SC_CT_MIN_MAJ7, SC_CT_AUG7, SC_CT_AUG_MAJ7, SC_CT_MAJ7_S11,
    SC_CT_COUNT
} sc_chord_type;

/* A push moves the chord's sounding window earlier by this much (spec: pushes live on
 * the chord timeline, in ticks, wrapping at the loop end). */
typedef enum { SC_PUSH_NONE = 0, SC_PUSH_16TH, SC_PUSH_8TH, SC_PUSH_QUARTER, SC_PUSH_COUNT } sc_push;
static inline int32_t sc_push_ticks(uint8_t push)
{
    return push == SC_PUSH_16TH ? SC_PPQ / 4 : push == SC_PUSH_8TH ? SC_PPQ / 2
         : push == SC_PUSH_QUARTER ? SC_PPQ : 0;
}

/* Slot fields, unpacked. Use sc_slot_pack/sc_slot_unpack; never shift bits by hand. */
typedef struct sc_slot {
    uint8_t degree;          /* 0..6 = scale degree 1..7 of the song mode */
    uint8_t accidental;      /* sc_accidental */
    uint8_t triad_explicit;  /* 0: triad from the key; 1: use `triad` */
    uint8_t seventh_auto;    /* 1: diatonic seventh; 0: use `seventh` */
    uint8_t triad;           /* sc_triad */
    uint8_t seventh;         /* sc_seventh */
    uint8_t tensions;        /* SC_TEN_* bits */
    uint8_t bass_iv;         /* 0 = root in the bass, 1..11 semitones above the root */
} sc_slot;

/* A zeroed chord is the tonic triad of the key, root in the bass. */
typedef struct sc_chord {
    uint8_t  h[4];          /* slot bytes 0..3 */
    uint8_t  push;          /* sc_push: the whole bus arrives early */
    int8_t   top_tone;      /* pinned top note: index into the frame tone list, -1 = free */
    int8_t   top_octave;
    uint8_t  reserved;      /* 0 */
    uint16_t length_16ths;  /* usually 16 = one bar of 4/4 */
} sc_chord;

/* Packs every field into the four slot bytes (fields are masked to their width,
 * spare bits written 0). Unpack copies the raw field values, reserved ones included. */
void sc_slot_pack(uint8_t h[4], const sc_slot *f);
void sc_slot_unpack(const uint8_t h[4], sc_slot *f);
/* False if any field holds a reserved value (degree 7, accidental 3, triad 7,
 * seventh 5..7, bass 12..15). Spare bits are ignored. */
bool sc_slot_valid(const uint8_t h[4]);

static inline uint8_t sc_slot_degree(const uint8_t h[4])     { return (uint8_t)(h[0] & 7u); }
static inline uint8_t sc_slot_accidental(const uint8_t h[4]) { return (uint8_t)((h[0] >> 3) & 3u); }
static inline uint8_t sc_slot_triad_explicit(const uint8_t h[4]) { return (uint8_t)((h[0] >> 5) & 1u); }
static inline uint8_t sc_slot_seventh_auto(const uint8_t h[4])   { return (uint8_t)((h[0] >> 6) & 1u); }
static inline uint8_t sc_slot_triad(const uint8_t h[4])      { return (uint8_t)(h[1] & 7u); }
static inline uint8_t sc_slot_seventh(const uint8_t h[4])    { return (uint8_t)((h[1] >> 3) & 7u); }
static inline uint8_t sc_slot_tensions(const uint8_t h[4])   { return h[2]; }
static inline uint8_t sc_slot_bass_iv(const uint8_t h[4])    { return (uint8_t)(h[3] & 15u); }

/* Triad, seventh and tension bits of a chord type. False for an unknown type. */
bool sc_chord_type_fields(int type, uint8_t *triad, uint8_t *seventh, uint8_t *tensions);
/* True if the v1 picker offers the type, and the ninth flag on it. */
bool sc_chord_type_in_v1(int type);
bool sc_chord_type_offers_ninth(int type);

/* The borrow action (spec 5.2): rewrites the slot to the parallel mode's chord on
 * the same degree, or back to the diatonic chord if it already is that chord.
 * Seventh bits, tensions and bass are kept. Returns false when the parallel mode
 * has the same chord there ("same": nothing changes). */
bool sc_slot_borrow(uint8_t h[4], uint8_t key_mode);

/* Migration from the old format (root pitch class, quality, extension), spec 12.
 * The result sounds identical in a major key with the same key root. */
typedef enum { SC_Q_MAJOR = 0, SC_Q_MINOR, SC_Q_SUS4, SC_Q_DIM } sc_legacy_quality;
typedef enum { SC_EXT_NONE = 0, SC_EXT_7, SC_EXT_ADD9 } sc_legacy_extension;
void sc_slot_from_legacy(uint8_t h[4], uint8_t key_root, uint8_t root, uint8_t quality,
                         uint8_t extension);

/* ---- Harmony bus: the compiled frame ------------------------------------ */

typedef enum {
    SC_FAM_MAJ = 0, SC_FAM_MIN, SC_FAM_DOM, SC_FAM_HDIM, SC_FAM_DIM7, SC_FAM_SUS4,
    SC_FAM_SUS2, SC_FAM_POWER, SC_FAM_AUG, SC_FAM_MINMAJ, SC_FAM_COUNT
} sc_family;

typedef enum {
    SC_ROLE_ROOT = 0, SC_ROLE_THIRD, SC_ROLE_SUS, SC_ROLE_FIFTH, SC_ROLE_ALT_FIFTH,
    SC_ROLE_SEVENTH, SC_ROLE_SIXTH, SC_ROLE_TENSION
} sc_role;

typedef enum {
    SC_RES_NONE = 0, SC_RES_FIFTH_TO_MAJOR, SC_RES_FIFTH_TO_MINOR, SC_RES_SEMITONE_DOWN,
    SC_RES_OTHER
} sc_resolve;

enum {
    SC_HF_OMIT5          = 1 << 0,
    SC_HF_NO_THIRD       = 1 << 1, /* sus and power */
    SC_HF_FIFTH_ALTERED  = 1 << 2,
    SC_HF_BASS_NONCHORD  = 1 << 3,
    SC_HF_NO_ADD         = 1 << 4, /* POWER, DIM7: richness adds nothing */
    SC_HF_HARMONIC_V     = 1 << 5,
    SC_HF_BORROWED       = 1 << 6,
    SC_HF_INVALID        = 1 << 7
};

#define SC_RICHNESS_LEVELS 5     /* 0 plain .. 4 lush */
#define SC_RICHNESS_FOLLOW 0xFF  /* sc_seat.richness: use the first enabled chords seat's level */

/* One compiled slot. Built on the control thread by sc_song_compile(); the audio
 * thread only reads it. Intervals are semitones above root_pc, 0..11. */
typedef struct sc_harmony_frame {
    uint8_t  root_pc;
    uint8_t  bass_pc;        /* root_pc unless bass_iv is set */
    uint8_t  bass_iv;        /* 0..11 */
    uint8_t  family;         /* sc_family */
    uint8_t  tone_count;     /* 1..6 */
    uint8_t  flags;          /* SC_HF_* */
    uint8_t  resolve;        /* sc_resolve */
    uint8_t  avoid_steps;    /* bit k: scale step k is an avoid note */
    uint8_t  tone_iv[SC_MAX_CHORD_NOTES];   /* stated tones, frame order */
    uint8_t  tone_role[SC_MAX_CHORD_NOTES]; /* sc_role per tone */
    uint8_t  scale_iv[7];    /* chord scale by step, scale_iv[0] = 0 */
    uint8_t  stated_rung;    /* 0..4 */
    uint16_t stated_mask;    /* bit i: interval i is a stated tone */
    uint16_t avail_mask;     /* tensions the engine may add */
    uint16_t add_mask[SC_RICHNESS_LEVELS]; /* per richness: intervals the engine adds */
    uint16_t lead_mask;      /* (scale minus avoid) | stated */
} sc_harmony_frame;

#ifndef __cplusplus
_Static_assert(sizeof(sc_harmony_frame) == 44, "sc_harmony_frame must be 44 bytes");
_Static_assert(sizeof(sc_chord) == 10, "sc_chord must be 10 bytes");
#endif

/* Display text. */
#define SC_SYMBOL_MAX  16  /* buffer for a symbol, NUL included */
#define SC_SYMBOL_FULL 15  /* character limit of the full symbol */
#define SC_SYMBOL_GRID 9   /* character limit of the grid form */
#define SC_NUMERAL_MAX 32  /* buffer for a Roman numeral (UTF-8, NUL included) */

/* ---- Feel, patch, song ------------------------------------------------- */

/* Strum direction. Alternate is down on beats and up on off-beats, derived from the
 * note's tick (no state). */
typedef enum { SC_STRUM_UP = 0, SC_STRUM_DOWN, SC_STRUM_ALTERNATE } sc_strum_dir;

/* A feel: how a seat is played. The grid-tight feel plus loose_ms are implemented;
 * the fields are final so later feels need no format change. */
typedef struct sc_feel {
    uint8_t  pattern;        /* pattern index for the seat's role: 0 = built-in
                                placeholder, k >= 1 = band table entry k - 1 (comp
                                pattern, bass figure or drum groove; any k >= 1 on a
                                section seat holds a pad). Out of range = placeholder.
                                Arp and lead have placeholders only. Placeholders ignore
                                pushes, swing, timing_ms, voicing and richness. */
    int8_t   timing_ms;      /* constant push (negative) or drag. On a drums seat only the
                                backbeat (snare, cross stick) moves, by at most 32 ms */
    uint8_t  loose_ms;       /* bounded per-note variation, from the stateless hash. On a
                                drums seat 8 or more is a live player (timing and
                                velocity), about 2 a drum machine */
    uint8_t  strum_ms;       /* total spread across a chord */
    uint8_t  strum_dir;      /* sc_strum_dir */
    uint8_t  accent_shape;
    uint8_t  accent_depth;   /* 0..100 */
    uint8_t  balance;        /* top-voice emphasis, 0..100 */
    uint8_t  length_pct;     /* 10..120 */
    uint8_t  voicing;        /* chords seat, voicing template:
                                0 default: spread, lifted clear of a playing bass seat
                                  and then without its root while three notes remain
                                1 spread  2 spread, lifted  3 triad  4 triad, lifted
                                5 low  6 rootless two-hand keys; others = default.
                                1..6 are played as they are, bass seat or not */
    uint8_t  busy;           /* 0 sparse .. 100 busy: 0..33, 34..66 and 67..100 are the
                                density tiers and scale velocity by 85, 100, 112 % */
    uint8_t  anticipate;     /* 0 or 1 */
} sc_feel;

typedef struct sc_patch {
    uint8_t engine;          /* sc_engine_id */
    uint8_t character;       /* sc_character_id */
    uint8_t default_feel;
    uint8_t reserved;
    float   macros[SC_MACROS]; /* each 0..1 */
} sc_patch;

/* A seat: a role plus a sound. Seats can be switched on and off; a disabled seat
 * generates nothing and is silent. */
typedef struct sc_seat {
    sc_patch patch;
    sc_feel  feel;
    float    level;          /* linear gain */
    uint32_t take_seed;      /* every per-note random choice hashes (take_seed, seat,
                                tick, voice), so loops repeat exactly */
    uint8_t  role;           /* sc_seat_role */
    uint8_t  enabled;        /* 0: generates nothing */
    uint8_t  print;          /* 1: included in prints (sc_song_for_print) */
    uint8_t  muted;          /* mixer mute: an enabled, muted seat stays silent */
    uint8_t  richness;       /* 0..4, or SC_RICHNESS_FOLLOW (first enabled chords seat) */
    uint8_t  player;         /* player preset the feel came from, 0xFF = edited */
    uint8_t  voice_cap;      /* most voices this seat may hold at once, 0 = no cap;
                                released voices still fading out do not count */
    uint8_t  reserved;       /* 0 */
} sc_seat;

/* An immutable snapshot. The control thread builds a new one and posts it;
 * the audio thread only ever reads. */
typedef struct sc_song {
    float    tempo_bpm;
    uint8_t  swing_pct;      /* 50..75, same scale as hardware samplers */
    uint8_t  swing_grid;     /* 16 or 8 */
    uint8_t  key_root;       /* pitch class */
    uint8_t  key_mode;       /* sc_mode */
    uint8_t  chord_count;
    uint64_t seed;           /* fixes every random choice in a take */
    sc_chord chords[SC_MAX_CHORDS];
    sc_seat  seats[SC_MAX_SEATS];

    /* Derived data, written only by sc_song_compile() on the control thread after
     * any edit of the key, the chords or the chord count. If the engine receives a
     * snapshot whose frames_sig does not match its contents, it recompiles its own
     * copy (bounded, no allocation) so stale frames never sound. */
    uint32_t frames_sig;
    sc_harmony_frame frames[SC_MAX_CHORDS];
} sc_song;

/* ---- Engine ------------------------------------------------------------ */

typedef struct sc_config {
    uint32_t sample_rate;    /* 48000 by default; 44100 and 32000 allowed */
    uint32_t max_block;      /* largest frame count render() will be asked for */
} sc_config;

typedef struct sc_engine sc_engine;

/* Bytes the caller must provide for one engine at this config. */
size_t sc_engine_size(const sc_config *cfg);

/* Builds an engine inside caller-owned memory. Returns NULL if mem is too small
 * or the config is invalid. There is no destroy: free the memory. */
sc_engine *sc_engine_init(void *mem, size_t size, const sc_config *cfg);

/* Audio thread. Writes `frames` interleaved stereo float frames in [-1, 1]. */
void sc_engine_render(sc_engine *e, float *out, uint32_t frames);

/* ---- Commands: control thread to audio thread, lock-free --------------- */

typedef enum {
    SC_CMD_PLAY = 1,      /* start the loop from bar one */
    SC_CMD_STOP,
    SC_CMD_SONG,          /* u.song: swap to this snapshot at the next bar line */
    SC_CMD_NOTE_ON,       /* u.live: play now, for auditioning and latency tests */
    SC_CMD_NOTE_OFF,      /* u.live */
    SC_CMD_ALL_NOTES_OFF
} sc_cmd_type;

typedef struct sc_cmd {
    uint8_t type;
    union {
        const sc_song *song; /* must stay valid until a later SC_CMD_SONG replaces it
                                and sc_stats.song_serial has advanced */
        struct { uint8_t seat, pitch; uint16_t velocity; } live;
    } u;
} sc_cmd;

/* Single producer. Returns false if the queue is full; the caller may retry. */
bool sc_engine_post(sc_engine *e, const sc_cmd *cmd);

/* ---- Stats: audio thread to control thread, lock-free ------------------ */

typedef struct sc_stats {
    uint64_t frames_rendered;
    uint32_t song_serial;    /* increments each time a posted song takes effect */
    uint32_t bar, beat, tick_in_beat;
    uint16_t voices_active;
    uint16_t voices_stolen;  /* running total */
    uint16_t commands_dropped;
    uint8_t  playing;
    float    peak[SC_CHANNELS]; /* since the last call to sc_engine_stats */
} sc_stats;

void sc_engine_stats(sc_engine *e, sc_stats *out);

/* ---- Helpers shared by the app, the tools and the tests ----------------- */

/* Fills `song` with a playable four-chord demo using the chip engine. */
void sc_song_demo(sc_song *song);

/* Exact loop length in frames for the song at this sample rate: the sum of chord
 * lengths, computed in double precision and rounded once. */
uint64_t sc_song_loop_frames(const sc_song *song, uint32_t sample_rate);

/* Compiles every slot of the song into song->frames (two passes over the loop,
 * wrapping) and stamps frames_sig. Control thread; bounded, no allocation. */
void sc_song_compile(sc_song *song);

/* Compiles one slot followed by `next` (NULL: the slot loops onto itself). */
void sc_harmony_compile_one(uint8_t key_root, uint8_t key_mode, const sc_chord *c,
                            const sc_chord *next, sc_harmony_frame *out);

/* Richness level a seat reads, 0..4. SC_RICHNESS_FOLLOW reads the first enabled
 * chords seat (0 if there is none). */
int sc_seat_richness(const sc_song *song, int seat);

/* Fills a seat with the defaults for a role: chip engine, enabled, level 0, print on
 * for every role but drums, take seed derived from the role. */
void sc_seat_default(sc_seat *seat, uint8_t role);

/* Gives every seat this sound engine (sc_engine_id). Characters, macros and levels stay, so
 * a seat on SC_CHAR_NATIVE takes the new engine's own character. An unknown engine leaves
 * the song untouched. Nothing to recompile. Control thread. */
void sc_song_set_engine(sc_song *song, uint8_t engine);

/* Short display name of an engine ("8-BIT", "16-BIT FM"), NULL for an unknown one. */
const char *sc_engine_label(uint8_t engine);

/* Index of the first enabled seat with this role, or -1. */
int sc_song_find_seat(const sc_song *song, uint8_t role);

/* True when an enabled, unmuted bass seat is playing. Frame consumers use it to
 * decide whether the chords may drop the root (the lift rule). */
bool sc_song_bass_playing(const sc_song *song);

/* Copies `src` to `dst` with every seat whose print flag is 0 disabled. */
void sc_song_for_print(sc_song *dst, const sc_song *src);

/* ---- Styles and progressions --------------------------------------------- */

/* Sets up the band for a style: comp pattern, bass figure and drum groove on the first
 * chords, bass and drums seats, section on or off, swing (on 8ths), timing lean, voice
 * caps, `busy`, starting levels and the chords seat's Shape (short stabs decay, held
 * chords do not); this replaces what those seats had. A seat that was off comes back
 * unmuted; the drums stay out of prints.
 * Every seat's richness is set to the style's default: 0 for the power-chord styles (rock,
 * metal, djent, punk, surf), 2 for jazz, manouche jazz, western swing, latin / bossa, funk /
 * R&B, soul, gospel and city pop, 1 for the rest (one table in band_players.c). A seat set
 * to SC_RICHNESS_FOLLOW keeps following the chords seat. To use another level, set
 * richness after this call.
 * Otherwise seats of other roles (arp, lead), tempo, chords and mode are left alone.
 * `feel`: 0 = the style's own; one the style does not have falls back to it. `tier`:
 * 0 sparse, 1 groove, 2 full; clamped, and the nearest one the style has is used.
 * `use_default_key` also moves the song to the style's usual key (and recompiles).
 * False (song untouched) for an unknown style. Control thread. */
bool sc_song_apply_style(sc_song *song, int style, int feel, int tier, bool use_default_key);

/* Replaces the chords with a table progression, one bar per chord, sets its mode and
 * compiles the song. The key root stays. False for an unknown progression. */
bool sc_song_apply_progression(sc_song *song, int prog);

/* Puts one player on a seat the way a style would play it: a role, its pattern, level, feel
 * and voice cap at a density tier. The seat comes back enabled and unmuted and keeps its
 * engine, character and take seed; the other seats are not touched. Works for roles the
 * style leaves out: a drummer it does not have gets a plain groove in its swing, a section
 * holds a pad, a second chords seat plays under the first. Arp and lead have no patterns
 * yet and get their placeholders. False (song untouched) for an unknown seat, role or
 * style. Nothing to recompile. Control thread. */
bool sc_song_seat_player(sc_song *song, int seat, uint8_t role, int style, int tier);

/* One bar of a style's rhythm on a 16-step grid, for drawing it: the drummer's groove as
 * kick, snare and hats, or bass and chords for a style without a drummer. Strengths are
 * 0 rest, 1 ghost, 2 normal, 3 accent; triplet grooves go to the nearest 16th. */
#define SC_RHYTHM_STEPS 16
typedef enum { SC_RHYTHM_LOW = 0, SC_RHYTHM_MID, SC_RHYTHM_HIGH, SC_RHYTHM_ROWS } sc_rhythm_row;
typedef struct sc_rhythm { uint8_t hit[SC_RHYTHM_ROWS][SC_RHYTHM_STEPS]; } sc_rhythm;
/* False (all rests) for an unknown style. The nearest tier the style has is used. */
bool sc_style_rhythm(int style, int tier, sc_rhythm *out);

int         sc_style_count(void);
const char *sc_style_id(int style);     /* NULL out of range */
const char *sc_style_label(int style);  /* display text, UTF-8 */
int         sc_progression_count(void);
const char *sc_progression_id(int prog);

/* Chord symbol built from the stated tones only (spec 6). `limit` is
 * SC_SYMBOL_FULL or SC_SYMBOL_GRID. When shortening moves the slash bass to the
 * cell's second line it goes to `second_line` (may be NULL: that step is skipped;
 * otherwise it is set to "" when unused). Returns the length of `out`. */
int sc_chord_symbol(const sc_chord *c, uint8_t key_root, uint8_t key_mode, int limit,
                    char out[SC_SYMBOL_MAX], char second_line[SC_SYMBOL_MAX]);

/* The "sounds as" line: the same naming run on the stated tones plus `add_mask`
 * (a frame's add_mask[r]). */
int sc_chord_sounds_as(const sc_chord *c, uint8_t key_root, uint8_t key_mode,
                       uint16_t add_mask, int limit, char out[SC_SYMBOL_MAX],
                       char second_line[SC_SYMBOL_MAX]);

/* Roman numeral (spec 6.8), UTF-8. `next` is the following slot (NULL: itself).
 * Returns the length in bytes. */
int sc_chord_numeral(const sc_chord *c, const sc_chord *next, uint8_t key_root,
                     uint8_t key_mode, char out[SC_NUMERAL_MAX]);

const char *sc_version(void);

#ifdef __cplusplus
}
#endif
#endif /* SC_SC_H */
