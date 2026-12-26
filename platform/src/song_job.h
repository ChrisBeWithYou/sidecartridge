/* One piece of work on song files: carries out a song_order (song_session.h). It may take as long as
 * the card takes, so the app runs it on a worker (song_worker.h). No SDL. */
#ifndef SC_SONG_JOB_H
#define SC_SONG_JOB_H

#include "song_session.h"

#define SONG_DIR_MAX 512

typedef enum {
    LAST_FIRST_TIME = 0, /* no songs at all */
    LAST_FOUND,          /* j->doc, j->info and j->report have it */
    LAST_UNKNOWN,        /* there are songs, but nobody knows which was the last */
    LAST_BROKEN          /* it cannot be read */
} last_song;

typedef struct song_job {
    song_order  order;
    char        dir[SONG_DIR_MAX]; /* the folder; made when the first song is saved */
    song_doc    doc;               /* to save; or what was loaded */

    song_result result;
    song_report report;            /* of a loaded song */
    song_info   info;              /* of the song saved, loaded or restored */
    song_info   list[SONGS_MAX];
    int         count;
    last_song   last;              /* TASK_HOME */
    char        was_last[SONG_FILE_MAX]; /* the deleted song that was the last one */
    int         swept;             /* the first list has removed what broken-off saves left behind */
} song_job;

void song_job_run(song_job *j);

/* The last song: a file name in last-song.txt in the folder. Every song that is saved or opened
 * becomes it. Afterwards j->count is 1 when there are songs at all. */
#define SONG_LAST_FILE "last-song.txt"
last_song song_job_last(song_job *j);

#endif /* SC_SONG_JOB_H */
