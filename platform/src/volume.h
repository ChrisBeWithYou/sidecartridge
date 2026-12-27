/* The volume of the sound output: what the sound server's answer says, when the readout shows and what it
 * says. The buttons for it belong to the firmware, so all the app can do is notice. No drawing, no SDL,
 * unit tested; route_watch.h asks the sound server. */
#ifndef SC_VOLUME_H
#define SC_VOLUME_H

#include <stddef.h>

typedef struct volume_level {
    int known;      /* 0: the sound server did not say */
    int low, high;  /* percent, of the quietest and the loudest channel; can be over 100 */
    int muted;
} volume_level;

/* ---- The sound server's words ------------------------------------------------------ */

/* Reads the answer to route_look(): a line with the output's name, the volume of every channel, whether
 * it is muted. Asked for in plain English, but numbers with a decimal comma and a space before the
 * percent sign are read as well. Returns out->known. */
int volume_read(const char *answer, volume_level *out);
/* 1 when a line of its running report is about an output or about which one is the default. Everything
 * else is left alone, above all the programs that come and go: each question asked is one of them. */
int volume_news(const char *line);

/* ---- The readout -------------------------------------------------------------------- */

#define VOLUME_SHOW_MS 1500.0 /* after the last change */

typedef struct volume_readout {
    volume_level now;    /* known 0: the sound server is silent at the moment */
    volume_level last;   /* the last one that was known */
    int          output; /* the output it was of, a number that changes with the output */
    double       t_change;
} volume_readout;

void volume_init(volume_readout *r);
/* The sound server has answered. The first answer is how things were and shows nothing; from then on
 * another volume does, and so does another output. Returns 1 when it does. */
int  volume_heard(volume_readout *r, const volume_level *v, int output, double now_ms);
int  volume_shows(const volume_readout *r, double now_ms);

/* The output is as loud as it goes, on every channel. */
int  volume_full(const volume_level *v);
/* A word and the number without its percent sign; muted, there is a word and no number. */
void volume_words(const volume_level *v, char word[16], char value[16]);
/* How much of a bar of n pixels is filled: all of it only at 100% and up, none only at 0 or muted. */
int  volume_bar(const volume_level *v, int n);

/* Where it stands: a narrow meter at the left edge, in the same place on every screen but the Chords screen
 * (chords_volume_y). On the Stage that is under the tempo, the form and FROM THE NEXT BAR and over the melody
 * strip, left of the flower; the start screen's cartridge begins to the right of it, and the frame round a live
 * print runs past its left side. */
#define VOLUME_WORD_MOST 7 /* letters, one below the other */

typedef struct volume_meter {
    int x, y, w, h;                     /* the ground, 3 x 5.5 cells */
    int bar_x, bar_y, bar_w, bar_h;     /* fills from the bottom */
    int number_cx, number_cy;           /* the middle of the number */
    int word_cx, word_y, word_h, pitch; /* the column of letters, a letter every pitch */
    int number_face, sign_face, word_face; /* font_id */
} volume_meter;

/* cell and the grid's corner as the layout has them. */
void volume_meter_place(volume_meter *m, int cell, int origin_x, int origin_y);
/* The same meter with its top at y. */
void volume_meter_to(volume_meter *m, int y);

/* What the Print page says beside LIVE. NULL when the volume is not known. */
const char *volume_print_note(const volume_level *v, char *out, size_t cap);

/* A line of a --script: "volume 62", "volume 40 62" (two channels), "volume muted" or "volume unmuted" (the
 * level stays), "volume output 40" (another output). Changes *v and *output; 0 when it is none of these. */
int volume_script(const char *line, volume_level *v, int *output);

#endif /* SC_VOLUME_H */
