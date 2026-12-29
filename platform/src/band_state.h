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
/* The plain one is for a beat made elsewhere (sc_song_plain_drummer). In a style that has none he is
 * the full one, and the wish is kept for the next style. */
typedef enum { DRUMMER_OUT, DRUMMER_FULL, DRUMMER_PLAIN } drummer_state;

typedef struct band_state {
    int        style;                    /* -1 = the plain demo */
    int        tier, rich, drums, take;  /* rich -1: as the style has it; drums: a drummer_state */
    int        feel;                     /* which of the style's feels */
    int        drums_next;               /* the newer parts, where a feel has some */
    int        own_fills;                /* the fills of the style's own (sc_song.own_fills). On from band_init();
                                            a file from before there were any means off */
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
    int        drums_after;              /* the drummer before a feel that starts without him, for the next
                                            feel that has one; 0 = he was not sent out by a feel */
} band_state;

/* The band a new song starts with. */
void band_init(band_state *b, int engine);
/* Another style: its own players in its usual feel. */
void band_restyle(band_state *b, int style);
/* Another feel of the style. One whose drummer waits (sc_style_feel_drummer_waits) sends him out, and the
 * next one that does not brings him back, unless the player stepped the drummer in between. */
void band_set_feel(band_state *b, int feel);
/* The style's next feel, round. 0 = it has no other. */
int  band_next_feel(band_state *b);
/* Chords were just picked: one of the style's own progressions brings the feel it was written for, the first
 * it lists. The player's own chords, the general ones and those of another style leave the feel alone. */
void band_chords_feel(band_state *b, chord_edit *chords);
/* Before an undo or a redo of the chords: the feel that goes with it. */
void band_undo_feel(band_state *b, const chord_edit *chords, int redo);
/* The next drummer: full, plain where the style has one, out. The plain wish of a style without one
 * counts as full. */
void band_next_drummer(band_state *b);
/* Who is heard: the plain drummer stays wished for in a style that has none, where the full one plays. */
drummer_state band_drummer(const band_state *b);
/* Builds the song from the band and the chords, compiled. Only the tempo is kept of what was there.
 * lineup: for testing, players to fill the band up to, 0 = as it is. */
void band_build(const band_state *b, const chord_edit *chords, int lineup, sc_song *song);

/* The player of the melody when no lead sits on the Stage; prints of his notes and of the effects on his chip
 * are made with him too. He has the style's lead sound, or the one picked for the lead's chair, and the
 * echo and room that the first empty lead's chair in the song has, so he sounds like a lead who is seated
 * and like what sc_render makes of the song's file. seat may be one of the song's. */
void band_lead_make(const band_state *b, const sc_song *song, sc_seat *seat);

/* A song as it goes into a file, and back. muted: the players muted live, a bit per seat. */
void band_to_doc(const band_state *b, const chord_edit *chords, const sc_song *song, uint32_t muted,
                 const char *name, song_doc *d);
/* The song comes back as it was saved, not built anew: a change made by hand in the file is heard. A drummer
 * who is out in a feel that starts without him comes in with the next feel that has him.
 * One with nobody on any seat, only chords, was written by hand: the ready band sits down to it. */
void band_from_doc(const song_doc *d, band_state *b, chord_edit *chords, sc_song *song, uint32_t *muted);

#endif /* SC_BAND_STATE_H */
