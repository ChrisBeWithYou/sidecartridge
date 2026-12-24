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
#define SC_MAX_PARTS    4
#define SC_MAX_VOICES   32
#define SC_MAX_CHORDS   16
#define SC_MAX_CHORD_NOTES 6
#define SC_MACROS       4     /* Tone, Shape, Motion, Space */
#define SC_LOOKAHEAD_MS 80    /* scheduler sees at least this far ahead */

typedef enum { SC_PART_CHORDS = 0, SC_PART_BASS, SC_PART_ARP, SC_PART_LEAD } sc_part_id;
typedef enum { SC_ENGINE_CHIP = 0, SC_ENGINE_COUNT } sc_engine_id;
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
    uint8_t  part;          /* sc_part_id */
    uint8_t  voice_index;   /* position inside its chord, low to high */
    uint8_t  voice_count;
    uint8_t  accent;        /* 0 weak, 1 medium, 2 strong */
    uint8_t  flags;
} sc_note;

/* ---- Harmony bus ------------------------------------------------------- */

typedef enum { SC_Q_MAJOR = 0, SC_Q_MINOR, SC_Q_SUS4, SC_Q_DIM } sc_quality;
typedef enum { SC_EXT_NONE = 0, SC_EXT_7, SC_EXT_ADD9 } sc_extension;
typedef enum { SC_PUSH_NONE = 0, SC_PUSH_16TH, SC_PUSH_8TH } sc_push;

typedef struct sc_chord {
    uint8_t root;          /* pitch class 0..11 */
    uint8_t quality;       /* sc_quality */
    uint8_t extension;     /* sc_extension */
    uint8_t push;          /* sc_push: the whole bus arrives early */
    int8_t  top_tone;      /* pinned top note as a chord-tone index, -1 = free */
    int8_t  top_octave;
    uint16_t length_16ths; /* usually 16 = one bar of 4/4 */
} sc_chord;

/* ---- Feel, patch, song ------------------------------------------------- */

/* A feel: how a part is played. Milestone 1 implements only the grid-tight feel,
 * but the fields are final so later feels need no format change. */
typedef struct sc_feel {
    uint8_t  pattern;        /* rhythm pattern index */
    int8_t   timing_ms;      /* constant push (negative) or drag */
    uint8_t  loose_ms;       /* bounded per-note variation */
    uint8_t  strum_ms;       /* total spread across a chord */
    uint8_t  strum_dir;      /* 0 up, 1 down, 2 alternate */
    uint8_t  accent_shape;
    uint8_t  accent_depth;   /* 0..100 */
    uint8_t  balance;        /* top-voice emphasis, 0..100 */
    uint8_t  length_pct;     /* 10..120 */
    uint8_t  voicing;        /* voicing template index */
    uint8_t  busy;           /* 0 sparse .. 100 busy */
    uint8_t  anticipate;     /* 0 or 1 */
} sc_feel;

typedef struct sc_patch {
    uint8_t engine;          /* sc_engine_id */
    uint8_t character;       /* sc_character_id */
    uint8_t default_feel;
    uint8_t reserved;
    float   macros[SC_MACROS]; /* each 0..1 */
} sc_patch;

typedef struct sc_part {
    sc_patch patch;
    sc_feel  feel;
    float    level;          /* linear gain */
    uint8_t  muted;
} sc_part;

/* An immutable snapshot. The control thread builds a new one and posts it;
 * the audio thread only ever reads. */
typedef struct sc_song {
    float    tempo_bpm;
    uint8_t  swing_pct;      /* 50..75, same scale as hardware samplers */
    uint8_t  swing_grid;     /* 16 or 8 */
    uint8_t  key_root;       /* pitch class */
    uint8_t  chord_count;
    uint64_t seed;           /* fixes every random choice in a take */
    sc_chord chords[SC_MAX_CHORDS];
    sc_part  parts[SC_MAX_PARTS];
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
        struct { uint8_t part, pitch; uint16_t velocity; } live;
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

/* Chord tones of `c` as pitch classes relative to its root. Returns the count. */
int sc_chord_tones(const sc_chord *c, uint8_t out[SC_MAX_CHORD_NOTES]);

const char *sc_version(void);

#ifdef __cplusplus
}
#endif
#endif /* SC_SC_H */
