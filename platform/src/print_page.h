/* The Print page's state and arithmetic: what is chosen, what will come out, and where a live
 * print is. No drawing, no SDL, unit tested.
 *
 * A print contains what is heard: players muted live are left out of it, though they still
 * play unheard, so the others keep the notes they have beside them. */
#ifndef SC_PRINT_PAGE_H
#define SC_PRINT_PAGE_H

#include "print_file.h"
#include "sc/sc.h"

typedef enum {
    PROW_WHAT = 0, PROW_AMOUNT, PROW_DRUMS, PROW_COUNT_IN, PROW_TO, PROW_COUNT
} print_row;

typedef enum {
    WHAT_LOOP = 0, WHAT_CHOPS, WHAT_SESSION, WHAT_DRUM_SHOTS, WHAT_PERC_SHOTS, WHAT_CHORD_SHOTS, WHAT_EFFECTS,
    WHAT_LEAD_NOTES, WHAT_CHORD_NOTES, WHAT_COUNT
} print_what;

#define PRINT_FILE_RATE 44100u /* what samplers run at */
#define PRINT_FILE_BITS 24u
#define PRINT_PREROLL_BARS 2   /* live: time to arm the sampler */

typedef struct print_page {
    int    open;
    double t_open;
    int    row;              /* print_row highlighted, never one that does not apply */
    double t_row;
    int    nudge;            /* the last Left (-1) or Right (1), for its arrow */
    double t_nudge;

    int    what;             /* print_what */
    int    loops, slices, takes; /* places in their lists */
    int    drums, count_in, to_file;
    unsigned apart;          /* one-shots saved as a file per sound, a bit per print_what */
} print_page;

void print_page_init(print_page *p);
void print_page_toggle(print_page *p, double now_ms);
/* The next row that can be changed, round at the ends. */
void print_page_move(print_page *p, int dir, double now_ms);
void print_page_change(print_page *p, int dir, double now_ms);
/* Whether a row can be changed for what is being printed. */
int  print_row_applies(const print_page *p, int row);
/* Sessions and one-shots are always files. */
int  print_page_to_file(const print_page *p);
/* Single sounds: drum hits, percussion, chord hits, effect hits, lead notes, chord notes. */
int  print_page_shots(const print_page *p);
/* Whether every one of them gets a file of its own. */
int  print_page_apart(const print_page *p);
/* Nobody in the band plays the effects, so this page can play them (audition.h). */
int  print_page_effects(const print_page *p);
/* Single notes in the sound of the melody. The song to show and to print then needs whoever plays that,
 * also when nobody sits in the lead's chair. */
int  print_page_notes(const print_page *p);

const char *print_row_name(const print_page *p, int row);
/* The row's value in a word or two, and a few words about it. */
void print_row_value(const print_page *p, int row, char *out, size_t cap);
const char *print_row_note(const print_page *p, int row);

/* ---- What will come out ------------------------------------------------------------- */

typedef enum { IN_PRINT = 0, OUT_MUTED, OUT_DRUMS, OUT_LEAD, OUT_NOT_USED, OUT_EMPTY } print_seat;

/* The song to print: `edit` with the players muted live marked as left out. */
void print_page_song(const sc_song *edit, uint32_t muted, sc_song *out);
/* The job for it. style: id, or NULL. */
void print_page_job(const print_page *p, const sc_song *song, uint32_t muted, const char *style,
                    print_job *out);

typedef struct print_summary {
    int      ok;             /* 0: nothing would come out; `why` says it */
    const char *why;
    float    tempo;          /* the song's */
    float    fitted;         /* the one printed at */
    int      moved;          /* the two differ, if only in the fourth decimal: shown, not hidden */
    double   bars;           /* of one loop */
    int      loops;          /* loops, takes, or slices of a one-shot print, in each of its files */
    int      more_loops;     /* the slices of the second file where they are not as many, else 0 */
    int      files;          /* 1, one per different chord for chord notes, two for effects, or one per sound */
    int      folders;        /* 0, or how many they go into */
    double   seconds;        /* from the downbeat to the end, all files together; 0: not known before */
    uint8_t  seat[SC_MAX_SEATS]; /* print_seat */
    char     name[PRINT_FOLDER_MAX]; /* a file's, the first one's, without extension; or the first folder's */
} print_summary;

/* rate: of the audio device; files are PRINT_FILE_RATE. */
void print_page_summary(const print_page *p, const sc_song *edit, uint32_t muted,
                        const char *style, uint32_t rate, print_summary *out);

/* ---- A live print under way ------------------------------------------------------------ */

