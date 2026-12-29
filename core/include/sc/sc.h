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
#define SC_MAX_CHORDS   32    /* one chord a bar over the longest loop; masks of chords are 32 bits */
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
typedef enum { SC_ENGINE_CHIP = 0, SC_ENGINE_FM, SC_ENGINE_WAVE, SC_ENGINE_SID,
               SC_ENGINE_QUAD, SC_ENGINE_SAMPLER, SC_ENGINE_DISC, SC_ENGINE_OPL, SC_ENGINE_CART, SC_ENGINE_COUNT } sc_engine_id;
typedef enum { SC_CHAR_NATIVE = 0, SC_CHAR_CLEAN, SC_CHAR_COUNT } sc_character_id;
typedef enum { SC_MACRO_TONE = 0, SC_MACRO_SHAPE, SC_MACRO_MOTION, SC_MACRO_SPACE } sc_macro_id;

/* ---- Notes ------------------------------------------------------------- */

enum {
    SC_NOTE_ANCHOR = 1 << 0, /* never moved early: bar one, slice boundaries */
    SC_NOTE_LEGATO = 1 << 1, /* takes over from the note before it in its seat, which ends here */
    SC_NOTE_GHOST  = 1 << 2,
    SC_NOTE_FULL   = 1 << 3, /* as long as it says: sc_feel.length_pct leaves it alone */
    SC_NOTE_FILL   = 1 << 4  /* a hit of a fill written for the groove: it keeps its place and its level */
};

/* The fast chip arpeggio: a whole chord on one voice, which runs through its notes dozens of times a
 * second (core/src/sc_arp.h). Whoever knows the chord folds it into one note with this. */
#define SC_ARP_NOTES    4
#define SC_ARP_RATE_MIN 10
#define SC_ARP_RATE_MAX 120
typedef struct sc_arp {
    uint8_t rate;               /* notes a second, whatever the tempo; 0 = the frame of the engine's own
                                   chip: 50 on SC_ENGINE_SID, 60 on the others */
    uint8_t count;              /* notes in the chord, 0 = a plain note */
    int8_t  semi[SC_ARP_NOTES]; /* above the note's own pitch, in the order they are played */
    uint8_t lifted;             /* 1: in place of a chord its seat's level was set for, so louder by what
                                   the missing voices would have added */
} sc_arp;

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
    uint8_t  roll;          /* a drum note: the roll it stands for (sc_band_roll and its ramp) until its hits
                               are written out, then set on every hit but the first. 0 on any other note */
    int8_t   glide_semis;   /* it starts this far from its pitch ... */
    uint16_t glide_ticks;   /* ... and is there after this long; 0 = no glide */
    sc_arp   arp;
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
    uint8_t  section;       /* 0 = goes on; 1, 2, 3 = section A, B, C starts here. See "Sections" below */
    uint16_t length_16ths;  /* usually 16 = one bar of 4/4 */
} sc_chord;

/* ---- Harmony bus: sections ----------------------------------------------- */

/* A loop can have a form: AABA, verse and chorus. It is made of sections, runs of whole bars with a letter.
 * They are written out chord by chord like any loop, and sc_chord.section marks where each one starts; a
 * letter that comes back is another statement of it. The marks are a form only if all of this holds, else
 * the song plays as one without (they stay where they are, for whoever edits it):
 *  - the first chord is marked, and there are 2 to SC_MAX_SECTIONS marks, all of them 1 to 3;
 *  - each marked chord starts on a bar line by the written lengths; its push does not move the section;
 *  - the loop is a whole number of bars, at most SC_MAX_LOOP_BARS;
 *  - every section has SC_SECTION_MIN_BARS bars or more.
 * No player reads this yet: a song sounds the same with its marks and without. */
#define SC_MAX_SECTIONS      8
#define SC_SECTION_LETTERS   3
#define SC_SECTION_MIN_BARS  2

typedef struct sc_section {
    uint8_t letter;         /* 1..3 = A, B, C */
    uint8_t statement;      /* 1.. : which playing of that letter */
    uint8_t chord, chords;  /* its first chord, and how many */
    uint8_t bar, bars;      /* its first bar, from 0, and how many */
    uint8_t varied;         /* 1: chords, lengths or pushes are not those of the letter's statement 1 */
} sc_section;

typedef enum {
    SC_FORM_OK = 0,
    SC_FORM_NONE,           /* no marks at all */
    SC_FORM_FIRST,          /* the first chord has none */
    SC_FORM_LETTER,         /* a mark that is no letter */
    SC_FORM_COUNT,          /* one section, or more than SC_MAX_SECTIONS */
    SC_FORM_OFF_BAR,        /* a section starts inside a bar */
    SC_FORM_LOOP,           /* the loop is no whole number of bars, or too long */
    SC_FORM_SHORT           /* a section is under SC_SECTION_MIN_BARS */
} sc_form_why;

/* The sections of these chords, in order. Returns how many, 0 = no form, and *why says why not (either
 * pointer may be NULL). Pure and bounded; the one reader of the marks, for players, screen and files. */
int sc_chord_sections(const sc_chord *chords, int count, sc_section out[SC_MAX_SECTIONS], sc_form_why *why);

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

/* Moves the root to a pitch class: writes degree and accidental and nothing else, named as spec 5.1 has
 * it. `triad` is the sc_triad the chord has there, or -1 for whatever the key gives. An auto triad
 * follows the new root, so state the triad if it has to stay. */
void sc_slot_set_root(sc_slot *f, uint8_t key_root, uint8_t key_mode, int root_pc, int triad);

/* The borrow action (spec 5.2): rewrites the slot to the parallel mode's chord on
 * the same degree, or back to the diatonic chord if it already is that chord.
 * Seventh bits, tensions and bass are kept. Returns false when the parallel mode
 * has the same chord there ("same": nothing changes). */
bool sc_slot_borrow(uint8_t h[4], uint8_t key_mode);

/* The scale of a mode: its seven notes in semitones above the tonic, rising from 0. This is the table the
 * diatonic chords are built from. A mode outside sc_mode is major, as in sc_song_compile(). */
const uint8_t *sc_mode_scale(uint8_t key_mode);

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
#define SC_BUSY_BARE 0xFF        /* sc_feel.busy: the bare tier, below 0 */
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

/* ---- Harmony bus: a chord from held notes -------------------------------- */

typedef enum {
    SC_FIND_NONE = 0,       /* nothing readable, or fewer keys than asked for: keep the chord there is */
    SC_FIND_ONE,            /* one pitch class: the key's own chord on that note */
    SC_FIND_TWO,            /* two pitch classes with a reading */
    SC_FIND_CHORD           /* three or more */
} sc_find_status;

typedef struct sc_found_chord {
    uint8_t  h[4];          /* the slot, as in an sc_chord. All 0 for SC_FIND_NONE, which are also the
                               bytes of the tonic triad: always read the status */
    uint8_t  status;        /* sc_find_status */
    uint8_t  root_pc;
    uint8_t  cost;          /* three pitch classes and up: how unusual the best held root is, 0 = plain.
                               Also set when that is why there is no chord. For tests and logs */
    uint8_t  rootless;      /* 1 = the root is not held; the bass supplies it */
    uint16_t filled;        /* pitch classes (bit 0 = C) the slot states but nobody holds */
    uint16_t dropped;       /* and those held that it neither states nor has as its bass */
} sc_found_chord;

/* The chord that `count` held MIDI notes make in this key, as one slot; returns out->status. Give it
 * the chord keys only. Any order, any doubling; notes over 127 are ignored, a key_mode of
 * SC_MODE_COUNT or more counts as major. With fewer than `min_keys` different notes held the answer is
 * SC_FIND_NONE: 1 (or 0) lets a single key be a chord, 3 asks for a whole one.
 *
 * What is held is stated; a missing third or fifth comes from the key. An inversion is just the chord,
 * bass_iv 0. Only a lowest note at least 5 semitones under the next, in a hand at least an octave wide
 * with three or more pitch classes, is meant as the bass. NONE: a second, three or more pitch
 * classes within a major third, seven or more of them, or notes no chord explains well.
 *
 * Pure: no memory of earlier calls, no allocation, bounded time. The same notes and key always give
 * the same slot. The slot always passes sc_slot_valid() and compiles without SC_HF_INVALID. For a
 * chord with no known next one, compile it with sc_harmony_compile_one(..., NULL, ...). */
