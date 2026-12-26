/* The song being worked on and its file: which file that is, whether it has everything, when it is
 * saved without being asked, and what has to happen before another song takes its place. No SDL and
 * no files: it says what to do (song_order), somebody does it (song_job.h) and tells it how that went.
 * Unit tested.
 *
 *  - The song saves itself once a change has settled, but not again right after the last time, and in
 *    any case before another song is opened, before a new one is begun and when the app quits.
 *  - A song that has never been saved gets a file with its first change; the untouched starter does not.
 *  - What is played on START's ready band is not a song until somebody saves it: until then it is
 *    never written, whatever is changed. From then on it is a song like any other.
 *  - What is changed while another song is being read belongs to the one still there: that is saved, and
 *    the other is read again. The ready band stays instead, and that is said.
 *  - A song that has been saved goes into the same file again. A new file never takes the place of
 *    another one.
 *  - A file this build did not understand completely is left as it is: the song goes into a copy.
 *  - Nothing is lost when a card is full: the song stays open and says so. Asking once more goes there
 *    without saving.
 *  - Whoever is told that something would be lost has to ask for the very same thing again, with nothing
 *    pressed in between; anything else is told anew. */
#ifndef SC_SONG_SESSION_H
#define SC_SONG_SESSION_H

#include "song_file.h"

#include <stdint.h>

#define SONGS_MAX         200
#define SESSION_SETTLE_MS 1500.0  /* after the last change */
#define SESSION_GAP_MS    4000.0  /* between two saves nobody asked for */
#define SESSION_LATEST_MS 8000.0  /* when changes never stop */
#define SESSION_RETRY_MS  15000.0 /* after one that failed */

/* A song as the list shows it. */
typedef struct song_info {
    char    file[SONG_FILE_MAX];
    char    name[SONG_NAME_MAX]; /* never empty: without one, the file's */
    uint8_t root, mode, chords;
    uint8_t bad;                 /* cannot be read */
    int     tempo, sixteenths;
    char    why[80];             /* bad: the line and what is wrong there, "" = not known */
    sc_chord chord[SC_MAX_CHORDS]; /* to be taken over by another song */
} song_info;

typedef enum { ASK_NONE = 0, ASK_SAVE, ASK_COPY, ASK_NEW, ASK_OPEN, ASK_DELETE, ASK_RESTORE, ASK_HOME } song_ask;

typedef enum {
    TASK_NONE = 0,
    TASK_LIST,
    TASK_SAVE,     /* into order.file */
    TASK_SAVE_NEW, /* into a file named after order.name */
    TASK_LOAD,
    TASK_DELETE,   /* put aside, so that it can come back */
    TASK_RESTORE,
    TASK_NEW,      /* no file: begin a new song now, then call session_adopt */
    TASK_HOME,     /* back to the start screen: look for the last song, as when the app starts */
    TASK_STAY      /* no file: the ready band has been changed since it was let go; say SAY_CHANGED */
} song_task;

typedef struct song_order {
    int  task;
    char file[SONG_FILE_MAX];
    char name[SONG_NAME_MAX];
    int  current;  /* TASK_DELETE, TASK_RESTORE: it is the song that is open */
} song_order;

/* What there is to tell after a task. */
typedef enum {
    SAY_NOTHING = 0, SAY_SAVED, SAY_COPIED, SAY_KEPT, SAY_OPENED, SAY_DELETED, SAY_RESTORED,
    SAY_NOT_SAVED, SAY_NOT_LEFT, SAY_NOT_OPENED, SAY_NOT_DELETED, SAY_NOT_RESTORED, SAY_OFF,
    SAY_STAYED,    /* not another song yet: this one has something to be saved first */
    SAY_CHANGED    /* the ready band stays: it has been changed since it was let go */
} session_say;

typedef enum { FILE_OFF = 0, FILE_NEVER, FILE_CHANGED, FILE_SAVING, FILE_SAVED, FILE_FAILED, FILE_LOOSE } file_state;

typedef struct song_left {
    uint64_t now;
    char     name[SONG_NAME_MAX];
} song_left;

