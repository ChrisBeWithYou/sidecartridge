/* Drawing the Print page and a live print under way. The state is in print_page.h. */
#ifndef SC_PRINT_VIEW_H
#define SC_PRINT_VIEW_H

#include "gfx.h"
#include "print_page.h"
#include "volume.h"

/* What the application is doing about prints; the interface only shows it. */
typedef struct print_status {
    int           live;       /* a live print has the output, or has just ended */
    int           count_in;   /* it began with clicks */
    sc_print_plan plan;       /* of that print */
    uint64_t      downbeat, end; /* 0 until the engine has begun */

    int           saving;     /* a file print is being rendered */
    double        saved;      /* 0..1 of it */
    int           result;     /* 1: the last file print is over, with save_result `how` */
    int           how;
    const char   *name;       /* its file, or the first of them */
    int           files;      /* how many */
    int           folders;    /* the name is a folder's, and there are so many; 0: none */
    int           hearing;    /* 1: the effect hits are being played, or made for it */
    int           sound, sounds; /* the one that is heard, from 1, of so many; 0: none yet */
    const char   *word;       /* its name */
    int           line;       /* and beside it one with the played line alone */
} print_status;

typedef struct print_view {
    int    w, h;
    double now;
    int    motion;            /* motion_level */
    int    playing;
    double step, beat_ms;     /* where in the bar, for what moves with the beat */
    const sc_song *song;
    const char *style;        /* ASCII label, may be empty */
    const char *chords;     /* what the progression is called */
    const print_summary *sum;
    const print_status  *st;
    const volume_level *volume; /* of the sound output */
    int    device_rate;
    int    strip;             /* the melody strip lies over the lower lines of a live print */
} print_view;

int  print_page_visible(const print_page *p, const print_view *v);
void print_page_draw(gfx *g, const print_page *p, const print_view *v);

/* Where the volume shows when it changes: over the second row, clear of the count-in and of what you get. */
#define PRINT_VOLUME_Y 54

/* The whole screen while a live print runs, over the Stage. Its last line, which says what the
 * buttons do, stands this far under the middle. */
#define PRINT_LIVE_FOOT 180
#define PRINT_LIVE_EDGE 10 /* the frame round it */
void print_live_draw(gfx *g, const print_view *v, const live_print *l);

#endif /* SC_PRINT_VIEW_H */