sc_find_status sc_chord_find(uint8_t key_root, uint8_t key_mode, const uint8_t *notes, int count,
                             int min_keys, sc_found_chord *out);

/* Display text. */
#define SC_SYMBOL_MAX  16  /* buffer for a symbol, NUL included */
#define SC_SYMBOL_FULL 15  /* character limit of the full symbol */
#define SC_SYMBOL_GRID 9   /* character limit of the grid form */
#define SC_NUMERAL_MAX 32  /* buffer for a Roman numeral (UTF-8, NUL included) */

#include "sc/sc_voices.h" /* instrument and kit ids */

/* ---- Feel, patch, song ------------------------------------------------- */

/* Strum direction. Alternate is down on beats and up on off-beats, derived from the
 * note's tick (no state). */
typedef enum { SC_STRUM_UP = 0, SC_STRUM_DOWN, SC_STRUM_ALTERNATE } sc_strum_dir;

/* How a pitched player spreads his strength over the bar and the phrase (sc_feel.accent_shape). Stored in
 * songs: never renumber. */
typedef enum {
    SC_ACCENT_FLAT = 0,     /* as written: ghost, plain and accented notes, nothing between */
    SC_ACCENT_STEADY,       /* on one and three: rock, pop, country */
    SC_ACCENT_POCKET,       /* on the one, soft 16ths around it: funk, soul, R&B */
    SC_ACCENT_SWING,        /* chords on the off-beat, bass on two and four: jazz, blues */
    SC_ACCENT_OFFBEAT,      /* chords off the beat, bass on it: reggae, house */
    SC_ACCENT_CLAVE,        /* three, three, two: latin */
    SC_ACCENT_SINGING,      /* the phrase before the beat: classical, folk, film */
    SC_ACCENT_MACHINE,      /* a fixed pattern, nothing of a hand: electronic styles */
    SC_ACCENT_COUNT         /* this and higher values are played flat */
} sc_accent_shape;

/* A feel: how a seat is played. The fields are final so later feels need no format change;
 * anticipate is not read yet. The players of the band tables
 * (pattern >= 1) start the loop exactly on the grid whatever these say. */
typedef struct sc_feel {
    uint8_t  pattern;        /* pattern index for the seat's role: 0 = built-in
                                placeholder, k >= 1 = band table entry k - 1 (comp
                                pattern, bass figure or drum groove; on a section
                                seat 1 holds a pad, 2 and 3 a pad over the tonic or the fifth
                                of the key). An arp seat plays comp patterns as a second part
                                beside the chords. Out of range = placeholder. The lead has
                                a placeholder only. Placeholders ignore
                                pushes, swing, timing_ms, voicing and richness. */
    int8_t   timing_ms;      /* constant push (negative) or drag. On a drums seat only the
                                backbeat (snare, cross stick) moves, fills apart. At most
                                12 % of a 16th */
    uint8_t  loose_ms;       /* bounded variation, from the stateless hash: habits that
                                return in every bar and a slow drift, less on a chip than on
                                other engines (band_touch.h); a placeholder just scatters
                                its notes. On a drums seat 8 or more is a live player
                                (timing and velocity), about 2 a drum machine */
    uint8_t  strum_ms;       /* total spread across a chord, its first note on the beat. None
                                on SC_ENGINE_CHIP, at most 40 % of a 16th elsewhere */
    uint8_t  strum_dir;      /* sc_strum_dir: down starts with the low note */
    uint8_t  accent_shape;   /* sc_accent_shape of a seat with a band pattern, not the drums. Set by
                                sc_song_apply_style(); 0 leaves the part as it is written
                                (band/band_dynamics.h) */
    uint8_t  accent_depth;   /* 0..100. Drums seat: the pulse of closed hats and ride. Any other: how much
                                of accent_shape is played */
    uint8_t  balance;        /* 0..100, read with an accent_shape: how far the notes of a chord stay under
                                its top one, at 100 half as strong and the lowest 0.7 */
    uint8_t  length_pct;     /* 10..120 */
    uint8_t  voicing;        /* chords seat, voicing template:
                                0 default: spread, lifted clear of a playing bass seat
                                  and then without its root while three notes remain
                                1 spread  2 spread, lifted  3 triad  4 triad, lifted
                                5 low  6 rootless two-hand keys; others = default.
                                1..6 are played as they are, bass seat or not */
    uint8_t  busy;           /* SC_BUSY_BARE, or 0 sparse .. 100 busy: 0..33, 34..66 and
                                67..100 are the density tiers. They scale velocity by 85, 100, 112 %; most
                                drummers play other notes in each as well, at 94, 100, 104 % */
    uint8_t  anticipate;     /* 0 or 1 */
    int8_t   ghost_ms;       /* drums seat: timing_ms for the ghost notes */
    int8_t   hat_ms;         /* drums seat: and for the hats and the ride, the pedal apart */
    uint8_t  drag_lo_ms;     /* a seat with a band pattern, not the drums: it plays late, each bar */
    uint8_t  drag_hi_ms;     /* by a drawn amount from lo to hi, at most 60 and 45 % of a 16th. Takes
                                the place of timing_ms, and loose_ms then counts in full on every
                                engine. The first note of the loop stays on the grid. hi 0 = none */
    uint8_t  arp_rate;       /* sc_arp.rate of the chords that one voice plays: 0, or notes a second */
} sc_feel;

typedef struct sc_patch {
    uint8_t engine;          /* sc_engine_id */
    uint8_t character;       /* sc_character_id */
    uint8_t ensemble;        /* 0..100: how much of an ensemble the seat's sound gets, 0 = none.
                                Higher values count as 100. A section seat has it on every engine,
                                chords, arp and lead only on SC_ENGINE_FM (a chorus), bass and
                                drums never. It sways with the position in the loop, so every pass
                                is the same (sc_ensemble.c) */
    uint8_t voice;           /* which of the engine's voices the seat plays: 0 = the one of its
                                role, 1 + r = that of sc_seat_role r, SC_VOICE_BANK up = an
                                instrument (sc_voices.h). A drums seat plays the engine's kit
                                (0) or an extra one (SC_VOICE_KIT up), and nobody else can;
                                other values = 0. Set it with sc_seat_set_voice(), which brings
                                the voice's macros too */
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
    uint8_t  echo;           /* 0..100: how much of the seat goes to the band's shared echo, on
                                top of its level; 0 = dry. Higher values count as 100. The
                                echo follows the tempo, its repeats get darker and end within
                                a bar, and its sound comes from the engine of the first enabled
                                chords seat (sc_echo.c). 0 on every seat = no echo at all */
    uint8_t  tone;           /* 0..100: how far a low-pass over the whole seat is closed, with its chip's
                                own dirt coming up as it goes: coarse steps on SC_ENGINE_CHIP,
                                overdrive on SC_ENGINE_FM, soft saturation on SC_ENGINE_WAVE. Only
                                ever darker and dirtier than the plain sound; 0 = off. Bass keeps its
                                root (sc_tone.c) */
    uint8_t  sweep;          /* 0 = the filter stands still; else it opens and closes again about once
                                every so many bars, always a whole number of times per loop. Does
                                nothing while `tone` is 0 */
    uint8_t  room;           /* 0..100: how much of the seat goes to the band's shared room, on top of
                                its level; 0 = dry. The room is that of the chip of the first enabled
                                chords seat: a bright plate on SC_ENGINE_FM, a large one on
                                SC_ENGINE_WAVE; SC_ENGINE_CHIP has none and plays the note again
                                twice instead, softly. It ends within a second. Of a kit the snare
                                sends most and the kick next to nothing, less what the kit has in its
                                own sound; only the first enabled drums seat sends (sc_room.c) */
    int8_t   pan;            /* where the seat stands: -100 left .. 100 right, 0 = the centre. Bass
                                and drums stay in the centre whatever this says */
    uint8_t  spread;         /* 0..100: how wide the seat's own sound is: the notes of a chord from
                                low to high and the taps of its ensemble, or the pieces of the
                                kit around the kick. Nothing for bass. Both of these are heard as
                                far as sc_song.width lets them */
    uint8_t  pump;           /* 0..100: how far the seat dips where the drummer's groove has a kick, whether
                                he is heard or not; 0 = not at all. Nothing for drums (sc_shape.c) */
    uint8_t  swell_from;     /* a level that grows over each chord: how many percent under full it starts, */
    uint8_t  swell_to;       /* and ends. Both 0 = none, and nothing for drums. A falling one ends lower */
    uint8_t  swell_beats;    /* 0 = over each chord; else over so many beats, counted from the loop start.
                                The last one ends with the loop, so 128 and more is one over all of it */
    uint8_t  swell_turn;     /* 1..99: it gets to swell_to after so many percent of its time and goes back
                                to swell_from in the rest; 0 = it gets there at the end */
    uint8_t  swell_curve;    /* sc_swell_curve */
} sc_seat;