typedef struct song_session {
    int      on;                  /* 0: no songs are read or written */
    char     file[SONG_FILE_MAX]; /* "" = it has none yet */
    char     name[SONG_NAME_MAX]; /* "" = it has none yet */
    int      foreign;             /* its file holds more than we understood */
    uint64_t now, saved;          /* what the song is, and what its file has (a hash of the text) */
    int      renamed, adopt;
    int      loose;               /* the ready band: written only when somebody asks */
    double   t_change, t_first, t_saved, t_retry;

    int      ask;                 /* song_ask waiting to be carried out */
    char     ask_file[SONG_FILE_MAX];
    int      let_go;              /* told that it would be lost: it may be left as it is, */
    int      let_ask;             /* by asking for this again, */
    char     let_file[SONG_FILE_MAX]; /* and OPEN for this file */
    int      failed;
    song_left left;               /* what the song was when `ask` came, */
    song_left task_left;          /* and when the task under way began: another wish may come meanwhile */

    int      task;                /* under way */
    int      told;                /* somebody asked for it */
    char     task_file[SONG_FILE_MAX]; /* its file; ask_file may be the next wish's by then */
    uint64_t writing;
    char     writing_name[SONG_NAME_MAX], name_then[SONG_NAME_MAX]; /* in the file; the song's when it began */

    int       listed;
    song_info list[SONGS_MAX];    /* the newest first */
    int       count;
    char      deleted[SONG_FILE_MAX]; /* the last one, "" = none */
    int       orphan;             /* it is the song that is open, which has no file since */
    uint64_t  orphan_saved;       /* and what was in it */
} song_session;

void session_init(song_session *s, int on);
/* The song that is open now is another one: its file and name ("" and "" for a new song). What
 * session_content is told next counts as saved. */
void session_adopt(song_session *s, const char *file, const char *name, int foreign);
/* After session_adopt: this is the ready band, not a song yet. */
void session_loose(song_session *s);
/* May a song_ask be carried out? LEAVE_WARN: the ready band has been changed and would be lost; asked for
 * the same again, it may go. The way to the start screen stops the band, so not in a print. file: OPEN's. */
typedef enum { LEAVE_GO = 0, LEAVE_WARN, LEAVE_PRINTING } leave_answer;
leave_answer session_leave(song_session *s, int ask, const char *file, int printing);
/* Something else was pressed: who asks again is told again. */
void session_stay(song_session *s);
/* What to tell somebody who has to ask again, after LEAVE_WARN, SAY_NOT_LEFT or
 * SAY_CHANGED: what is lost, and by what. */
#define LEAVE_TEXT_MAX 56
void session_leave_text(const song_session *s, char out[LEAVE_TEXT_MAX]);
/* It would lose something if it were left now. */
int  session_owes(const song_session *s);
/* What the song is now, by its text without the name. */
void session_content(song_session *s, uint64_t hash, double now_ms);
int  session_dirty(const song_session *s);
file_state session_state(const song_session *s);

/* A wish. Returns 0 when it cannot be: another one is waiting. */
int  session_ask(song_session *s, int ask, const char *file);
void session_rename(song_session *s, const char *name, double now_ms);

/* What to do next, if anything; call every frame. hold: not now unless somebody asks. root, mode: of
 * the song, for its first name. Tell session_done how it went. */
int  session_next(song_session *s, double now_ms, int hold, int root, int mode, song_order *out);
/* Before the app ends, with nothing under way: the last save if one is needed. */
int  session_last(song_session *s, int root, int mode, song_order *out);
/* info: of the song saved, loaded or restored. warnings: of a loaded one. Tell session_content first what
 * the song is by now. After TASK_HOME only SAY_NOTHING means that it may be left. */
session_say session_done(song_session *s, song_result result, const song_info *info, int warnings, double now_ms);
void session_listed(song_session *s, const song_info *list, int count);
/* The folder is read again: somebody is about to look at the list. */
void session_reread(song_session *s);

/* "C sharp minor 3": the first number nobody has. */
void session_new_name(const song_session *s, int root, int mode, char out[SONG_NAME_MAX]);
/* The same name with the next free number. */
void session_copy_name(const song_session *s, const char *name, char out[SONG_NAME_MAX]);
void song_info_make(song_info *out, const char *file, const song_doc *d);

/* The state in a word for the page. */
const char *session_word(file_state f);

#endif /* SC_SONG_SESSION_H */