typedef enum {
    LIVE_WAIT = 0,           /* asked for, not begun */
    LIVE_CLICKS,             /* the count-in: an armed sampler would start on it */
    LIVE_ARM,                /* silence: arm the sampler */
    LIVE_PLAYING,
    LIVE_DONE
} live_phase;

typedef struct live_print {
    int      phase;          /* live_phase */
    int      beats_to_go;    /* until the downbeat */
    int      bar, bars;      /* from 1, within the loop */
    int      loop, loops;    /* from 1 */
    double   done;           /* 0..1 of the part that is recorded */
    double   seconds_left;
    double   since_downbeat; /* ms, negative before it */
} live_print;

/* Where a print is at `heard`, the frame being heard now. downbeat and end are those of
 * sc_stats; downbeat 0 = not known yet. */
void print_live_at(const sc_print_plan *plan, int count_in, uint64_t downbeat, uint64_t end,
                   double heard, live_print *out);
/* A live print is being stopped: its whole bars so far, in 16ths; 0 = not one, or it is not in its
 * loops. Asks the engine where it is now, because `st` is from the last frame drawn and a bar may have
 * ended since; `st` is brought up to date. */
uint32_t print_live_cut(sc_engine *e, const sc_print_plan *plan, sc_stats *st);

/* What South on the Print page comes to. `saving`: a worker is writing files; `take`: they are those of
 * a live print somebody played in; `waiting`: such a print was stopped and is about to be saved. What was
 * played cannot be played again, so nothing calls that off and no other print begins meanwhile: the press
 * is dropped, not kept for later. */
typedef enum { PRINT_PRESS_NOTHING = 0, PRINT_PRESS_START, PRINT_PRESS_STOP } print_press;
print_press print_page_press(int saving, int take, int waiting);

/* ---- Files ------------------------------------------------------------------------------ */

typedef enum {
    SAVE_OK = 0, SAVE_STOPPED, SAVE_NO_FOLDER, SAVE_CANNOT_CREATE, SAVE_CANNOT_WRITE,
    SAVE_NO_MEMORY, SAVE_EMPTY
} save_result;

const char *save_text(save_result r);

#define PRINT_PATH_MAX 640
typedef struct save_job {
    print_job job;
    sc_song   song;          /* its own copy */
    char      style[48];     /* what job.style points at */
    /* A live print somebody played in (save_job_live): the print as it was heard, with the chords
     * that were held, and if there was a melody that line alone. */
    int       live;
    uint32_t  rate;          /* the audio device's */
    int       played_n;
    sc_played played[SC_PLAYED_MAX];
    print_hand hand;         /* the held chords as they came out */
    char      dir[PRINT_PATH_MAX - 64];
    /* Told now and then how far it is, 0..1. Return 0 to stop. May be NULL. */
    int     (*progress)(void *user, double done);
    void     *user;

    /* result */
    save_result result;
    int       no_note;       /* the file is there, but its line could not be written */
    char      name[PRINT_FOLDER_MAX + 1]; /* with counter and extension; of several files the first; or
                                               the first folder with "/" */
    int       files;         /* how many there are, the played line's not counted */
    int       folders;       /* they are in so many; 0: in dir itself */
    char      line[SC_PRINT_NAME_MAX + 16]; /* the file of the played line, "" if there is none */
} save_job;

void save_job_set(save_job *s, const print_page *p, const sc_song *edit, uint32_t muted,
                  const char *style, const char *dir);
/* Sets up the files of a live print that is over. `job` and `song` are what the engine had, `n` what
 * sc_engine_played() said with `s->played` filled by it. One that was stopped has job->cut_16ths, and
 * what was played after that is left away. Returns 0 if there is nothing to save. */
int save_job_live(save_job *s, const print_job *job, const sc_song *song, uint32_t rate, int n,
                  const char *style, const char *dir);
/* Renders and writes the file; takes as long as it takes, so call it from a worker. Makes the
 * folder, never replaces a file (a counter is added: name-2.wav), and leaves no half-written
 * file behind. A print of several files has the same counter on all, and either all of them are there
 * in the end or none. One-shots with a file each go into a new folder of their own, which leaves with them if
 * the print fails or is stopped. A file (or folder) that is complete gets its line in PRINT_NOTES (print_file.h). */
save_result save_job_run(save_job *s);

/* Silence at once: a print that never gets past its silent beginning. The engine fades what sounds in 5
 * ms and clears everything that would ring on; SC_CMD_STOP once hush_done ends it. The band does not
 * play afterwards. */
void hush_begin(sc_cmd *c);
int  hush_done(const sc_stats *st);

#endif /* SC_PRINT_PAGE_H */
