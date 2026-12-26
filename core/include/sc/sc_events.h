/* sidecartridge core: events from the audio thread to the interface.
 *
 * A single-producer single-consumer ring. The engine pushes from sc_engine_render
 * (the audio thread) and the interface pops from its own thread. Both sides are
 * wait-free; the ring never allocates or blocks. When the ring is full the newest
 * event is dropped and counted, so the audio thread never waits for the picture.
 *
 * Every event carries the engine frame at which it sounds, on the same clock as
 * sc_stats.frames_rendered, so the interface can delay it to match what is heard.
 */
#ifndef SC_EVENTS_H
#define SC_EVENTS_H

#include "sc/sc.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SC_UI_NOTE_ON = 1, /* seat, pitch, velocity */
    SC_UI_NOTE_OFF,    /* seat, pitch */
    SC_UI_BEAT,        /* bar, beat; beat 0 is the bar line */
    SC_UI_TRANSPORT,   /* pitch = 1 play, 0 stop */
    SC_UI_SONG,        /* a posted song becomes audible: serial = the new
                          sc_stats.song_serial. Comes before the song's own notes, so the
                          interface can change its picture on the bar line that is heard */
    SC_UI_MUTE,        /* seat, pitch = 1 muted, 0 back in: a performance mute takes effect. Not
                          sent for a command that changes nothing */
    SC_UI_CHORD = 8,   /* pitch = 1: a held chord is heard from here on (sc_stats.chord_now), 0: the
                          loop's own chords are again */
    SC_UI_FILL = 7     /* seat, pitch = 1 at the first hit, 0 when it lands or is cut off. With
                          SC_UI_FLAG_REFUSED: nobody there to play it, nothing changes */
} sc_ui_event_type;

enum {
    SC_UI_FLAG_LIVE = 1,   /* note came from SC_CMD_NOTE_ON, not the sequencer */
    SC_UI_FLAG_REFUSED = 2 /* SC_UI_FILL */
};

typedef struct sc_ui_event {
    int64_t  frame;    /* engine frame at which the event sounds */
    uint16_t velocity; /* 0..65535 */
    uint16_t bar;      /* SC_UI_BEAT: bar within the loop */
    uint8_t  type;     /* sc_ui_event_type */
    uint8_t  seat;     /* index into sc_song.seats */
    uint8_t  pitch;    /* MIDI note number */
    uint8_t  beat;     /* SC_UI_BEAT: beat within the bar */
    uint8_t  flags;
    uint8_t  reserved[3];
    uint32_t serial;   /* SC_UI_SONG */
} sc_ui_event;

#define SC_UI_RING_CAP 512u /* power of two */

typedef struct sc_ui_ring sc_ui_ring;

/* Bytes the caller must provide for one ring (includes alignment slack). */
size_t      sc_ui_ring_size(void);
/* Builds a ring inside caller-owned memory. Returns NULL if mem is too small. */
sc_ui_ring *sc_ui_ring_init(void *mem, size_t size);
/* Producer side. Returns false and counts a drop when the ring is full. */
bool        sc_ui_ring_push(sc_ui_ring *r, const sc_ui_event *ev);
/* Consumer side. Returns false when the ring is empty. */
bool        sc_ui_ring_pop(sc_ui_ring *r, sc_ui_event *ev);
/* Events dropped so far because the ring was full. Safe from either side. */
uint32_t    sc_ui_ring_dropped(sc_ui_ring *r);

/* Attaches a ring to the engine (NULL detaches). Call only while the audio thread
 * is not rendering, for example before the audio device is unpaused. */
void        sc_engine_set_ui_ring(sc_engine *e, sc_ui_ring *r);

#ifdef __cplusplus
}
#endif
#endif /* SC_EVENTS_H */
