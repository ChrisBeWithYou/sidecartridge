/* Prints as files: the WAV writer, the file names and the choice of what to render. Shared by
 * the application and by sc_render, so that both make the same file from the same song. Plain C
 * on top of the public engine API. */
#ifndef SC_PRINT_FILE_H
#define SC_PRINT_FILE_H

#include "sc/sc.h"

#include <stdio.h>

/* ---- WAV ------------------------------------------------------------------------- */

/* A stereo WAV file being written. The header is written last, when the length is known. */
typedef struct wav_file {
    FILE         *f;
    unsigned      rate, bits;  /* 16 or 24 */
    unsigned long frames;
    float         peak;
    int           failed;
} wav_file;

typedef enum { WAV_OK = 0, WAV_EXISTS, WAV_CANNOT_OPEN } wav_result;

/* keep: refuse to touch a file that is there already (WAV_EXISTS). */
wav_result wav_open(wav_file *w, const char *path, unsigned rate, unsigned bits, int keep);
/* An sc_print_sink: at most WAV_BLOCK frames at a time. False once a write has failed. */
#define WAV_BLOCK 512u
bool wav_put(void *wav, const float *stereo, uint32_t frames);
/* Writes the header and closes. 0 when every byte got there. */
int  wav_close(wav_file *w);

/* ---- What to print ----------------------------------------------------------------- */

typedef enum {
    PRINT_LOOP = 0, PRINT_LIVE, PRINT_STEMS, PRINT_CHOP, PRINT_SESSION, PRINT_DRUM_SHOTS,
    PRINT_CHORD_SHOTS, PRINT_LEAD_NOTES, PRINT_CHORD_NOTES,
    PRINT_EFFECTS,      /* the effect sounds: the short ones, then riser and fall; or the one in `effect` */
    PRINT_EFFECT_BARS,  /* riser and fall alone */
    PRINT_PERC_SHOTS,   /* the hand percussion of the kit */
    PRINT_KINDS
} print_kind;

typedef struct print_job {
    print_kind  kind;
    sc_print    p;       /* not used by the one-shots */
    uint32_t    takes;   /* PRINT_SESSION */
    uint32_t    take;    /* the first one */
    uint32_t    file;    /* of a print that is several files, the one to name or to write about */
    uint8_t     effect;  /* PRINT_EFFECTS: this one alone (sc_fx_id), of either set; 0 = both sets */
    uint8_t     apart;   /* one-shots but chord notes: a file for every sound, in a folder of the print's own */
    uint8_t     note;    /* PRINT_LEAD_NOTES with apart: this MIDI note alone; 0 = the 16 */
    const char *style;   /* id, or NULL */
    uint32_t    cut_16ths; /* a live print that was stopped: its file ends here; 0 = the whole */
    int         hand;    /* a live print with chords held by hand: "_hand" in its name */
    const char *by_hand; /* and those chords as print_hand_add() wrote them, for its note; or NULL */
} print_job;

/* The name without extension of the job's `file`. seat: sc_print_seat_name() of a stem, else NULL. With apart
 * it is the sound's in its folder: "01-kick_90_Cmin", at most PRINT_SOUND_LEN characters; the word is cut
 * short if need be, never the number, the tempo or the key. */
#define PRINT_SOUND_LEN 27 /* 31 with the extension */
void print_job_name(char out[SC_PRINT_NAME_MAX], const print_job *j, const sc_song *song,
                    uint32_t rate, const char *seat);
/* The bars of the whole file are in it, not those of one loop: two loops of four bars are "8bar". */
/* How many files the print is: one per chord for chord notes, two for the effects, one per sound with apart,
 * else 1. With apart 0 if there is nothing to print. They are rendered one after the other. */
uint32_t print_job_files(const print_job *j, const sc_song *song, uint32_t rate);
/* Frames all its files will have together. A ringing end can add up to plan.tail_max. With apart it is the
 * most they can have: how long a sound is shows only once it is rendered. */
