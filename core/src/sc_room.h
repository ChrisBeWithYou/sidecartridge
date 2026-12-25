/* sidecartridge core: the room the band plays in. See sc_room.c. */
#ifndef SC_ROOM_H
#define SC_ROOM_H

#include "sc/sc.h"
#include "sc_echo.h"
#include "sc_stereo.h"

#define SC_ROOM_BLOCK    256   /* most frames per call; equals SC_CHUNK */
#define SC_ROOM_STAGES   3     /* of the scatter in front */
#define SC_ROOM_WAYS     4     /* lines per stage */
#define SC_ROOM_SEGMENTS 3     /* of the decay, each darker than the one before */
#define SC_ROOM_TAPS     5     /* per segment, for the middle and as many for the side */

typedef struct sc_room_line { int32_t at, delay; } sc_room_line; /* place in the ring; frames */

typedef struct sc_room_tap { int32_t back; float gain; } sc_room_tap;

typedef struct sc_room_lp { int32_t half; float tap[SC_ECHO_MAX_HALF + 1]; } sc_room_lp;

/* One room, set to a voicing. Every line lives in one ring and every sample is written once. */
typedef struct sc_room_bank {
    float       *ring_mem;
    int32_t      size;         /* frames of the ring in use; 0 = not set up */
    int32_t      pos;
    int32_t      age;          /* frames written since it was emptied, stops at size: older ones read
                                  as zero, so emptying it costs nothing */
    int32_t      span;         /* a frame that went in is gone after this many */
    int32_t      carry, ring;  /* frames until it holds only zeros; nothing that can be heard */
    int32_t      fade_len, fade_left;
    uint8_t      engine;
    uint8_t      stages;       /* 0: no scatter and no decay, the taps read what went in */
    uint8_t      taps;         /* per segment */
    sc_room_line in, scatter[SC_ROOM_STAGES][SC_ROOM_WAYS], late[SC_ROOM_SEGMENTS];
    sc_room_tap  mid[SC_ROOM_SEGMENTS][SC_ROOM_TAPS], side[SC_ROOM_SEGMENTS][SC_ROOM_TAPS];
    sc_room_lp   front, dark;
    sc_side_bus  low;          /* no lows in the room */
} sc_room_bank;

typedef struct sc_room {
    sc_room_bank bank[2];      /* as in the echo: the band's, and the one ringing out after a change
                                  or carrying the stem of a print */
    sc_room_bank kit;          /* the drums' own, shorter */
    uint8_t      cur;
    float        duck_env, duck; /* of the drums' return, by the drums */
    float        duck_fall, duck_step;
    float        in[2][SC_ROOM_BLOCK]; /* sent by the band: the mix, the stem */
    float        kit_in[SC_ROOM_BLOCK];
    float        wet[2][SC_ROOM_BLOCK], side[2][SC_ROOM_BLOCK]; /* the return */
    float        way[SC_ROOM_WAYS][SC_ROOM_BLOCK];
    float        window[SC_ROOM_BLOCK + 2 * SC_ECHO_MAX_HALF];
} sc_room;

/* Floats of memory for all three at this sample rate. */
size_t  sc__room_floats(uint32_t sample_rate);
void    sc__room_init(sc_room *r, float *mem, uint32_t sample_rate);
void    sc__room_clear(sc_room *r); /* constant time */

/* Frames after which the room of this song has forgotten a note; 0 when none of `seats` sends. */
int64_t sc__room_span(const sc_song *song, uint8_t seats, uint32_t sample_rate);
/* The same for the drums' own, shorter room, when the drums seat alone is heard. */
int64_t sc__room_kit_span(const sc_song *song, uint32_t sample_rate);
/* How much of each drum goes to the room, 0..1 (sc_band_drum_voice). */
float   sc__drum_room(uint8_t drum);

/* For every span: sync, (the mix fills in[] and kit_in[]), process. `stem`: the second bank runs
 * beside the first. */
void    sc__room_sync(sc_room *r, const sc_song *song, uint32_t sample_rate, bool stem);
typedef struct sc_room_job {
    uint32_t     len;
    bool         fed;       /* in[0] holds something; so does in[1] in a stem */
    bool         stem;
    bool         kit_stem;  /* the drums are in the stem */
    bool         wide;
    const float *kit;       /* the drums as they sound before their level: what ducks their room.
                               NULL: they send nothing */
} sc_room_job;
/* Fills wet[], and side[] if wide; false if there is nothing to add. */
bool    sc__room_process(sc_room *r, const sc_room_job *job);
/* Frames until a span has to end for the room's sake, INT64_MAX = none. */
int64_t sc__room_next(const sc_room *r);
bool    sc__room_ringing(const sc_room *r);

#endif /* SC_ROOM_H */