typedef enum {
    SC_SWELL_EVEN = 0, SC_SWELL_LATE /* most of it near the top */, SC_SWELL_EARLY
} sc_swell_curve;

/* An immutable snapshot. The control thread builds a new one and posts it;
 * the audio thread only ever reads. */
typedef struct sc_song {
    float    tempo_bpm;
    uint8_t  swing_pct;      /* 50..75, same scale as hardware samplers */
    uint8_t  swing_grid;     /* 16 or 8 */
    uint8_t  key_root;       /* pitch class */
    uint8_t  key_mode;       /* sc_mode */
    uint8_t  chord_count;
    uint8_t  width;          /* 0..100: how much of the stereo field is used, by the seats' pan and
                                spread and by the echo's repeats. 0 = mono, both channels the
                                same samples. The mono sum of the channels is the mono mix at any
                                width, and lows stay in the centre (sc_stereo.h) */
    uint8_t  feel;           /* which of its style's feels the band plays, 0 = the default. Kept
                                by sc_song_apply_style(), read by sc_song_seat_player() */
    int8_t   tone;           /* TONE and SPACE of the whole song, -100..100, on top of what the seats */
    int8_t   space;          /* ask for (sc_seat.tone; echo and room). 0 = as they are, -100 = none,
                                100 = as much as suits each role, also on seats that have none.
                                sc_song_set_tone() and sc_song_set_space() take plain amounts */
    uint8_t  tape;           /* 0..100: the whole mix as if it came off a cassette: rounder, duller, a
                                little out of tune now and then, with hiss in the upper third. 0 =
                                off, and higher values count as 100 (sc_tape.c) */
    uint8_t  vinyl;          /* the same for a record: crackle, a little duller, the lows in the
                                centre. With both on the tape comes first. No style asks for either;
                                sc_song_apply_style() sets both to 0. The noise of both is another
                                one in every take and repeats with the loop (sc_vinyl.c) */
    uint8_t  drums_next;     /* 1 = where a feel has newer parts than the ones older songs play
                                (grooves of its own style, in a few styles chords and bass too),
                                it gets them. Set it before sc_song_apply_style() or
                                sc_song_seat_player(), which read it. 0 = as always */
    uint8_t  swing_ease;     /* 1 = a swing of 67 on 8ths evens out from 140 BPM on, down to 60 at
                                220, for everybody. Set by sc_song_apply_style() */
    uint8_t  hardware;       /* 1 = hardware mode: seats on the old chips (sc_engine_has_hardware) as such
                                a chip was heard. Places of its own, all the way at any width but 0:
                                bass, drums and lead in the centre, the first chords seat left, section
                                and arp right, whoever is left to the emptier side; no spread, no
                                ensemble, tone filter or room; the echo is one bright repeat from the
                                other side. Amounts and places stay in the song and come back with 0.
                                Tape and vinyl are as they are set. No function here sets it, not even
                                sc_song_apply_style(): a new song is the application's to decide.
                                0 = as always (sc_hardware.c) */
    int8_t   pump;           /* sc_seat.pump of the whole song, as `tone` and `space` are for theirs */
    uint8_t  pump_release;   /* how long a dip takes to come back, in percent of a beat; 0 = 75 */
    uint8_t  pump_four;      /* 1 = the dips are on every beat, whatever the groove. So they are without one */
    uint8_t  own_fills;      /* 1 = where a groove has fills written for it the drummer plays those: by himself,
                                at the end of a phrase and when he is asked (SC_CMD_FILL). A groove that has
                                none is played as ever. Nothing here sets it: an application does for new
                                songs. 0 = the general fills everywhere, as songs had them before */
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

/* sc_chord_sections() of a song's chords. */
int sc_song_sections(const sc_song *song, sc_section out[SC_MAX_SECTIONS], sc_form_why *why);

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

/* ---- Prints -------------------------------------------------------------- */

/* A print is the loop as it is heard, laid out for a sampler to record or for a file: silence,
 * a downbeat on an exact frame, the loop a number of times, an exact end. The same request
 * drives a live print (post SC_CMD_PRINT, record the audio output) and a file print
 * (sc_print_render, further down), and both run the same engine code.
 *
 *   |-- pre-roll: true zeros --|-- loop 1 --|-- loop 2 --| zeros, or the tail, then zeros
 *   start                      downbeat                  end
 *
 * Seats: what is heard is printed. A muted or disabled seat stays silent, a seat whose print
 * flag is 0 is left out, and the drums also follow `drums`. A seat left out of the print still
 * plays unheard, so the others keep the voicings they had with it.
 *
 * Tempo: unless `keep_tempo` is set, the tempo moves to the nearest one at which every beat
 * and every region is a whole number of frames, so all bars and regions are exactly equal.
 * The move is at most half a frame per beat (20 millionths at 100 BPM and 48 kHz). A tempo
 * that already fits is not touched, and the print is then the same samples as playback. */

typedef enum {
    SC_PRINT_DRUMS_FOLLOW = 0, /* the drums seat's print flag decides */
    SC_PRINT_DRUMS_OFF,
    SC_PRINT_DRUMS_ON          /* printed if the drummer is playing (enabled, not muted) */
} sc_print_drums;

typedef enum {
    SC_PRINT_END_STOP = 0,     /* true zeros from the end frame on: the loop is cut there */
    SC_PRINT_END_RING          /* notes are released at the end frame and ring out, at most
                                  SC_PRINT_TAIL_MAX_MS */
} sc_print_end;

/* What sounds at the downbeat besides the first notes. */
typedef enum {
    SC_PRINT_START_WRAP = 0,   /* the end of the loop plays unheard through the pre-roll, so
                                  loop 1 opens with whatever rings or is held across the
                                  loop point and the file loops onto itself */
    SC_PRINT_START_CLEAN       /* nothing: every voice, filter and gain starts from rest */
} sc_print_start;

#define SC_PRINT_MAX_LOOPS    64
#define SC_PRINT_MAX_REGIONS  64
#define SC_PRINT_TAIL_MAX_MS  8000
#define SC_PRINT_GAP_MS       1000 /* least silence between a count-in and the downbeat */

/* A print request. Start from sc_print_default() or sc_print_chops(). Values out of range
 * are clamped. */
typedef struct sc_print {
    uint16_t loops;          /* 1..SC_PRINT_MAX_LOOPS */
    uint16_t preroll_ms;     /* pre-roll: the longer of the two; both 0 = none. With echo in
                                the print a wrapped start takes at least two bars, so that the
                                echo of the loop's last bar is complete at the downbeat; with a room
                                in it, a bar, a second and the length of the room */
    uint8_t  preroll_bars;   /* bars of 4/4 */
    uint8_t  count_in;       /* 1: a bar of four clicks at the start of the pre-roll, then only
                                zeros for whole bars, SC_PRINT_GAP_MS at least. Lengthens the
                                pre-roll if needed and changes nothing from the downbeat on.
                                The clicks are on the output: a sampler that is already armed
                                on a threshold starts at the first one. Arm it in the gap */
    uint8_t  drums;          /* sc_print_drums */
    uint8_t  end;            /* sc_print_end */
    uint8_t  start;          /* sc_print_start */
    uint8_t  regions;        /* 0, or chop-ready: this many equal regions per loop. The first
                                chord ignores its push, so it starts on the downbeat, and a
                                note on a region line is never played early. The pattern is not
                                changed: one that rests on beat one still does */
    uint8_t  keep_tempo;     /* 1: exact song tempo; bars may then differ by one frame */
    uint8_t  stem;           /* 0 = the mix, or a mask of seats (bit = seat index) to hear
                                alone. The whole band still plays unheard, with the mix's
                                limiter, so the stems add up to the mix */
} sc_print;

/* One loop, one bar and at least a second of pre-roll, no count-in, drums by their flag,
 * wrapped start, dead stop. */
void sc_print_default(sc_print *p);
/* The same as a chop-ready print: `regions` equal regions and a clean start. */
void sc_print_chops(sc_print *p, uint8_t regions);

/* A print worked out in frames. Everything is measured from the downbeat. */
typedef struct sc_print_plan {
    uint32_t sample_rate;
    float    tempo_bpm;      /* the tempo printed at */
    uint8_t  tempo_exact;    /* every beat and region is a whole number of frames */
    uint8_t  regions_equal;  /* region k starts at exactly k * region_frames */
    uint8_t  regions_on_beat;
    uint8_t  seats;          /* mask of the seats that can be heard, for a list of stems */
    uint32_t loops;
    uint32_t loop_16ths;     /* length of the loop in 16th notes; 16 = one bar */
    uint64_t preroll_frames; /* live print only: a file starts at the downbeat */
    uint64_t loop_frames;
    uint64_t region_frames;  /* 0 without regions */
    uint64_t frames;         /* loops * loop_frames: the bar-exact part */
    uint64_t tail_max;       /* most frames that can follow it, 0 for SC_PRINT_END_STOP */
} sc_print_plan;

/* Pure and bounded; for the screen, file headers and tests. False for a NULL argument or
 * sample rate 0. */
bool sc_print_plan_make(const sc_song *song, const sc_print *p, uint32_t sample_rate,
                        sc_print_plan *out);

typedef enum {
    SC_PRINT_OFF = 0,        /* no print since the last play, stop or start */
    SC_PRINT_PREROLL,
    SC_PRINT_LOOP,
    SC_PRINT_TAIL,           /* SC_PRINT_END_RING only */
    SC_PRINT_DONE            /* finished; stays until the next SC_CMD_PLAY, STOP or PRINT */
} sc_print_phase;

/* ---- Commands: control thread to audio thread, lock-free --------------- */

typedef enum {
    SC_CMD_PLAY = 1,      /* start the loop from bar one, also while it plays; with the song posted
                             last, which then no longer waits for its bar line */
    SC_CMD_STOP,          /* notes are released, and they and the echo ring out (the echo within
                             a bar); a print is cut to silence */
    SC_CMD_SONG,          /* u.song: swap to this snapshot at the next bar line. The loop keeps its
                             place, or with sc_cmd.from_top starts again at its first chord */
    SC_CMD_NOTE_ON,       /* u.live: play now or on the next beat, for auditioning */
    SC_CMD_NOTE_OFF,      /* u.live */
    SC_CMD_ALL_NOTES_OFF,
    SC_CMD_PRINT,         /* u.print: print the song that is playing or loaded. What is
                             sounding fades out in 5 ms, then the pre-roll begins. A song
                             posted before this command is used even if its bar line has not
                             come yet; one posted during the print waits until it is over (keep
                             it valid). SC_CMD_STOP cancels, SC_CMD_PLAY cancels and plays,
                             another SC_CMD_PRINT starts over. Notes played during it are
                             printed, see "Live notes in a print" below. The engine is stopped
                             afterwards. Nothing happens if no song is loaded. */
    SC_CMD_SEAT_MUTE,     /* u.mute: a performance move, like the two below */
    SC_CMD_FILL,          /* u.fill: the drummer plays a fill */
    SC_CMD_LIVE_RESET,    /* every seat back in at once, nothing waiting, no fill; a held chord is let go */
    SC_CMD_HOLD_CHORD,    /* u.hold: the band plays this chord until it is let go, see "Held chords" */
    SC_CMD_RELEASE_CHORD  /* back to the loop's own chords at the end of the bar */
} sc_cmd_type;

/* When a command is taken up. With sc_cmd.frame 0 as soon as the engine sees it: at the start of a chunk
 * of at most 256 frames, in practice at the start of the next sc_engine_render() call. With a frame, on
 * the clock of sc_stats.frames_rendered, exactly there, whatever the block size: a note played by hand
 * sounds a fixed time after its key instead of up to a block later. A frame that has passed means now, and
 * so does one more than SC_CMD_AHEAD_MS ahead, which is a fault. Commands are always taken in the order
 * they were posted, so one posted behind a stamped one waits for it. */
#define SC_CMD_AHEAD_MS 100

/* Held chords. SC_CMD_HOLD_CHORD gives the band a chord to play in place of the loop's, which goes on
 * underneath unheard. It makes no sound of its own and never touches the song.
 *  - It lands on the beat after the key was pressed. Pressed at most late_ms after a beat (or a quarter
 *    of a beat, if that is shorter), it counts for that beat and lands at once.
 *  - Another SC_CMD_HOLD_CHORD replaces one that still waits, or follows one that is heard, by the same rule.
 *  - At the landing chords, section and bass let go and strike the new chord, also where their part
 *    rests. The arp goes on with its figure on the new notes. Drums and live notes do not change.
 *  - From there every player plays his part as if the loop had this chord in every bar.
 *  - SC_CMD_RELEASE_CHORD: the chord lasts to the end of the bar (or of a loop that stops short of one),
 *    then the loop is heard at the place it has reached. Let go before it has landed, it still lands and
 *    lasts for that bar.
 *  - A new song leaves it alone: from its bar line on its players play the chord. The notes stay if the key
 *    changes, because the slot is read in the key it came with.
 *  - Mutes and fills work as ever. SC_CMD_STOP ends it; if it is still held then, or pressed while the band
 *    is stopped, SC_CMD_PLAY starts on it.
 *  - In a live print it is heard and printed. Held at the downbeat it lands there, on that frame; let go
 *    in the pre-roll it is not in the print. In file prints nobody plays.
 *  The same commands at the same frames give the same samples. A sustain pedal is not the engine's: hold the
 *  release back while it is down. */

/* Performance moves. They act on what is heard, not on the song: nothing here waits for a new
 * snapshot or for the look-ahead. A command is taken up at the first frame of the next
 * sc_engine_render() call, so from post to sound it takes at most one render block plus
 * whatever the audio device buffers. One that names a musical point then waits for that point
 * and lands on its exact frame. The same commands at the same frames give the same samples.
 *
 * Mutes are a layer of their own on top of sc_seat.enabled and sc_seat.muted: a seat is heard
 * if the song plays it and it is not muted here. A new snapshot, SC_CMD_STOP and SC_CMD_PLAY
 * leave them alone; only SC_CMD_LIVE_RESET clears them all.
 *  - Muting ends the seat's sequenced notes: drums are choked in 5 ms, bass, arp and lead fade
 *    in 10 ms, chords and sections are released and gone after 60 ms. The seat's echo is not
 *    cut: nothing new goes into it, and the repeats of what was played ring out.
 *  - Notes played with SC_CMD_NOTE_ON are not muted: the player rests, the instrument does not.
 *  - An unmuted seat comes back with the next note its part has; a chord that began while it
 *    was out is not taken up halfway.
 *  - At a musical point a note counts by where it is written, not by its feel: one that belongs
 *    to the beat but is played a little early is muted, or comes back, with the beat.
 *  - While stopped there is no beat to wait for, so everything takes effect at once.
 *
 * A live note can wait for a musical point in the same way (u.live.quantize) and end by itself
 * (u.live.length_16ths). SC_CMD_NOTE_OFF for a note still waiting takes it back, and so do
 * SC_CMD_ALL_NOTES_OFF, SC_CMD_STOP, SC_CMD_PLAY and a print. At most SC_LIVE_NOTES wait; one more
 * is not played. A waiting note starts after the band's own notes of the same frame.
 *
 * Live notes in a print: a live print holds what is played during it, sample for sample what the
 * same notes give in playback.
 *  - What sounded or was held before SC_CMD_PRINT fades out with the rest and does not come back.
 *  - The pre-roll and count-in stay silent. A note struck in them and still held at the downbeat
 *    starts there, on that exact frame, after the band's own; one let go before is not in the print.
 *  - From the downbeat to the end a note starts and ends where it is played. It is not moved to
 *    a region line and rings across one, and it is in that pass of the loop only.
 *  - At the end a held note is cut there (SC_PRINT_END_STOP) or let go there (SC_PRINT_END_RING).
 *    A note struck after the end is not played, until SC_CMD_STOP, PLAY or the next print.
 *  - The instrument of a seat that is left out can be played: its notes are printed, its player's
 *    still are not. In a stem they belong to their seat, so the stems of the same notes add up.
 *  - SC_CMD_ALL_NOTES_OFF during a print ends the live notes only.
 * File prints have nobody playing and hold the band alone.
 *
 * A fill replaces the drummer's part from now on and ends on the next line with a hit there;
 * the first hit comes on the next 16th (swung as the groove is). Which fill it is depends only
 * on the take, the bar and the 16th it starts on. Another SC_CMD_FILL replaces the one playing.
 * A fill written for the groove (sc_song.own_fills) is lined up with its end, so a late press hears
 * the last of it; limbs it leaves alone play on, and one that is silence is told at once (SC_UI_FILL).
 * Nothing happens but a refusal (sc_stats.fills_refused, SC_UI_FILL) if no drummer is heard,
 * or while stopped or printing. Muting the drums ends the fill.
 *
 * Prints ignore all of this: a print is the take. Its first act is to end a fill and to let
 * waiting mutes take effect; mutes and SC_CMD_LIVE_RESET during it only set the state. The
 * state is heard again at the next SC_CMD_PLAY after it. */
typedef enum {
    SC_QUANT_NOW = 0,
    SC_QUANT_16TH,        /* the next straight 16th */
    SC_QUANT_BEAT,
    SC_QUANT_BAR          /* bar line, or the end of a loop that stops short of one */
} sc_quantize;            /* on the line itself, the next one is that one */

typedef enum {
    SC_FILL_TO_BAR = 0,   /* to the next bar line */
    SC_FILL_TO_BEAT,      /* to the next beat */
    SC_FILL_ONE_BAR       /* a whole bar: this one if it is still on its first 16th, else the
                             next one. A fill that is playing is played to its end first */
} sc_fill_length;

#define SC_FILL_ENERGIES 3 /* 0: light, lands on the kick. 1: as the drummer plays them, lands on
                              the crash. 2: louder with kicks on the beats, crash and kick.
                              A fill that lands inside a bar lands on the kick, 2 on both */

#define SC_LIVE_NOTES 16   /* live notes that can wait at the same time */

/* A chord as it was named, with the key it was named in. */
typedef struct sc_held_chord {
    uint8_t h[4];            /* slot bytes */
    uint8_t key_root, key_mode;
} sc_held_chord;

#define SC_LATE_MS 90        /* the late window the players are used to */

typedef struct sc_cmd {
    uint8_t type;
    uint8_t from_top;        /* SC_CMD_SONG only, 0 or 1. 1: from its bar line on the song plays from
                                its first bar, as after SC_CMD_PLAY, for new chords that are to be
                                heard from their beginning. What the old song still holds is let go on
                                the line; its release, echo and room ring out over the new one. Once
                                nothing of it is left, every pass is sample for sample what a fresh
                                start would play. 0: the loop goes on at the bar it had reached. A
                                song that replaces one still waiting takes this wish over from it. No
                                difference while stopped or printing: play starts at the top anyway.
                                Not part of the song, so nothing of it is saved. */
    union {
        const sc_song *song; /* must stay valid until a later SC_CMD_SONG replaces it
                                and sc_stats.song_serial has advanced */
        struct { uint8_t seat, pitch; uint16_t velocity;
                 uint8_t quantize;          /* sc_quantize; 0 = now */
                 uint8_t length_16ths; } live; /* 0 = until its SC_CMD_NOTE_OFF */
        sc_print print;
        struct { uint8_t seat, on, quantize; } mute; /* on: 1 = mute; quantize: sc_quantize.
                                The newest command for a seat replaces one still waiting */
        struct { uint8_t length, energy; } fill; /* sc_fill_length, 0..SC_FILL_ENERGIES - 1 */
        struct { int64_t pressed;    /* frame the chord's first key went down at, 0 = now */
                 uint8_t h[4];       /* slot bytes */
                 uint8_t key_root, key_mode; /* the key they count from */
                 uint8_t late_ms;    /* the late window: SC_LATE_MS, or 0 = always the next beat */
        } hold;
    } u;
    uint64_t frame;          /* when; 0 = now. See "When a command is taken up" */
} sc_cmd;

/* One producer at a time. The queue has no lock: two threads may both post only if a lock of their own
 * keeps them apart, held for this call (and for whatever table decides what is posted, so that the order in
 * the queue is the order of the decisions). The audio thread must never take that lock, and never posts.
 * Returns false if the queue is full; the caller may retry. */
bool sc_engine_post(sc_engine *e, const sc_cmd *cmd);

/* ---- Stats: audio thread to control thread, lock-free ------------------ */

typedef enum { SC_CHORD_WAITS_NOT = 0, SC_CHORD_WAITS, SC_CHORD_WAITS_LOOP } sc_chord_wait;
typedef enum { SC_FILL_NONE = 0, SC_FILL_WAITING, SC_FILL_PLAYING } sc_fill_state;

typedef struct sc_stats {
    uint64_t frames_rendered;
    uint32_t song_serial;    /* increments each time a posted song takes effect */
    uint32_t bar, beat, tick_in_beat;
    uint16_t voices_active;
    uint16_t voices_stolen;  /* running total */
    uint16_t commands_dropped;
    uint8_t  playing;
    float    peak[SC_CHANNELS]; /* since the last call to sc_engine_stats */

    /* Print progress. `playing`, `bar` and `beat` run from the downbeat to the end; during
     * the pre-roll and the tail `playing` is 0. The interface events (sc_events.h) report
     * neither the unheard pre-roll nor the seats left out. */
    uint8_t  print_phase;        /* sc_print_phase */
    uint8_t  print_beats_to_go;  /* pre-roll: beats until the downbeat, rounded up, for a
                                    count on the screen (at most 255); else 0 */
    uint16_t print_loop;         /* loop being played, from 0 */
    uint16_t print_loops;
    uint32_t prints_done;        /* prints that reached their end; a cancelled one does not
                                    count */
    uint64_t print_downbeat;     /* frame of the downbeat, on the frames_rendered clock */
    uint64_t print_end;          /* first frame after the last loop, same clock */
    uint64_t print_frames_to_go; /* to print_end, pre-roll included; 0 in the tail and after */

    /* Performance moves, as of the end of the block. SC_UI_MUTE and SC_UI_FILL (sc_events.h)
     * tell the exact frames. */
    uint8_t  live_mutes;         /* mask of seats muted by SC_CMD_SEAT_MUTE */
    uint8_t  live_waiting;       /* mask of seats whose change waits for its musical point */
    uint8_t  live_fill;          /* sc_fill_state; waiting = SC_FILL_ONE_BAR before its bar */
    uint16_t fills_refused;      /* running total */

    /* The held chord, as of the end of the block. SC_UI_CHORD tells the exact frames. */
    uint8_t  chord_down;         /* the player holds one */
    uint8_t  chord_heard;        /* chord_now is what the band plays, else the loop */
    uint8_t  chord_waits;        /* sc_chord_wait: what comes at chord_at */
    sc_held_chord chord_now, chord_next; /* next: also one that waits for play or a downbeat */
    uint64_t chord_at;           /* frame of the change that waits, 0 = none or not known yet */
} sc_stats;

void sc_engine_stats(sc_engine *e, sc_stats *out);

/* ---- Helpers shared by the app, the tools and the tests ----------------- */

/* Fills `song` with a playable four-chord demo using the chip engine. */
void sc_song_demo(sc_song *song);

/* Exact loop length in frames for the song at this sample rate: the sum of chord
 * lengths, computed in double precision and rounded once. */
uint64_t sc_song_loop_frames(const sc_song *song, uint32_t sample_rate);

/* Compiles every slot of the song into song->frames (two passes over the loop,
 * wrapping) and stamps frames_sig. Bounded, no allocation: the engine does it for a held chord. */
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

/* Lets a seat play another voice: 0 = its own again, 1 + r = that of sc_seat_role r, or an
 * instrument id. An instrument the engine lacks is kept and its stand-in heard.
 * What the seat plays does not change, only its sound. The macros are set to where that voice
 * is at home, its own ones included, since on the chip engine they are most of the difference;
 * engine, character, ensemble and level stay. A drums seat takes 0 or a kit id and keeps its
 * macros. Anything else is refused (false, seat untouched). Nothing to recompile. Control
 * thread. */
bool sc_seat_set_voice(sc_seat *seat, uint8_t voice);

/* The role whose voice the seat plays, or for an instrument the role it is at home on: patch.voice
 * resolved, never out of range. */
uint8_t sc_seat_voice_role(const sc_seat *seat);

/* What the seat's engine plays for it: a sc_seat_role, an instrument id the engine has, or for a
 * drums seat a kit id. An instrument the engine lacks gives its stand-in, nonsense the role. */
uint8_t sc_seat_voice(const sc_seat *seat);

/* Name, family (sc_voice_family) and presence of an instrument or kit id on an engine. */
const char *sc_voice_name(uint8_t engine, uint8_t id); /* NULL: the engine does not have it */
int sc_voice_family_of(uint8_t id);                     /* role voices included; -1: unknown */

/* An effect sound (sc_fx_id): "ZAP". NULL: the engine has no such one. Every engine has eight. They are
 * for one-shots (SC_SHOTS_EFFECTS); in a song such an id is like any unknown one: the role's own voice. */
const char *sc_fx_name(uint8_t engine, uint8_t id);

/* Gives chords, section, bass, arp, lead and drums the sounds of a style. Call it after
 * sc_song_apply_style() and sc_song_set_engine(); the Shape a style chose for its pattern stays.
 * Where sc_song.feel has sounds of its own they come before the style's. */
bool sc_song_apply_style_sounds(sc_song *song, int style);

/* Short display name of a voice on an engine ("SQUARE LEAD", "TINE PIANO"), ASCII capitals, at
 * most SC_VOICE_LABEL_LEN characters; SC_SEAT_DRUMS names the kit. NULL for an unknown one. */
#define SC_VOICE_LABEL_LEN 12
const char *sc_voice_label(uint8_t engine, uint8_t role);

/* Gives every seat this sound engine (sc_engine_id). Characters, macros and levels stay, so
 * a seat on SC_CHAR_NATIVE takes the new engine's own character. An unknown engine leaves
 * the song untouched. Nothing to recompile. Control thread. */
void sc_song_set_engine(sc_song *song, uint8_t engine);

/* Short display name of an engine ("8-BIT", "16-BIT FM", "WAVETABLE", "6581 SYNTH"), NULL for an unknown one. */
const char *sc_engine_label(uint8_t engine);

/* Index of the first enabled seat with this role, or -1. */
int sc_song_find_seat(const sc_song *song, uint8_t role);

/* The seat a melody is played on, by hand or in a print of single notes: seat SC_SEAT_LEAD if a lead sits
 * there, else the first enabled lead. With no lead it is -1 while a chair is free (a player can be put
 * there), and the first chords seat when all are taken, or seat SC_SEAT_LEAD without one of those. */
int sc_song_melody_seat(const sc_song *song);

/* True when an enabled, unmuted bass seat is playing. Frame consumers use it to
 * decide whether the chords may drop the root (the lift rule). */
bool sc_song_bass_playing(const sc_song *song);

/* Copies `src` to `dst` with every seat whose print flag is 0 disabled. SC_CMD_PRINT and
 * sc_print_render() do not need it: they read the flags themselves. */
void sc_song_for_print(sc_song *dst, const sc_song *src);

/* Turns the song into another take: the same chords, every seat's take seed changed. Take 0
 * leaves it alone, and a song that is already take k has to be rebuilt from take 0 first.
 * Nothing to recompile. */
void sc_song_set_take(sc_song *song, uint32_t take);

/* ---- File prints ----------------------------------------------------------- */

/* These render into a callback instead of an audio device. No memory, no files: the caller
 * brings a second engine (its own sc_engine_init at the sample rate the file should have,
 * never the engine that is playing) and writes what the callback receives. They take as long
 * as rendering takes, so call them from a worker thread. The song must not change meanwhile;
 * give them their own copy. Whatever the engine was doing before is dropped, so one engine
 * can be used for any number of prints, and equal requests give equal samples. */

/* Receives interleaved stereo in blocks of at most 256 frames, in order. Return false to
 * cancel. While one-shots are being measured, which comes first, it is called with 0 frames after each
 * slice, so that a long print can be cancelled then too. */
typedef bool (*sc_print_sink)(void *user, const float *stereo, uint32_t frames);

/* The print from the downbeat on: plan.frames, then the tail if it rings (up to
 * plan.tail_max more). `preroll_*` and `count_in` do not apply. A wrapped start runs whole
 * passes of the loop first (at least four seconds, and the length of echo or room on top), so loop 1
 * equals the later loops. The live print, if nobody plays along, gives the same samples whenever
 * nothing that sounds at
 * the loop point, or is still in the echo or room there, began earlier than its pre-roll. Returns the
 * frames delivered. */
uint64_t sc_print_render(sc_engine *e, const sc_song *song, const sc_print *p,
                         sc_print_sink sink, void *user);

/* ---- What was played during a live print -------------------------------------------------------- */

/* The engine keeps the live notes and held chords of the last print, so that the same print can be made again as a
 * file: whole, or only the line that was played (sc_print.stem). */
#define SC_PLAYED_MAX 4096
typedef struct sc_played {
    int64_t  at;             /* frames from the downbeat; -1: struck before it, starts on it */
    uint8_t  type;           /* SC_CMD_NOTE_ON, SC_CMD_NOTE_OFF, SC_CMD_ALL_NOTES_OFF, SC_CMD_HOLD_CHORD or
                                SC_CMD_RELEASE_CHORD */
    uint8_t  seat, pitch, quantize, length_16ths; /* of a chord: key_root, key_mode, 0, late_ms */
    uint16_t velocity;
    uint8_t  h[4];           /* a held chord's slot */
    int32_t  before;         /* and how many frames before `at` it was pressed */
} sc_played;

/* Copies them. 0: nobody played or held a chord; -1: more than SC_PLAYED_MAX or `cap`, and then nothing is copied.
 * On the control thread, once sc_stats.prints_done has gone up, or print_phase is off again after
 * SC_CMD_STOP, and before the next SC_CMD_PRINT. */
int sc_engine_played(sc_engine *e, sc_played *out, int cap);
/* How many chords were held in it, for its name and its note. */
int sc_played_chords(const sc_played *k, int n);
/* The seats notes were played on. */
uint8_t sc_played_seats(const sc_played *k, int n);
/* The same as a value for sc_print.stem that holds the played line and nothing else. 0 if there is
 * none, or if a player of the band is in the print on one of these seats. A lead has no part of his
 * own. */
uint8_t sc_played_line(const sc_song *song, const sc_print *p, const sc_played *k, int n);
/* The live print again, from the downbeat on, with an engine of the caller's own at the sample rate
 * of the live one: `song` and `p` as they were posted, `k` as sc_engine_played() gave it. The same
 * samples as the live print, or with p->stem the part of them those seats have. The stems
 * add up to the mix: each has its own echo and room, the limiter, tape and record go by the whole
 * mix, and tape and record noise goes to the first seat whose player is in the print. */
uint64_t sc_print_replay(sc_engine *e, const sc_song *song, const sc_print *p, const sc_played *k, int n,
                         sc_print_sink sink, void *user);

/* `takes` prints one after the other, takes first_take, first_take + 1 and so on of the
 * song (which is take 0). Each is rendered on its own, so nothing of one take is heard in the
 * next and each loops by itself. With SC_PRINT_END_STOP every take is plan.frames long. */
uint64_t sc_print_session(sc_engine *e, const sc_song *song, const sc_print *p,
                          uint32_t first_take, uint32_t takes, sc_print_sink sink, void *user);

/* One-shots: one hit per slice, all slices equally long. An effect that is on is in the print, as
 * the seat has it at the start of the loop: tone (a sweep stands still there), ensemble, width,
 * echo and room (each hit has its own tail, and every slice is as much longer as that takes), tape
 * and vinyl (each slice has noise of its own). A spare slice is silent. Every slice starts from rest
 * on its hit and has faded to true zeros by its end. The chords are voiced as the song's take has
 * them. One gain for the whole set brings the loudest sample of its mono sum to about -4.4 dBFS;
 * without width both channels are that sum. If a channel would clip then, the set is made narrower, or
 * in hardware mode, where a chord is in one speaker, quieter. So it is rendered twice, the first time to measure
 * (three times with tape or vinyl).
 * The two kinds of single notes have the sound of sc_song_melody_seat, muted or not. Where that is
 * -1 it is a lead seat that is switched off, and without one of those the engine's own lead. The
 * tonic, or the root of the chord, lies in the octave from SC_SHOTS_NOTE_LOW up. A note is held for two
 * beats and has the rest of its bar to die away. */
#define SC_SHOTS_NOTE_LOW  55 /* so the second octave is where the melody layer puts its notes */
#define SC_SHOTS_NOTES_MAX 16 /* most notes in one file of either kind */
typedef enum {
    SC_SHOTS_DRUMS = 0, /* 16 slices: the kit's 12 drums (kick, snare, cross stick, closed,
                           open and pedal hat, ride, crash, low, mid, high and floor tom), then
                           soft kick, hard snare, ghost snare, soft closed hat. The sound of
                           the song's drums seat, playing or not */
    SC_SHOTS_CHORDS,    /* the song's different chords, as the first enabled chords seat voices
                           them: a bank of held chords, then the same as short stabs. Banks
                           are 4 or 8 slices, spare slices are silent; with more than 8 chords
                           there are 16 slices, with more than 16 there are 32, all held */
    SC_SHOTS_LEAD_NOTES, /* 16 single notes of the lead, going up: the tonic of the key, and from the tonic
                           above it the seven notes of the mode over two octaves, both ends included */
    SC_SHOTS_CHORD_NOTES, /* eight single notes of the lead for each different chord: its stated tones from
                           low to high, then what the band may add to it from low to high, then the stated
                           tones again an octave up until there are eight. Where that is too few (a power
                           chord) the rest of the chord's scale joins what may be added. Never an avoid
                           note. Chords with the same eight notes come once. Meant for a file per chord
                           (`files`) */
    SC_SHOTS_EFFECTS,   /* 8 slices of 2 s: the short effect sounds of the engine (sc_fx_id) in the order
                           zap, chirp, tick, burst and the two that only this engine has; two are silent */
    SC_SHOTS_TIMED,     /* 4 slices of a bar: riser and fall, each exactly a bar long; two are silent */
    SC_SHOTS_PERC,      /* 8 slices of 2 s: the hand percussion of the same kit: clap, shaker, tambourine, cowbell,
                           clave, high and low open conga, conga slap */
    SC_SHOTS_COUNT
} sc_shots_kind;

typedef struct sc_shots_plan {
    uint32_t slices;        /* 0: nothing to print (no chords seat, no chords) */
    uint32_t hits;          /* slices that are not silent */
    uint64_t hit_frames;    /* drums and short effects: 2 s; all others: one bar at the song's tempo */
    uint64_t slice_frames;  /* the same, or longer by the tail if echo, room or ensemble are on: until
                               nothing is left of them, in whole beats but for those of 2 s */
    uint64_t frames;        /* slices * slice_frames */
    uint32_t files;         /* 1, or for chord notes how many files the slices are for, equally many
                               in each. They come one after the other, with one gain for all */
} sc_shots_plan;

/* Effect sounds are played by the seat of the lead notes, with its effects, on its engine. Those with a pitch
 * have the root of the key; the sparkle runs through the song's first chord, or the tonic triad without
 * one. In place of a kind these functions also take the id of an effect (SC_FX_ZAP ...): one slice
 * with it alone, as loud as a set. No slices if the engine does not have it. */
bool sc_shots_plan_make(const sc_song *song, uint8_t kind, uint32_t sample_rate,
                        sc_shots_plan *out);
uint64_t sc_shots_render(sc_engine *e, const sc_song *song, uint8_t kind, sc_print_sink sink,
                         void *user);
/* The same set with every sound by itself, for a file each: spare slices are left out, and each sound ends
 * where nothing of it is left to hear, 20 ms after its last sample above -80 dBFS (measured without tape and
 * vinyl, whose noise has no end), faded out over its last 10 ms. A riser or fall is never shorter than its
 * bar. The gain is that of the whole set, so a kit keeps its balance: up to that fade a sound is, sample for
 * sample, the beginning of its slice. begin comes before the first frame of each, with its number from 0 and
 * how many there are; false cancels. note: with SC_SHOTS_LEAD_NOTES this MIDI note alone in place of the 16,
 * as loud as a set; else 0. Returns the frames delivered. */
typedef bool (*sc_shot_begin)(void *user, uint32_t number, uint32_t of);
uint64_t sc_shots_render_apart(sc_engine *e, const sc_song *song, uint8_t kind, uint8_t note,
                               sc_shot_begin begin, sc_print_sink sink, void *user);
/* The word for one of these sounds in a file name: "kick", "snare-hard", "Am7", "Am7-stab", "Eb4" (C4 is 60),
 * "zap". Letters, digits and '-'; a chord too long for cap is cut short, its "-stab" is not. Returns its
 * length, 0 if there is no such sound. cap: 8 or more. */
int sc_shots_word(const sc_song *song, uint8_t kind, uint32_t number, uint8_t note, char *out, size_t cap);
/* The notes (MIDI) in one file of a print of single notes, in the order of its slices, and the chord
 * slot they belong to (-1 for lead notes). Returns how many, 0 for another kind or no such file. */
int sc_shots_notes(const sc_song *song, uint8_t kind, uint32_t file, uint8_t pitch[SC_SHOTS_NOTES_MAX],
                   int *slot);

/* File name for a print, without extension: style_tempo_key_bars[_Nsl][_seat][_takeK], for
 * example "soul_90_Cmin_4bar_16sl_bass_take3". Lower-case ASCII letters, digits and '-' in
 * the fields ('_' only separates them; flats are written 'b', as in "Dbmaj"), at most
 * SC_PRINT_NAME_LEN characters. If it would be longer, "4bar" and "take3" become "4b" and
 * "t3", then the style is cut short. The tempo is rounded to a whole number.
 * A chord goes before the take with its place in the progression: "soul_90_Cmin_8sl_02-Abmaj7". Sharp
 * roots are written as flats, as the key is, any other sharp as 's' and what a file name cannot have as
 * '-'. A very long one is cut short to leave three letters of the style. */
#define SC_PRINT_NAME_LEN 32
#define SC_PRINT_NAME_MAX (SC_PRINT_NAME_LEN + 1)
typedef struct sc_print_name {
    const char *style;      /* style id or any short word; NULL = "loop" */
    float       tempo_bpm;
    uint8_t     key_root, key_mode;
    uint32_t    bars;       /* 0 leaves the field out */
    uint32_t    slices;     /* 0 leaves the field out */
    const char *seat;       /* sc_print_seat_name() for a stem; "takes" for a session (slices =
                               takes), "drum", "chrd" or "lead" for one-shots; else NULL */
    int32_t     take;       /* -1 leaves the field out */
    const char *chord;      /* a chord symbol; NULL leaves the field out */
    uint32_t    place;      /* of the chord in the progression, from 1 */
    uint8_t     hand;       /* 1: chords were held by hand in it, "_hand" before the seat */
} sc_print_name;
int sc_print_name_make(char out[SC_PRINT_NAME_MAX], const sc_print_name *n);
/* Short name of a seat for file names: chrd, bass, arp, lead, sect or drum, with a number from
 * the second enabled seat of the same role on ("sect2"). */
void sc_print_seat_name(char out[8], const sc_song *song, int seat);

/* ---- Styles and progressions --------------------------------------------- */

/* How much the band plays. Songs and callers keep these numbers, so the bare level came last though
 * it is the lowest: sc_tier_at() has them in musical order. Bare is the breakdown before the band
 * comes back: kick on the anchors, one timekeeper on the pulse and one pickup at the end of the
 * loop, bass on the roots, each chord struck once and held; the arp and a second chords seat rest.
 * It is made by rule from the sparse tier of the feel, and takes move only the pickup. */
typedef enum { SC_TIER_SPARSE = 0, SC_TIER_GROOVE, SC_TIER_FULL, SC_TIER_BARE, SC_TIER_COUNT } sc_tier;
/* The tier at a place in the order bare, sparse, groove, full (0..3, clamped), and the place of a
 * tier. A step up or down is sc_tier_at(sc_tier_place(tier) + 1 or - 1). */
int         sc_tier_at(int place);
int         sc_tier_place(int tier);
const char *sc_tier_id(int tier); /* "sparse", ...; NULL out of range */

/* Sets up the band for a style: comp pattern, bass figure and drum groove on the first
 * chords, bass and drums seats, section on or off, swing (on 8ths), timing lean, voice
 * caps, `busy`, starting levels and the chords seat's Shape (short stabs decay, held
 * chords do not); this replaces what those seats had. A seat that was off comes back
 * unmuted; the drums stay out of prints.
 * Every seat's richness is set to the style's default: 0 for the power-chord styles (rock,
 * metal, djent, punk, surf) and the plain-triad ones (classical, bluegrass, norteno, ragtime,
 * folk, tango), 2 for jazz, manouche jazz, western swing, latin / bossa, funk /
 * R&B, soul, gospel and city pop, 1 for the rest (one table in band_players.c). A seat set
 * to SC_RICHNESS_FOLLOW keeps following the chords seat. To use another level, set
 * richness after this call.
 * Every seat's echo is set to what the style uses for its role, none in most styles and never
 * any for bass and drums (another table there). The same goes for every seat's ensemble
 * (sc_patch.ensemble), which the style sets for its section and for FM chords, and for tone, sweep
 * and room (sc_amounts.c); the song's own tone and space go back to 0. The seats take
 * their usual places (sc_song_set_stage) and the song the style's width; for another width, 0 =
 * mono, set sc_song.width after this call.
 * Otherwise seats of other roles (arp, lead), tempo, chords and mode are left alone.
 * `feel`: another way for the whole band to play the style, 0 .. sc_style_feel_count() - 1;
 * 0 = the one older songs play, which one it does not have falls back to; -1 = the one the style
 * starts with (sc_style_default_feel). It sets every seat's pattern, the
 * leans and the swing, on 8ths or 16ths, and may have effect amounts of its own in place of the
 * style's (band_looks.h; of the first styles only reggae's dub has). `tier`: an sc_tier, below them
 * sparse and above them full; the nearest one the style has is used.
 * `use_default_key` also moves the song to the style's usual key (and recompiles).
 * False (song untouched) for an unknown style. Control thread. */
bool sc_song_apply_style(sc_song *song, int style, int feel, int tier, bool use_default_key);

/* The plain drummer of the styles where a sampler usually brings the beat: one steady bar in the
 * style, the same in every bar, take and feel, with no fills, turns or lean. He lies well under a
 * beat made elsewhere and is easy to take out. A fill asked for (SC_CMD_FILL) is still played. Puts him
 * in place of the drummer the song has from its style, at that one's level and on his kit; the rest
 * of the band plays on as it was. Call it after sc_song_apply_style() and
 * sc_song_seat_player(). False (song untouched) where
 * neither the style nor the song's feel has one, or nobody drums. */
bool sc_song_plain_drummer(sc_song *song, int style);
bool sc_style_has_plain_drummer(int style, int feel); /* a feel can have one where its style has none */

/* Feels a style has, at least 1 (0 for an unknown style), their ids ("default", "ballad") and names
 * for a screen ("Slow 12/8", at most 12 characters); NULL out of range. The number of a feel never
 * changes. */
int         sc_style_feel_count(int style);
const char *sc_style_feel_id(int style, int feel);
const char *sc_style_feel_name(int style, int feel, bool next);
/* The lowest tempo a feel is meant for, a good one to start at and the highest, in BPM. Applying a
 * feel leaves the song's tempo alone. False out of range. */
bool sc_style_feel_tempo(int style, int feel, bool next, int bpm[3]);
/* True if sc_song.drums_next changes this feel. `next` above and below: with that switch on. */
bool sc_style_feel_has_next(int style, int feel);
/* Pattern of the second chords part at this density (sc_feel.pattern of the arp seat, which plays it),
 * 0 if the feel has none there. sc_song_apply_style() seats it. */
int  sc_style_second_part(int style, int feel, int tier);
/* The feel starts without its drummer: whoever sets up a band leaves him out until he is asked for.
 * sc_song_apply_style() seats him all the same. */
bool sc_style_feel_drummer_waits(int style, int feel);
/* The feel a style starts with. 0 in every style, except that a few start on another with `next`. */
int  sc_style_default_feel(int style, bool next);

/* Replaces the chords with a table progression, one bar per chord, sets its mode and
 * compiles the song. The key root stays. False for an unknown progression. */
bool sc_song_apply_progression(sc_song *song, int prog);

/* The progressions of a style: every style has a set written for it, apart from the general list
 * above, each with the key and tempo it was written in and the feels it suits. One is known by a
 * number that counts on from SC_STYLE_PROG_FIRST, so that it never meets a number of the general
 * list and one variable can hold either. Numbers are for this build only and move when a
 * progression is added: store the id, which always means the same one. The list keeps a style's
 * own together, the best first. Control thread, no allocation. */
#define SC_STYLE_PROG_FIRST 1024
#define SC_STYLE_PROG_FEELS 4   /* most feels one can list */
typedef struct sc_style_prog {
    const char *id;             /* "soul_...", at most 40 characters */
    const char *name;           /* for a screen, ASCII, at most 24 characters */
    int16_t     style;
    uint16_t    tempo_bpm;      /* suits the first feel it lists */
    uint8_t     key_root;       /* pitch class */
    uint8_t     key_mode;       /* sc_mode */
    uint8_t     bars;           /* 1..32, exactly the lengths of its chords */
    uint8_t     chord_count;    /* 1..32 */
    uint8_t     feel_count;
    uint8_t     feels[SC_STYLE_PROG_FEELS]; /* numbers of its style's feels, the best one first */
    bool        start;          /* the one its style opens with; exactly one per style */
} sc_style_prog;
int  sc_style_prog_count(int style);          /* 0 for an unknown style */
int  sc_style_prog_at(int style, int index);  /* its number, -1 out of range */
int  sc_style_prog_find(const char *id);      /* the same for an id, -1 = there is none */
bool sc_style_prog_info(int prog, sc_style_prog *out); /* false (nothing written) for an unknown number */
/* The one to open with in a feel: the start one if it lists that feel, else the first that does, else
 * the start one all the same. -1 for an unknown style. */
int  sc_style_prog_opening(int style, int feel);
/* The tempo to play one at in a feel of its style: its own where the feel allows it, else the
 * feel's middle one. `next` as in sc_style_feel_tempo(). 0 for an unknown number. */
int  sc_style_prog_tempo(int prog, int feel, bool next);
/* Replaces the chords, with their lengths and pushes, sets the mode and compiles the song;
 * `key_and_tempo` moves it to the progression's key and its own tempo as well. The band is not
 * touched. False (song untouched) for an unknown number. */
bool sc_song_apply_style_prog(sc_song *song, int prog, bool key_and_tempo);

/* Puts every seat where its role usually stands (pan and spread, one table in sc_stereo.c). The
 * width stays, so a mono song stays mono. Nothing to recompile. Control thread. */
void sc_song_set_stage(sc_song *song);
/* sc_song.hardware does something for seats on this engine. False for one that copies no old chip, and
 * for an unknown one: a band on such an engine only has no use for the switch. */
bool sc_engine_has_hardware(uint8_t engine);

/* TONE and SPACE as one number each, for a control: 0 = none, 100 = all. The home is where the
 * seats' own settings stand on that scale, 0 for a song without any; setting that amount gives
 * them back exactly. Below it everything is scaled down together, above it every seat moves towards
 * the most its role takes. SPACE is echo and room together. Nothing to recompile. Control thread. */
uint8_t sc_song_tone_home(const sc_song *song);
uint8_t sc_song_space_home(const sc_song *song);
void    sc_song_set_tone(sc_song *song, uint8_t amount);
void    sc_song_set_space(sc_song *song, uint8_t amount);
/* The same for PUMP. The lead stays out of it unless its seat says otherwise. */
uint8_t sc_song_pump_home(const sc_song *song);
void    sc_song_set_pump(sc_song *song, uint8_t amount);

/* Puts one player on a seat the way a style would play it: a role, its pattern, level, feel
 * and voice cap at a density tier, in the song's feel (sc_song.feel). The seat comes back enabled and unmuted and keeps its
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
/* The same for one of its feels, `next` as in sc_style_feel_name(); feel 0 without it is the one above.
 * False for a feel the style does not have as well. */
bool sc_style_feel_rhythm(int style, int feel, bool next, int tier, sc_rhythm *out);

int         sc_style_count(void);
const char *sc_style_id(int style);     /* NULL out of range */
const char *sc_style_label(int style);  /* display text, UTF-8 */
/* The name of a pattern (sc_feel.pattern) a role plays from the band tables: comp patterns for
 * chords, figures for bass, grooves for drums. NULL for 0, out of range and roles without a table.
 * Patterns may be numbered anew when the tables grow, their names stay: store the name. */
const char *sc_pattern_id(uint8_t role, uint8_t pattern);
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
