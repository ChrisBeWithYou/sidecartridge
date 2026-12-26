/* How the band was put together by hand, and the song that comes of it. The app keeps one of these
 * beside the chords (chord_edit.h): every change of either builds the whole song anew, so nothing
 * depends on the order the changes came in. A song file holds both (song_file.h), and here is what
 * goes where. No SDL, unit tested. */
#ifndef SC_BAND_STATE_H
#define SC_BAND_STATE_H

#include "chord_edit.h"
#include "picker.h"
#include "song_file.h"
#include "sc/sc.h"

#define LIVE_PART  SC_SEAT_LEAD
#define LIVE_LEVEL 0.30f
#define LIVE_TONE  0.50f /* square wave, against the narrower pulse of the chords */

enum { CHAIR_AS_STYLE = -1, CHAIR_NOBODY = -2 };

typedef struct band_state {
    int        style;                    /* -1 = the plain demo */
    int        tier, rich, drums, take;  /* rich -1: as the style has it */
    int        feel;                     /* which of the style's feels */
    int        drums_next;               /* the newer parts, where a feel has some */
    int        tape, vinyl;              /* 0..100; no button sets them yet, a file may */
    int        hardware;                 /* the old chips as they were heard (sc_song.hardware). Off from
                                            band_init(): who begins a new song switches it on, and a
                                            file without it means off */
    int        engine;                   /* sc_engine_id for every seat */
    int8_t     chair_role[SC_MAX_SEATS]; /* a role, or one of the two above */
    sound_pick sounds[SC_MAX_SEATS];     /* by chair, each for one style (picker.h) */
    uint8_t    fx_pick[FX_COUNT];        /* a step, or FX_FOLLOW: as the style (picker.h) */
    int        frozen;                   /* the melody keeps the key's scale over every chord (melody.h) */
    float      tone;                     /* Tone of the chords seat, below 0 = the demo's */
} band_state;

/* The band a new song starts with. */
void band_init(band_state *b, int engine);
/* Another style: its own players in its usual feel. */
void band_restyle(band_state *b, int style);
/* Builds the song from the band and the chords, compiled. Only the tempo is kept of what was there.
 * lineup: for testing, players to fill the band up to, 0 = as it is. */
void band_build(const band_state *b, const chord_edit *chords, int lineup, sc_song *song);

/* The player of the melody when no lead sits on the Stage. It has the style's lead sound, or the one
 * picked for the lead's chair, and sends nothing to the echo and the room. */
void band_lead_make(const band_state *b, sc_seat *seat);
/* The song for a one-shot print of the lead's notes, or of the effects on his chip, when none is seated:
 * that player on the free seat `lead`, with the echo and room the style gives an empty lead's chair, as
 * sc_render has it from the song's file. With no seat free the song is only copied. The effects
 * take the echo and room of the seat `lead` alone. */
void band_lead_print(const band_state *b, const sc_song *song, int lead, bool effects, sc_song *out);

/* A song as it goes into a file, and back. muted: the players muted live, a bit per seat. */
void band_to_doc(const band_state *b, const chord_edit *chords, const sc_song *song, uint32_t muted,
                 const char *name, song_doc *d);
/* The song comes back as it was saved, not built anew: a change made by hand in the file is heard.
 * One with nobody on any seat, only chords, was written by hand: the ready band sits down to it. */
void band_from_doc(const song_doc *d, band_state *b, chord_edit *chords, sc_song *song, uint32_t *muted);

#endif /* SC_BAND_STATE_H */