uint64_t print_job_frames(const print_job *j, const sc_song *song, uint32_t rate);
/* Renders into a sink with an engine of its own; every kind but PRINT_LIVE, which goes through
 * an audio device. rate is the engine's, song is take 0. begin is told before the first frame of every file which it is, from 0,
 * and how many there are, and may say no; NULL: all in a row. Returns the frames delivered. */
typedef bool (*print_begin)(void *user, uint32_t file, uint32_t of);
uint64_t print_job_render(const print_job *j, sc_engine *e, const sc_song *song, uint32_t rate,
                          print_begin begin, sc_print_sink sink, void *user);

/* 1 and the slices' kind for a one-shot print; for PRINT_EFFECTS that of the short ones. */
int print_job_shots(print_kind kind, uint8_t *shots);
/* What the one-shot print will be that the job's `file` is of, in the job's take. False for any other kind. */
bool print_job_shots_plan(const print_job *j, const sc_song *song, uint32_t rate, sc_shots_plan *out);

/* ---- Folders: a file per sound ------------------------------------------------------------ */

/* The folder of a print with apart is named as its one file would be, without the slices:
 * "soul_90_Cmin_drum". One that is there is never written into: the next free counter is added
 * ("..._drum-2"). No folder has more than PRINT_FOLDER_FILES files; a longer print (over 16 different chords)
 * gets a second one, "..._chrd_1-16" and "..._chrd_17-32". */
#define PRINT_FOLDER_FILES 16u
#define PRINT_FOLDERS_MAX 2
#define PRINT_FOLDER_MAX (SC_PRINT_NAME_MAX + 16)
typedef struct print_folders {
    int      n;
    uint32_t files;
    char     name[PRINT_FOLDERS_MAX][PRINT_FOLDER_MAX];
} print_folders;
/* The names with this counter (1 = none). */
void print_folders_name(print_folders *f, const print_job *j, const sc_song *song, uint32_t rate, int counter);
/* Makes them in dir, all of them new. False if that cannot be done. */
bool print_folders_make(print_folders *f, const char *dir, const print_job *j, const sc_song *song, uint32_t rate);
/* Removes them; they are empty again. */
void print_folders_remove(const print_folders *f, const char *dir);
/* Makes one folder: 0 made, 1 it is there already, -1 it cannot be made. */
int  print_make_dir(const char *path);

/* ---- The notes beside the prints ------------------------------------------------------- */

/* PRINT_NOTES in the folder of the prints has a line for every file, so that one can still tell
 * later what was played:
 *   soul_112_Cmaj_8bar.wav | Am Fadd9 C G7 | C major | 112 BPM | 8 bars | 2 loops
 * A live print in which chords were held has those first, with the bar and beat each was heard from:
 *   soul_104_Cmaj_4bar_hand.wav | by hand: Am7 1.1, Fm7 2.3, loop 4.1 | written: Am F C G | C major | ...
 * One-shots with a file each have one line for their folder:
 *   soul_90_Cmin_drum/ | Cm7 Fm9 | C minor | 90 BPM | 16 files, drum hits
 * The chords are those of one loop as the Chords screen shows them, the tempo is the one printed at. */
#define PRINT_NOTES    "prints.txt"
#define PRINT_NOTE_MAX 1024
/* The line without its end. file: with extension, or of a folder its name with "/". seat: as for print_job_name. Returns its length. */
size_t print_job_note(char *out, size_t cap, const print_job *j, const sc_song *song, uint32_t rate,
                      const char *seat, const char *file);
/* Adds a chord that is heard from this frame on (NULL: the loop's own again) to the list for by_hand. The beat
 * counts from the downbeat, 0, through all loops. After PRINT_HAND_MAX it only counts. */
#define PRINT_HAND_MAX 16
typedef struct print_hand { char s[512]; int n; } print_hand;
void print_hand_add(print_hand *h, const sc_held_chord *c, uint32_t beat);
/* Adds a line at the end; those before it are never written again, and one that was cut off by a
 * crash stays on a line of its own. create: begin the file when there is none; else it is then left
 * alone, which is no failure. */
bool print_note_add(const char *dir, const char *line, bool create);

#endif /* SC_PRINT_FILE_H */
