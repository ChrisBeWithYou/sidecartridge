/* Songs in the app: when a song is saved and into which file, what happens to the one that is open
 * before another takes its place, the sheets they are picked on; how the band and the chords make a
 * song; and all of it with real files: a song written, saved and opened again prints the same bytes.
 * Plain C, no SDL.
 *
 * usage: test_songs [all | path to sc_render]
 * With the path everything is tried and compared with sc_render, with "all" everything but that comparison.
 * With neither, for an emulator, the prints without a lead are a sample (test_no_lead). */
#include "band_state.h"
#include "chord_list.h"
#include "print_page.h"
#include "song_job.h"
#include "song_sheet.h"
#include "tryout.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#include <process.h>
#define mkdir(path, mode) _mkdir(path)
#define rmdir _rmdir
#define getpid _getpid
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

static int checks, failures;
static int g_all; /* 0: under an emulator */

#define CHECK(c)                                                                  \
    do {                                                                          \
        ++checks;                                                                 \
        if (!(c)) {                                                               \
            ++failures;                                                           \
            printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);          \
        }                                                                         \
    } while (0)

#define DIR_SONGS "songs_out"
#define DIR_OUT   "songs_print_out"
#define DIR_OTHER "songs_print_other"

/* ---- The rules, without files -------------------------------------------------------- */

static song_session s;
static song_order o;

static song_info info(const char *file, const char *name)
{
    song_info i;
    memset(&i, 0, sizeof i);
    snprintf(i.file, sizeof i.file, "%s", file);
    snprintf(i.name, sizeof i.name, "%s", name);
    return i;
}

/* A session with its list read, on a song from this file ("" = a new one), looked at at 0 ms. */
static void fresh(const char *file, const char *name, int foreign)
{
    session_init(&s, 1);
    session_listed(&s, NULL, 0);
    session_adopt(&s, file, name, foreign);
    session_content(&s, 1, 0.0);
}

static int next(double now) { return session_next(&s, now, 0, 0, SC_MODE_MAJOR, &o); }

static session_say saved(double now, song_result r)
{
    const song_info i = info(o.file[0] && o.task == TASK_SAVE ? o.file : "written.song", o.name);
    return session_done(&s, r, r == SONG_OK ? &i : NULL, 0, now);
}

static void test_autosave(void)
{
    session_init(&s, 1);
    session_content(&s, 1, 0.0);
    CHECK(next(0.0) == TASK_LIST && next(0.0) == TASK_NONE); /* the list first, one job at a time */
    session_listed(&s, NULL, 0);
    CHECK(session_done(&s, SONG_OK, NULL, 0, 1.0) == SAY_NOTHING);

    /* the untouched starter gets no file, not even at the end */
    CHECK(next(1e6) == TASK_NONE && session_state(&s) == FILE_NEVER && session_last(&s, 0, 0, &o) == TASK_NONE);

    /* a change is saved once it has settled, into a new file with a name of its own */
    session_content(&s, 2, 1000.0);
    CHECK(session_state(&s) == FILE_CHANGED && next(1000.0 + SESSION_SETTLE_MS - 1.0) == TASK_NONE);
    session_content(&s, 3, 2000.0); /* another one starts the wait again */
    CHECK(next(3000.0) == TASK_NONE && next(2000.0 + SESSION_SETTLE_MS) == TASK_SAVE_NEW);
    CHECK(!strcmp(o.name, "C major 1") && session_state(&s) == FILE_SAVING);
    session_content(&s, 4, 3510.0); /* and it goes on while the card works */
    CHECK(saved(3600.0, SONG_OK) == SAY_NOTHING && !strcmp(s.file, "written.song") && !strcmp(s.name, "C major 1"));
    CHECK(session_dirty(&s) && s.count == 1);
    /* not again so soon; then into the same file */
    CHECK(next(3600.0 + SESSION_GAP_MS - 1.0) == TASK_NONE && next(3600.0 + SESSION_GAP_MS) == TASK_SAVE);
    CHECK(!strcmp(o.file, "written.song") && saved(8000.0, SONG_OK) == SAY_NOTHING && session_state(&s) == FILE_SAVED);
    CHECK(next(1e6) == TASK_NONE && s.count == 1);

    /* back to what was saved is not a change */
    session_content(&s, 9, 20000.0);
    session_content(&s, 4, 20100.0);
    CHECK(!session_dirty(&s) && next(1e6) == TASK_NONE);

    /* changes that never stop are saved all the same; never during a live print */
    fresh("a.song", "A", 0);
    int first = -1;
    for (int i = 0; i < 40 && first < 0; ++i) {
        session_content(&s, 100u + (uint64_t)i, 1000.0 + 500.0 * i);
        if (next(1000.0 + 500.0 * i) == TASK_SAVE)
            first = i;
    }
    CHECK(first == (int)(SESSION_LATEST_MS / 500.0));
    saved(9100.0, SONG_OK);
    session_content(&s, 1000, 10000.0);
    CHECK(session_next(&s, 60000.0, 1, 0, 0, &o) == TASK_NONE && next(60000.0) == TASK_SAVE);

    /* a card that is full: said once, tried again later, and nothing is lost */
    CHECK(saved(60000.0, SONG_FAILED) == SAY_NOT_SAVED && session_state(&s) == FILE_FAILED);
    CHECK(next(60000.0 + SESSION_RETRY_MS - 1.0) == TASK_NONE && next(60000.0 + SESSION_RETRY_MS) == TASK_SAVE);
    CHECK(saved(75000.0, SONG_FAILED) == SAY_NOTHING && session_dirty(&s));
    CHECK(session_last(&s, 0, 0, &o) == TASK_SAVE && saved(75001.0, SONG_OK) == SAY_NOTHING && !session_dirty(&s));

    /* off: nothing at all, but a new song can still be begun */
    session_init(&s, 0);
    session_content(&s, 1, 0.0);
    session_content(&s, 2, 1.0);
    CHECK(next(1e6) == TASK_NONE && session_last(&s, 0, 0, &o) == TASK_NONE && session_state(&s) == FILE_OFF);
    session_ask(&s, ASK_NEW, NULL);
    CHECK(next(1e6) == TASK_NEW);
}

static void test_asking(void)
{
    /* saving when asked, at once, changed or not */
    fresh("a.song", "A", 0);
    CHECK(session_ask(&s, ASK_SAVE, NULL) && !session_ask(&s, ASK_COPY, NULL)); /* one wish at a time */
    CHECK(next(1.0) == TASK_SAVE && !strcmp(o.file, "a.song") && saved(2.0, SONG_OK) == SAY_SAVED);

    /* a copy: another file and name, and one goes on in it */
    session_ask(&s, ASK_COPY, NULL);
    CHECK(next(3.0) == TASK_SAVE_NEW && !strcmp(o.name, "A 2") && saved(4.0, SONG_OK) == SAY_COPIED);
    CHECK(!strcmp(s.file, "written.song") && !strcmp(s.name, "A 2") && s.count == 2);

    /* another song: this one is saved first, whatever the clock says */
    session_content(&s, 50, 5.0);
    session_ask(&s, ASK_OPEN, "a.song");
    CHECK(next(5.0) == TASK_SAVE && !strcmp(o.file, "written.song") && saved(6.0, SONG_OK) == SAY_NOTHING);
    CHECK(next(6.0) == TASK_LOAD && !strcmp(o.file, "a.song"));
    song_info i = info("a.song", "A");
    CHECK(session_done(&s, SONG_OK, &i, 0, 7.0) == SAY_OPENED && !strcmp(s.file, "a.song"));
    session_content(&s, 77, 8.0); /* what it is now is what is in the file */
    CHECK(!session_dirty(&s) && session_state(&s) == FILE_SAVED);

    /* one that cannot be read: the open one stays */
    session_ask(&s, ASK_OPEN, "written.song");
    CHECK(next(9.0) == TASK_LOAD && session_done(&s, SONG_BAD, NULL, 0, 9.0) == SAY_NOT_OPENED);
    CHECK(!strcmp(s.file, "a.song") && s.list[0].bad && !s.list[1].bad);

    /* a new song: the same, and it has no file, so the old one is safe from it */
    session_content(&s, 78, 10.0);
    session_ask(&s, ASK_NEW, NULL);
    CHECK(next(10.0) == TASK_SAVE && saved(11.0, SONG_OK) == SAY_NOTHING && next(11.0) == TASK_NEW);
    session_adopt(&s, "", "", 0);
    session_content(&s, 1, 12.0);
    session_content(&s, 2, 13.0);
    CHECK(next(1e6) == TASK_SAVE_NEW && !strcmp(o.name, "C major 1"));
    saved(1e6, SONG_OK);

    /* when it cannot be saved the song stays; asking once more lets it go; a change takes that back */
    session_content(&s, 3, 1e6);
    for (int k = 0; k < 2; ++k) {
        session_ask(&s, ASK_OPEN, "a.song");
        CHECK(next(1e6) == TASK_SAVE && saved(1e6, SONG_FAILED) == SAY_NOT_LEFT && next(1e6) == TASK_NONE);
        session_content(&s, 4u + (uint64_t)k, 1e6);
    }
    session_ask(&s, ASK_NEW, NULL);
    CHECK(next(1e6) == TASK_SAVE && saved(1e6, SONG_FAILED) == SAY_NOT_LEFT);
    session_ask(&s, ASK_NEW, NULL);
    CHECK(next(1e6) == TASK_NEW);

    /* a file from a newer build is never written over */
    fresh("new.song", "Tune 7", 1);
    session_content(&s, 2, 1.0);
    CHECK(next(1e5) == TASK_SAVE_NEW && !strcmp(o.name, "Tune 2") && saved(1e5, SONG_OK) == SAY_KEPT);
    session_content(&s, 3, 1e5);
    CHECK(!s.foreign && next(2e5) == TASK_SAVE); /* the copy is ours */
}

/* Back to the start screen: a song is saved first, as on quitting, a changed ready band is spoken for
 * once, and a print is never cut off. */
static void test_home(void)
{
    fresh("a.song", "A", 0);
    CHECK(session_leave(&s, ASK_HOME, NULL, 0) == LEAVE_GO);
    session_ask(&s, ASK_HOME, NULL);
    CHECK(next(1.0) == TASK_HOME && !o.file[0] && session_done(&s, SONG_OK, NULL, 0, 2.0) == SAY_NOTHING);
    CHECK(s.ask == ASK_NONE && next(3.0) == TASK_NONE && !strcmp(s.file, "a.song"));

    session_content(&s, 2, 10.0);
    CHECK(session_owes(&s) && session_leave(&s, ASK_HOME, NULL, 0) == LEAVE_GO);
    session_ask(&s, ASK_HOME, NULL);
    CHECK(next(10.0) == TASK_SAVE && saved(11.0, SONG_OK) == SAY_NOTHING && next(11.0) == TASK_HOME && !session_owes(&s));
    session_done(&s, SONG_OK, NULL, 0, 12.0);

    /* the card is full: it stays, and the second time it goes */
    session_content(&s, 3, 20.0);
    session_ask(&s, ASK_HOME, NULL);
    CHECK(next(20.0) == TASK_SAVE && saved(21.0, SONG_FAILED) == SAY_NOT_LEFT && next(21.0) == TASK_NONE);
    session_ask(&s, ASK_HOME, NULL);
    CHECK(next(22.0) == TASK_HOME && !session_owes(&s));
    session_done(&s, SONG_OK, NULL, 0, 23.0);

    /* the ready band: untouched it goes at once; changed, once a word, and nothing is written */
    fresh("", "", 0);
    session_loose(&s);
    CHECK(session_leave(&s, ASK_HOME, NULL, 0) == LEAVE_GO);
    session_content(&s, 2, 1.0);
    CHECK(session_leave(&s, ASK_HOME, NULL, 0) == LEAVE_WARN && session_leave(&s, ASK_HOME, NULL, 0) == LEAVE_GO);
    session_ask(&s, ASK_HOME, NULL);
    CHECK(next(2.0) == TASK_HOME);
    session_done(&s, SONG_OK, NULL, 0, 3.0);

    /* a print: refused, and that is not the one warning; the others go on as before */
    session_content(&s, 3, 4.0);
    CHECK(session_leave(&s, ASK_HOME, NULL, 1) == LEAVE_PRINTING && session_leave(&s, ASK_SAVE, NULL, 1) == LEAVE_GO);
    CHECK(session_leave(&s, ASK_HOME, NULL, 0) == LEAVE_WARN);
    session_content(&s, 4, 5.0);
    CHECK(session_leave(&s, ASK_NEW, NULL, 1) == LEAVE_WARN && session_leave(&s, ASK_NEW, NULL, 1) == LEAVE_GO);

    /* without a folder there is nothing to save or to look for */
    session_init(&s, 0);
    session_ask(&s, ASK_HOME, NULL);
    CHECK(next(1.0) == TASK_HOME && next(2.0) == TASK_NONE);
    session_ask(&s, ASK_NEW, NULL);
    CHECK(next(3.0) == TASK_NEW && next(4.0) == TASK_NONE);
}

/* What would be lost goes only when the same is asked for twice running, whichever way leads out. */
static void test_leave(void)
{
    static const struct { int ask; const char *file, *word; } way[] = {
        { ASK_NEW, NULL, "NEW" }, { ASK_HOME, NULL, "TITLE" }, { ASK_OPEN, "a.song", "OPEN" }, { ASK_OPEN, "b.song", "OPEN" }
    };
    enum { WAYS = 4 };
    char line[LEAVE_TEXT_MAX];
    for (int full = 0; full < 2; ++full) /* the ready band; and a song the card has no room for */
        for (int i = 0; i < WAYS; ++i)
            for (int k = 0; k < WAYS + 3; ++k) {
                fresh("", "", 0);
                if (!full)
                    session_loose(&s);
                session_content(&s, 2, 1.0);
#define ASK(w) session_leave(&s, way[w].ask, way[w].file, 0)
#define TOLD(w) (full ? ASK(w) == LEAVE_GO && session_ask(&s, way[w].ask, way[w].file) && next(2.0) == TASK_SAVE_NEW && \
                        saved(2.0, SONG_FAILED) == SAY_NOT_LEFT : ASK(w) == LEAVE_WARN)
#define GOES(w) (ASK(w) == LEAVE_GO && !session_owes(&s) && session_ask(&s, way[w].ask, way[w].file) && \
                 next(3.0) == (way[w].ask == ASK_NEW ? TASK_NEW : way[w].ask == ASK_HOME ? TASK_HOME : TASK_LOAD))
                CHECK(TOLD(i));
                session_leave_text(&s, line);
                CHECK(strstr(line, way[i].word) && strstr(line, full ? "SONG" : "BAND"));
                if (k < WAYS && k != i) {
                    CHECK(TOLD(k)); /* something else: told anew, and the first is forgotten */
                    CHECK(TOLD(i));
                } else if (k == WAYS) {
                    session_stay(&s); /* moved along the row, or anything else was pressed */
                    CHECK(TOLD(i));
                } else if (k == WAYS + 1) {
                    CHECK(session_leave(&s, ASK_DELETE, "c.song", 0) == LEAVE_GO);
                    CHECK(TOLD(i));
                } else if (k == WAYS + 2 && way[i].ask != ASK_HOME) {
                    CHECK(session_leave(&s, ASK_HOME, NULL, 1) == LEAVE_PRINTING);
                    CHECK(TOLD(i));
                }
                CHECK(GOES(i));
                session_stay(&s); /* on its way already */
#undef ASK
#undef TOLD
#undef GOES
            }

    /* it says what is lost, and a long name leaves room for the rest, never half a character */
    for (int loose = 0; loose < 2; ++loose) {
        fresh("a.song", "Porch", 0);
        if (loose)
            session_loose(&s);
        s.let_ask = ASK_HOME;
        session_leave_text(&s, line);
        CHECK(strstr(line, "Porch") && strstr(line, "TITLE AGAIN LEAVES IT"));
        session_rename(&s, "1234567890123456\xC3\xA9 and more", 1.0);
        session_leave_text(&s, line);
        CHECK(strstr(line, "1234567890123456") && !strchr(line, '\xC3') && strstr(line, "TITLE AGAIN LEAVES IT"));
    }
}

/* The ready band is there to play with: nothing of it is written until somebody saves it. */
static void test_loose(void)
{
    fresh("", "", 0);
    session_loose(&s);
    CHECK(session_state(&s) == FILE_LOOSE && session_leave(&s, ASK_NEW, NULL, 0) == LEAVE_GO); /* untouched it may go without a word */
    for (int i = 0; i < 50; ++i) {
        session_content(&s, 100u + (uint64_t)i, 1000.0 * i);
        CHECK(next(1000.0 * i) == TASK_NONE);
    }
    CHECK(next(1e6) == TASK_NONE && session_last(&s, 0, 0, &o) == TASK_NONE && session_state(&s) == FILE_LOOSE);
    session_rename(&s, "Porch", 1e6);
    CHECK(next(2e6) == TASK_NONE);

    /* another song: told once, then it goes, and it is not written on the way */
    CHECK(session_leave(&s, ASK_NEW, NULL, 0) == LEAVE_WARN && session_leave(&s, ASK_NEW, NULL, 0) == LEAVE_GO);
    session_content(&s, 7, 2e6); /* a change takes that back */
    CHECK(session_leave(&s, ASK_NEW, NULL, 0) == LEAVE_WARN && session_leave(&s, ASK_NEW, NULL, 0) == LEAVE_GO);
    session_ask(&s, ASK_NEW, NULL);
    CHECK(next(2e6) == TASK_NEW);
    session_adopt(&s, "", "", 0); /* the new one saves itself */
    session_content(&s, 1, 2e6);
    session_content(&s, 2, 2e6);
    CHECK(session_leave(&s, ASK_NEW, NULL, 0) == LEAVE_GO && next(3e6) == TASK_SAVE_NEW);
    saved(3e6, SONG_OK);

    /* SAVE makes a song of it, and from then on it saves itself; so does COPY, there is nothing to copy yet */
    for (int ask = ASK_SAVE; ask <= ASK_COPY; ++ask) {
        fresh("", "", 0);
        session_loose(&s);
        session_content(&s, 2, 10.0);
        session_ask(&s, ask, NULL);
        CHECK(next(20.0) == TASK_SAVE_NEW && !strcmp(o.name, "C major 1"));
        CHECK(session_state(&s) == FILE_SAVING && saved(30.0, SONG_FAILED) == SAY_NOT_SAVED);
        CHECK(session_state(&s) == FILE_FAILED && next(1e6) == TASK_NONE); /* it is not tried again by itself */
        session_ask(&s, ask, NULL);
        CHECK(next(1e6) == TASK_SAVE_NEW && saved(1e6, SONG_OK) == SAY_SAVED && session_state(&s) == FILE_SAVED);
        session_content(&s, 3, 1e6);
        CHECK(next(2e6) == TASK_SAVE && !strcmp(o.file, "written.song"));
    }
}

/* A card takes its time, and the player goes on meanwhile: what is changed after another song was asked
 * for goes with the old one, and none of it is lost. */
static void test_meanwhile(void)
{
    static const int way[] = { ASK_OPEN, ASK_HOME };
    static const int task[] = { TASK_LOAD, TASK_HOME };
    static const char *const file[] = { "b.song", NULL };
    char line[LEAVE_TEXT_MAX];
    const song_info b = info("b.song", "B");
#define THERE(w, t) session_done(&s, SONG_OK, way[w] == ASK_OPEN ? &b : NULL, 0, t)
    for (int w = 0; w < 2; ++w) {
        const session_say gone = way[w] == ASK_OPEN ? SAY_OPENED : SAY_NOTHING;
        /* a song: it is saved, and then it goes */
        fresh("a.song", "A", 0);
        session_ask(&s, way[w], file[w]);
        CHECK(next(1.0) == task[w]);
        session_content(&s, 2, 2.0);
        CHECK(THERE(w, 3.0) == SAY_STAYED && !strcmp(s.file, "a.song") && session_dirty(&s));
        CHECK(next(3.0) == TASK_SAVE && !strcmp(o.file, "a.song") && saved(4.0, SONG_OK) == SAY_NOTHING);
        CHECK(next(4.0) == task[w] && (way[w] == ASK_HOME || !strcmp(o.file, "b.song")) && THERE(w, 5.0) == gone);

        /* its name is a change as well; and when the card is full it stays */
        fresh("a.song", "A", 0);
        session_ask(&s, way[w], file[w]);
        CHECK(next(1.0) == task[w]);
        session_rename(&s, "Porch", 2.0);
        CHECK(THERE(w, 3.0) == SAY_STAYED && next(3.0) == TASK_SAVE && !strcmp(o.name, "Porch"));
        CHECK(saved(4.0, SONG_FAILED) == SAY_NOT_LEFT && next(4.0) == TASK_NONE && !strcmp(s.name, "Porch"));
        session_ask(&s, way[w], file[w]); /* without it, then: that is no change since */
        CHECK(next(5.0) == task[w] && THERE(w, 6.0) == gone);

        /* the ready band, changed or not before: told, and nothing is written; asked for again it goes */
        for (int before = 0; before < 2; ++before) {
            fresh("", "", 0);
            session_loose(&s);
            if (before) {
                session_content(&s, 2, 1.0);
                CHECK(session_leave(&s, way[w], file[w], 0) == LEAVE_WARN && session_leave(&s, way[w], file[w], 0) == LEAVE_GO);
            }
            session_ask(&s, way[w], file[w]);
            CHECK(next(2.0) == task[w]);
            session_content(&s, 3, 3.0);
            CHECK(THERE(w, 4.0) == SAY_CHANGED && next(5.0) == TASK_NONE && session_dirty(&s) && !s.file[0]);
            session_leave_text(&s, line);
            CHECK(strstr(line, w ? "TITLE AGAIN LEAVES IT" : "OPEN AGAIN LEAVES IT"));
            CHECK(session_leave(&s, ASK_OPEN, "c.song", 0) == LEAVE_WARN); /* another is told anew */
            CHECK(session_leave(&s, way[w], file[w], 0) == LEAVE_WARN);
            CHECK(session_leave(&s, way[w], file[w], 0) == LEAVE_GO && session_ask(&s, way[w], file[w]));
            CHECK(next(6.0) == task[w] && THERE(w, 7.0) == gone);
        }

        /* SAVE pressed meanwhile means the one that is still there */
        fresh("", "", 0);
        session_loose(&s);
        session_ask(&s, way[w], file[w]);
        CHECK(next(1.0) == task[w] && session_ask(&s, ASK_SAVE, NULL) && THERE(w, 2.0) == SAY_STAYED);
        CHECK(next(2.0) == TASK_SAVE_NEW && saved(3.0, SONG_OK) == SAY_SAVED && !s.loose && next(3.0) == TASK_NONE);
    }

    /* and then something else is asked for, while the first is still being read: the last wish counts, and
     * what was changed before it is as safe as without it */
    static const int then[] = { ASK_OPEN, ASK_NEW, ASK_HOME };
    static const int goes[] = { TASK_LOAD, TASK_NEW, TASK_HOME };
    for (int w = 0; w < 2; ++w)
        for (int k = 0; k < 3; ++k) {
            const char *const which = then[k] == ASK_OPEN ? "c.song" : NULL;
            fresh("a.song", "A", 0);
            session_ask(&s, way[w], file[w]);
            CHECK(next(1.0) == task[w]);
            session_content(&s, 2, 2.0);
            CHECK(session_leave(&s, then[k], which, 0) == LEAVE_GO && session_ask(&s, then[k], which));
            CHECK(THERE(w, 3.0) == SAY_STAYED && session_dirty(&s) && !strcmp(s.file, "a.song"));
            CHECK(next(3.0) == TASK_SAVE && !strcmp(o.file, "a.song") && saved(4.0, SONG_OK) == SAY_NOTHING);
            CHECK(next(4.0) == goes[k] && (then[k] != ASK_OPEN || !strcmp(o.file, "c.song")) && s.ask == ASK_NONE);

            /* a name given meanwhile is safe too */
            fresh("a.song", "A", 0);
            session_ask(&s, way[w], file[w]);
            CHECK(next(1.0) == task[w]);
            session_rename(&s, "Porch", 2.0);
            CHECK(session_ask(&s, then[k], which) && THERE(w, 3.0) == SAY_STAYED);
            CHECK(next(3.0) == TASK_SAVE && !strcmp(o.name, "Porch"));

            /* nothing changed: the first is there, and the wish is carried out from it */
            fresh("a.song", "A", 0);
            session_ask(&s, way[w], file[w]);
            CHECK(next(1.0) == task[w] && session_ask(&s, then[k], which));
            CHECK(THERE(w, 3.0) == (way[w] == ASK_OPEN ? SAY_OPENED : SAY_NOTHING));
            if (way[w] == ASK_OPEN) {
                CHECK(!strcmp(s.file, "b.song") && next(3.0) == TASK_NONE); /* not before it has been looked at */
                session_content(&s, 9, 3.0);
            }
            CHECK(next(4.0) == goes[k] && (then[k] != ASK_OPEN || !strcmp(o.file, "c.song")));

            /* the ready band: told at the second wish; asked again it goes, unless it is changed once more */
            for (int more = 0; more < 2; ++more) {
                fresh("", "", 0);
                session_loose(&s);
                session_ask(&s, way[w], file[w]);
                CHECK(next(1.0) == task[w]);
                session_content(&s, 2, 2.0);
                CHECK(session_leave(&s, then[k], which, 0) == LEAVE_WARN && session_leave(&s, then[k], which, 0) == LEAVE_GO);
                CHECK(session_ask(&s, then[k], which));
                if (more)
                    session_content(&s, 3, 2.5);
                CHECK(THERE(w, 3.0) == SAY_STAYED && s.loose && session_dirty(&s));
                CHECK(next(3.0) == (more ? TASK_STAY : goes[k]));
                if (more) /* told of the second wish, so that is the one that goes */
                    CHECK(session_leave(&s, then[k], which, 0) == LEAVE_GO);
            }
        }
#undef THERE

    /* asked for while the list is being read: what the ready band is by then */
    for (int ask = ASK_NEW; ask <= ASK_OPEN; ++ask) {
        const char *const which = ask == ASK_OPEN ? "b.song" : NULL;
        fresh("", "", 0);
        session_loose(&s);
        session_reread(&s);
        CHECK(next(1.0) == TASK_LIST && session_ask(&s, ask, which));
        session_content(&s, 2, 2.0);
        session_listed(&s, NULL, 0);
        session_done(&s, SONG_OK, NULL, 0, 3.0);
        CHECK(next(3.0) == TASK_STAY && next(4.0) == TASK_NONE && session_dirty(&s));
        CHECK(session_leave(&s, ask, which, 0) == LEAVE_GO && session_ask(&s, ask, which));
        CHECK(next(5.0) == (ask == ASK_NEW ? TASK_NEW : TASK_LOAD));
    }
}

/* The CHORDS list: what is on it, in which groups, how one gets about. */
static void test_chord_list(void)
{
    static chord_line l[CHORD_LINES_MAX];
    static song_info many[SONGS_MAX];
    const int all = sc_progression_count() + 2; /* with "empty" and the starter */
    fresh("mine.song", "Mine", 0);
    int n = chord_lines(&s, -1, l), used[128] = { 0 }, at = 0;
    CHECK(n == all && l[0].source == CHORD_SOURCE_EMPTY && chord_names_faults() == 0);
    for (int i = 0; i < n; ++i) {
        CHECK(!used[l[i].source + 2]++ && l[i].group == chord_source_group(l[i].source) && l[i].song == -1);
        CHECK(i == 0 || l[i].group >= l[i - 1].group); /* each group in one piece, in order */
        CHECK(i == 0 || (l[i].group != GROUP_EMPTY && l[i].group != GROUP_YOURS && chord_group_name(l[i].group, -1)[0]));
        CHECK(!strchr(chord_source_title(l[i].source), '_'));
        CHECK(l[i].source == CHORD_SOURCE_EMPTY ? !chord_source_16ths(l[i].source) : chord_source_16ths(l[i].source) >= 16);
    }
    CHECK(l[n - 1].group == GROUP_SCALE && !strcmp(chord_source_title(l[n - 1].source), "the key in sevenths"));

    /* the player's songs: as the list has them, without the open one, those that are broken or empty */
    song_info list[5] = { info("new.song", "New"), info("mine.song", "Mine"), info("bad.song", "Bad"),
                          info("blank.song", "Blank"), info("old.song", "Old") };
    for (int i = 0; i < 5; ++i)
        list[i].chords = i == 3 ? 0 : 4;
    list[2].bad = 1;
    session_listed(&s, list, 5);
    n = chord_lines(&s, -1, l);
    CHECK(n == all + 2 && l[1].group == GROUP_YOURS && l[1].song == 0 && l[2].song == 4 && l[3].group == GROUP_FOUR);

    /* right goes from group to group and stops at the last; left the same way back */
    int groups = 1;
    for (int was = -1; was != at; ++groups) {
        was = at;
        chord_lines_move(l, n, &at, BTN_RIGHT);
        CHECK(at == was || (l[at].group > l[was].group && l[at - 1].group == l[was].group));
    }
    CHECK(groups - 1 == GROUP_COUNT - 1 && l[at].group == GROUP_SCALE);
    chord_lines_move(l, n, &at, BTN_DOWN);
    CHECK(at == n - 1);
    chord_lines_move(l, n, &at, BTN_LEFT); /* first to the start of its own */
    CHECK(at == n - 2);
    chord_lines_move(l, n, &at, BTN_LEFT);
    CHECK(l[at].group == GROUP_OTHER && l[at - 1].group == GROUP_MODAL);
    for (int i = 0; i < 20; ++i)
        chord_lines_move(l, n, &at, BTN_LEFT);
    CHECK(at == 0);
    chord_lines_move(l, n, &at, BTN_UP);
    CHECK(at == n - 1);
    chord_lines_move(l, n, &at, BTN_DOWN);
    CHECK(at == 0);

    /* rows: one more for every heading passed */
    CHECK(chord_lines_row(l, n, 0) == 0 && chord_lines_row(l, n, 1) == 2 && chord_lines_row(l, n, 2) == 3);
    CHECK(chord_lines_row(l, n, 3) == 5 && chord_lines_row(l, n, n) == n + GROUP_COUNT - 2);

    for (int i = 0; i < SONGS_MAX; ++i) {
        char f[16];
        snprintf(f, sizeof f, "m%03d.song", i);
        many[i] = info(f, f);
        many[i].chords = 1;
    }
    session_listed(&s, many, SONGS_MAX);
    CHECK(chord_lines(&s, -1, l) == all + SONGS_MAX);
    for (int style = 0; style < sc_style_count(); ++style) /* and all of them have room with any style */
        CHECK(chord_lines(&s, style, l) == all + SONGS_MAX + sc_style_prog_count(style));
    CHECK(all + SONGS_MAX < CHORD_LINES_MAX);

    char t[24];
    bars_text(16, t, sizeof t);
    CHECK(!strcmp(t, "1 bar"));
    bars_text(192, t, sizeof t);
    CHECK(!strcmp(t, "12 bars"));
    bars_text(24, t, sizeof t);
    CHECK(!strcmp(t, "1 bar 2 beats"));
}

/* The progressions of the band's style on it, between the player's songs and the general ones. */
static void test_style_lines(void)
{
    static chord_line l[CHORD_LINES_MAX], none[CHORD_LINES_MAX];
    static chord_edit e;
    fresh("mine.song", "Mine", 0);
    song_info list[2] = { info("new.song", "New"), info("old.song", "Old") };
    list[0].chords = list[1].chords = 4;
    session_listed(&s, list, 2);
    const int plain = chord_lines(&s, -1, none);
    for (int style = 0; style < sc_style_count(); ++style) {
        const int own = sc_style_prog_count(style), n = chord_lines(&s, style, l);
        CHECK(own > 0 && n == plain + own && !strcmp(chord_group_name(GROUP_STYLE, style), sc_style_label(style)));
        CHECK(l[1].group == GROUP_YOURS && l[2].group == GROUP_YOURS);
        for (int i = 0; i < n; ++i)
            if (i >= 3 && i < 3 + own)
                CHECK(l[i].group == GROUP_STYLE && l[i].source == sc_style_prog_at(style, i - 3) && l[i].song == -1);
            else
                CHECK(!memcmp(&l[i], &none[i < 3 ? i : i - own], sizeof l[0]));
        int at = 0; /* two steps to it, however many songs there are */
        chord_lines_move(l, n, &at, BTN_RIGHT);
        chord_lines_move(l, n, &at, BTN_RIGHT);
        CHECK(at == 3);
        chord_lines_move(l, n, &at, BTN_RIGHT);
        CHECK(at == 3 + own && l[at].group == GROUP_FOUR);

        /* every one can be taken, has a name, and the list opens at it */
        for (int i = 0; i < own; ++i) {
            const int source = sc_style_prog_at(style, i);
            sc_style_prog p;
            char key[32], tempo[16];
            CHECK(sc_style_prog_info(source, &p));
            chord_edit_init(&e);
            e.now.key_root = 5;
            chord_load(&e, source);
            CHECK(e.now.source == source && e.now.count == p.chord_count && e.now.key_root == 5 && e.now.key_mode == p.key_mode);
            CHECK(chord_edit_as_loaded(&e) && chord_lines_at(l, n, &e) == 3 + i && !chord_lines_at(none, plain, &e));
            CHECK(!strcmp(chord_source_title(source), p.name) && chord_source_group(source) == GROUP_STYLE);
            CHECK(chord_source_home(source, key, tempo) && atoi(tempo) == p.tempo_bpm && strchr(key, ' '));
            const chord_look *look = chord_source_look((chord_key){ 5, SC_MODE_MAJOR }, source);
            char bars[24], want[320];
            bars_text(p.bars * 16, bars, sizeof bars);
            CHECK(look->sixteenths == p.bars * 16 && bars[0] && look->chords[0] && look->source == source);
            chord_symbols((chord_key){ 5, p.key_mode }, e.now.chord, e.now.count, want, sizeof want);
            CHECK(!strcmp(want, look->chords)); /* what it says is what one gets */
            CHECK(chord_undo(&e) && e.now.source == CHORD_SOURCE_DEMO);
        }
    }
    char key[32], tempo[16];
    CHECK(!chord_source_home(3, key, tempo) && !chord_source_home(CHORD_SOURCE_DEMO, key, tempo));
    CHECK(chord_source_look((chord_key){ 0, SC_MODE_MAJOR }, 1)->chords[0] == 'C');
    CHECK(chord_source_look((chord_key){ 7, SC_MODE_MAJOR }, 1)->chords[0] == 'G'); /* another key is not the same */

    /* where the list opens: also after a change; not for the player's own chords, which have the demo's number */
    const int n = chord_lines(&s, 0, l), third = sc_style_prog_at(0, 2);
    chord_edit_init(&e);
    CHECK(l[chord_lines_at(l, n, &e)].source == CHORD_SOURCE_DEMO && chord_lines_at(l, n, &e) > 0);
    chord_load(&e, third);
    e.cursor = 0;
    CHECK(chord_delete(&e) == CHORD_DONE && !chord_edit_as_loaded(&e) && chord_lines_at(l, n, &e) == 5);
    chord_take(&e, e.now.chord, 2, SC_MODE_MINOR);
    CHECK(chord_lines_at(l, n, &e) == 0);
    chord_load(&e, CHORD_SOURCE_EMPTY);
    CHECK(chord_lines_at(l, n, &e) == 0);
}

static void put_name(const char *file, const char *name)
{
    snprintf(s.file, sizeof s.file, "%s", file);
    snprintf(s.name, sizeof s.name, "%s", name);
    s.renamed = 0;
}

static void test_names(void)
{
    char n[SONG_NAME_MAX];
    fresh("a.song", "D minor 1", 0);
    song_info list[3] = { info("b.song", "d MINOR 2"), info("c.song", "D minor 4"), info("d.song", "Night 9") };
    session_listed(&s, list, 3);
    session_new_name(&s, 2, SC_MODE_MINOR, n);
    CHECK(!strcmp(n, "D minor 3")); /* the first free number, whatever the letters' size */
    session_new_name(&s, 10, SC_MODE_DORIAN, n);
    CHECK(!strcmp(n, "B flat dorian 1"));
    session_copy_name(&s, "Night 9", n);
    CHECK(!strcmp(n, "Night 2"));
    session_copy_name(&s, "7", n);
    CHECK(!strcmp(n, "7 2"));
    char longest[SONG_NAME_MAX];
    memset(longest, 'x', sizeof longest);
    longest[sizeof longest - 1] = '\0';
    session_copy_name(&s, longest, n);
    CHECK(strlen(n) < SONG_NAME_MAX && !strcmp(n + strlen(n) - 2, " 2"));
    for (int k = 0; k < 12; ++k)
        for (int m = 0; m < SC_MODE_COUNT; ++m) {
            session_new_name(&s, k, m, n);
            CHECK(strlen(n) <= SHEET_NAME_MAX); /* all of it can be changed with the D-pad */
        }

    /* another name is a change; the file stays */
    session_rename(&s, "Harbour", 100.0);
    CHECK(session_dirty(&s) && next(1e5) == TASK_SAVE && !strcmp(o.file, "a.song") && !strcmp(o.name, "Harbour"));
    session_rename(&s, "Harbour lights", 1e5); /* once more while it is written */
    saved(1e5, SONG_OK);
    CHECK(session_dirty(&s) && !strcmp(s.name, "Harbour lights"));
    CHECK(next(2e5) == TASK_SAVE && !strcmp(o.name, "Harbour lights") && saved(2e5, SONG_OK) == SAY_NOTHING && !session_dirty(&s));
    session_rename(&s, "", 3e5);
    CHECK(!session_dirty(&s));

    /* and once more while a copy is written: the copy is there under its own name, then under the player's */
    for (int foreign = 0; foreign < 2; ++foreign) {
        s.foreign = foreign;
        s.count = 1;
        put_name("a.song", "A");
        session_content(&s, 30u + (uint64_t)foreign, 3e5);
        session_ask(&s, foreign ? ASK_SAVE : ASK_COPY, NULL);
        CHECK(next(3e5) == TASK_SAVE_NEW && !strcmp(o.name, "A 2"));
        session_rename(&s, "Porch", 3e5);
        CHECK(saved(3e5, SONG_OK) == (foreign ? SAY_KEPT : SAY_COPIED));
        CHECK(!strcmp(s.name, "Porch") && session_dirty(&s) && !strcmp(s.file, "written.song"));
        CHECK(next(4e5) == TASK_SAVE && !strcmp(o.file, "written.song") && !strcmp(o.name, "Porch"));
        CHECK(saved(4e5, SONG_OK) == SAY_NOTHING && !session_dirty(&s));
    }
    fresh("a.song", "Harbour lights", 0);
    s.list[0] = info("b.song", "B");
    s.list[1] = info("a.song", "Harbour lights");
    s.list[2] = info("d.song", "D");
    s.count = 3;

    /* another wish while one is carried out: each keeps to its own file */
    session_ask(&s, ASK_DELETE, "b.song");
    CHECK(next(4e5) == TASK_DELETE && session_ask(&s, ASK_OPEN, "d.song"));
    CHECK(session_done(&s, SONG_OK, NULL, 0, 4e5) == SAY_DELETED && !strcmp(s.deleted, "b.song"));
    CHECK(s.count == 2 && !strcmp(s.list[0].file, "a.song") && !strcmp(s.list[1].file, "d.song"));
    CHECK(next(4e5) == TASK_LOAD && !strcmp(o.file, "d.song") && session_ask(&s, ASK_DELETE, "a.song"));
    CHECK(session_done(&s, SONG_BAD, NULL, 0, 4e5) == SAY_NOT_OPENED && s.list[1].bad && !s.list[0].bad);
    CHECK(next(4e5) == TASK_DELETE && !strcmp(o.file, "a.song") && o.current && session_ask(&s, ASK_DELETE, "d.song"));
    CHECK(session_done(&s, SONG_OK, NULL, 0, 4e5) == SAY_DELETED && !strcmp(s.deleted, "a.song") && !s.file[0]);
    session_content(&s, 1, 4e5);
    CHECK(next(4e5) == TASK_DELETE && !o.current && session_done(&s, SONG_FAILED, NULL, 0, 4e5) == SAY_NOT_DELETED);
    CHECK(s.count == 1 && !strcmp(s.deleted, "a.song"));
    fresh("a.song", "Harbour lights", 0);
    s.list[0] = info("b.song", "B");
    s.list[1] = info("a.song", "Harbour lights");
    s.list[2] = info("c.song", "C");
    s.list[3] = info("d.song", "D");
    s.count = 4;

    /* deleting: gone from the list, can come back; the open one stays open without a file */
    session_ask(&s, ASK_DELETE, "a.song");
    CHECK(next(4e5) == TASK_DELETE && o.current && session_done(&s, SONG_OK, NULL, 0, 4e5) == SAY_DELETED);
    session_content(&s, 1, 4e5);
    CHECK(!s.file[0] && !session_dirty(&s) && next(9e5) == TASK_NONE && s.count == 3);
    session_ask(&s, ASK_RESTORE, NULL);
    CHECK(next(9e5) == TASK_RESTORE && !strcmp(o.file, "a.song"));
    song_info back = info("a.song", "Harbour lights");
    session_content(&s, 21, 9e5); /* changed in between: it is still the same song and goes into its file */
    CHECK(session_done(&s, SONG_OK, &back, 0, 9e5) == SAY_RESTORED && s.count == 4 && !strcmp(s.list[0].file, "a.song"));
    CHECK(!strcmp(s.file, "a.song") && !strcmp(s.name, "Harbour lights") && session_dirty(&s));
    CHECK(next(10e5) == TASK_SAVE && !strcmp(o.file, "a.song") && saved(10e5, SONG_OK) == SAY_NOTHING);
    session_ask(&s, ASK_RESTORE, NULL);
    CHECK(next(9e5) == TASK_NONE);

    /* a full list */
    static song_info many[SONGS_MAX];
    for (int i = 0; i < SONGS_MAX; ++i) {
        char f[16];
        snprintf(f, sizeof f, "m%03d.song", i);
        many[i] = info(f, f);
    }
    session_listed(&s, many, SONGS_MAX);
    session_ask(&s, ASK_SAVE, NULL);
    next(9e5);
    saved(9e5, SONG_OK);
    CHECK(s.count == SONGS_MAX);
}

static void test_sheets(void)
{
    song_sheet h;
    char n[SONG_NAME_MAX];
    int at = 0;
    sheet_move(&at, BTN_UP, 10, 4);
    CHECK(at == 9);
    sheet_move(&at, BTN_DOWN, 10, 4);
    CHECK(at == 0);
    sheet_move(&at, BTN_RIGHT, 10, 4);
    sheet_move(&at, BTN_RIGHT, 10, 4);
    sheet_move(&at, BTN_RIGHT, 10, 4);
    CHECK(at == 9);
    sheet_move(&at, BTN_LEFT, 10, 4);
    CHECK(at == 5);
    sheet_move(&at, BTN_DOWN, 0, 4);
    CHECK(at == 0);
    for (int count = 0; count < 30; ++count) /* the chosen line is always on the screen */
        for (at = 0; at < count; ++at) {
            const int top = sheet_top(at, count, 11);
            CHECK(top >= 0 && at >= top && at < top + 11 && (top == 0 || top + 11 <= count));
        }

    memset(&h, 0, sizeof h);
    sheet_name_begin(&h, "C major 1", 5.0);
    CHECK(h.kind == SHEET_NAME && h.t_open == 5.0 && h.pen == 0);
    sheet_name_key(&h, BTN_UP);
    CHECK(!strcmp(h.text, "D major 1"));
    sheet_name_key(&h, BTN_RIGHT);
    sheet_name_key(&h, BTN_RIGHT);
    sheet_name_key(&h, BTN_DOWN);
    CHECK(!strcmp(h.text, "D lajor 1")); /* a small letter stays small, whatever it becomes */
    sheet_name_key(&h, BTN_RIGHT);
    sheet_name_key(&h, BTN_UP);
    CHECK(!strcmp(h.text, "D lbjor 1"));
    sheet_name_key(&h, BTN_WEST);
    CHECK(!strcmp(h.text, "D ljor 1"));
    for (int i = 0; i < 40; ++i)
        sheet_name_key(&h, BTN_RIGHT);
    CHECK(h.pen == 8);
    sheet_name_key(&h, BTN_WEST); /* at the end it takes the last one */
    sheet_name_key(&h, BTN_WEST);
    sheet_name_end(&h, n);
    CHECK(!strcmp(n, "D ljor"));
    for (int i = 0; i < 60; ++i) {
        sheet_name_key(&h, BTN_RIGHT);
        sheet_name_key(&h, BTN_UP);
    }
    CHECK(strlen(h.text) == SHEET_NAME_MAX);
    for (int i = 0; i < 60; ++i)
        sheet_name_key(&h, BTN_WEST);
    sheet_name_end(&h, n);
    CHECK(!n[0]);
    /* what the D-pad cannot write stays until it is changed or taken out: letters with an accent, and
     * what is past the last place */
    static const char *const kept[4] = { "Caf\xC3\xA9", "\xC3\xA9t\xC3\xA9 9", "a name from a computer, longer than the places",
                                         "\xE2\x99\xAB" };
    for (int i = 0; i < 4; ++i) {
        sheet_name_begin(&h, kept[i], 6.0);
        sheet_name_end(&h, n);
        CHECK(!strcmp(n, kept[i]));
    }
    sheet_name_begin(&h, kept[0], 6.0);
    sheet_name_key(&h, BTN_UP);
    sheet_name_end(&h, n);
    CHECK(!strcmp(n, "Daf\xC3\xA9"));
    for (int i = 0; i < 10; ++i)
        sheet_name_key(&h, BTN_RIGHT);
    CHECK(h.pen == 4); /* four letters, five bytes */
    sheet_name_key(&h, BTN_UP);
    sheet_name_end(&h, n);
    CHECK(!strcmp(n, "Daf\xC3\xA9" "a"));
    sheet_name_key(&h, BTN_LEFT);
    sheet_name_key(&h, BTN_UP);
    CHECK(!strcmp(h.text, "Dafaa"));
    sheet_name_begin(&h, kept[1], 6.0);
    sheet_name_key(&h, BTN_WEST);
    CHECK(!strcmp(h.text, "t\xC3\xA9 9"));
    sheet_name_begin(&h, kept[2], 6.0);
    for (int i = 0; i < 60; ++i)
        sheet_name_key(&h, BTN_RIGHT);
    CHECK(h.pen == SHEET_NAME_MAX - 1);
    sheet_name_key(&h, BTN_WEST);
    CHECK(strlen(h.text) == strlen(kept[2]) - 1 && !strncmp(h.text, kept[2], SHEET_NAME_MAX - 1));

    /* new ones: the first of a word is large, and also behind a figure that became a letter */
    static const char *const word[4] = { "B", "Bb", "Bb ", "Bb B" };
    sheet_name_begin(&h, "", 6.0);
    for (int i = 0; i < 4; ++i) {
        sheet_name_key(&h, i == 2 ? BTN_DOWN : BTN_UP);
        for (int k = 0; k < 60 && strcmp(h.text, word[i]); ++k)
            sheet_name_key(&h, i == 2 ? BTN_DOWN : BTN_UP);
        CHECK(!strcmp(h.text, word[i]));
        sheet_name_key(&h, BTN_RIGHT);
    }
    /* no letter changes its size on the way, nor does any other */
    sheet_name_begin(&h, "C major 1", 7.0);
    sheet_name_key(&h, BTN_RIGHT);
    sheet_name_key(&h, BTN_RIGHT);
    for (int k = 0; k < 12; ++k) { /* m to y */
        sheet_name_key(&h, BTN_UP);
        CHECK(h.text[2] == 'n' + k && !strncmp(h.text + 3, "ajor 1", 6) && h.text[0] == 'C');
    }
    h.kind = SHEET_DELETE;
    sheet_back(&h);
    CHECK(h.kind == SHEET_SONGS);
    sheet_back(&h);
    CHECK(h.kind == SHEET_NONE);
}

/* ---- The band ------------------------------------------------------------------------- */

/* The song as the app built it before there were songs to keep: on the demo, in the style's usual
 * feel. Untouched, it must still come out like this. */
static void as_before(int style, int engine, int tier, int rich, int drums, int take, sc_song *out)
{
    static chord_edit e;
    chord_edit_init(&e);
    sc_song_demo(out);
    chord_edit_apply(&e, out);
    sc_song_compile(out);
    if (style >= 0) {
        sc_song_apply_style(out, style, 0, tier, false);
        out->seats[SC_SEAT_ARP].enabled = out->seats[SC_SEAT_ARP].feel.pattern > 0; /* a second part */
    }
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        if (rich >= 0 || style < 0)
            out->seats[i].richness = (uint8_t)(rich < 0 ? 0 : rich);
        if (out->seats[i].role == SC_SEAT_DRUMS && !drums)
            out->seats[i].enabled = 0;
        if (take > 0)
            out->seats[i].take_seed ^= (uint32_t)take * 0x9e3779b9u;
    }
    sc_seat *lead = &out->seats[SC_SEAT_LEAD];
    lead->enabled = 1;
    lead->level = 0.30f;
    lead->muted = 0;
    lead->patch.macros[SC_MACRO_TONE] = 0.50f;
    sc_song_set_engine(out, (uint8_t)engine);
    sound_pick none;
    memset(&none, 0, sizeof none);
    none.role = PICK_NONE;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (out->seats[i].enabled)
            sound_pick_apply(&none, &out->seats[i], engine, style, out->feel);
    uint8_t follow[FX_COUNT];
    memset(follow, FX_FOLLOW, sizeof follow);
    fx_apply(follow, out);
    sc_song_compile(out);
}

/* Everything of a song that a file holds, as text. */
static size_t text_of(const band_state *b, const chord_edit *e, const sc_song *g, uint32_t muted, char *out)
{
    static song_doc d;
    band_to_doc(b, e, g, muted, "Same", &d);
    return song_write(&d, out, SONG_TEXT_MAX);
}

static char text_a[SONG_TEXT_MAX], text_b[SONG_TEXT_MAX];

/* A feel's own sounds and amounts, the hand before the feel before the style, through a file and back. */
static void test_feel_looks(void)
{
    static sc_song now, back;
    static song_doc d;
    band_state b, b2;
    chord_edit e, e2;
    int rnb = 0, boogie = 0;
    uint32_t muted = 0;
    for (int i = 0; i < sc_style_count(); ++i) {
        if (!strcmp(sc_style_id(i), "rnb")) rnb = i;
        if (!strcmp(sc_style_id(i), "boogie")) boogie = i;
    }
    band_init(&b, SC_ENGINE_FM);
    band_restyle(&b, rnb);
    chord_edit_init(&e);
    band_build(&b, &e, 0, &now);
    const int style_keys = sc_seat_voice(&now.seats[SC_SEAT_CHORDS]), style_echo = now.seats[SC_SEAT_CHORDS].echo;
    b.feel = 1; /* swing-beat: a stab, and no echo on it */
    band_build(&b, &e, 0, &now);
    const int stab = sc_seat_voice(&now.seats[SC_SEAT_CHORDS]);
    CHECK(stab == SC_VOICE_STAB && stab != style_keys && style_echo > 0 && now.seats[SC_SEAT_CHORDS].echo == 0);

    /* "the style's sound" is the feel's: first on the shelf, and going round to it takes the pick away */
    shelf sh;
    shelf_make(&sh, SC_ENGINE_FM, SC_SEAT_CHORDS, rnb, 1);
    CHECK(sh.voice[0] == SC_VOICE_STAB);
    CHECK(sound_pick_change(&b.sounds[0], &now.seats[0], b.engine, b.style, now.feel, REQ_FAMILY) == 1);
    band_build(&b, &e, 0, &now);
    const int mine = sc_seat_voice(&now.seats[0]);
    CHECK(mine != stab && mine != style_keys);

    /* the pick stays through the feels, the amounts are still each feel's own */
    for (int f = 0; f < sc_style_feel_count(rnb); ++f) {
        b.feel = f;
        band_build(&b, &e, 0, &now);
        CHECK(sc_seat_voice(&now.seats[0]) == mine);
        CHECK((now.seats[0].echo == 0) == (f == 1));
    }
    b.feel = 1;
    b.fx_pick[FX_SPACE] = FX_STEPS; /* and an amount set by hand is the hand's in all of them */
    for (int f = 0; f < sc_style_feel_count(rnb); ++f) {
        b.feel = f;
        band_build(&b, &e, 0, &now);
        CHECK(fx_step_of(fx_now(&now, FX_SPACE)) == FX_STEPS);
    }

    /* what is heard is in the file, comes back, and is the same after the next press */
    b.feel = 1;
    band_build(&b, &e, 0, &now);
    band_to_doc(&b, &e, &now, 0, "Own", &d);
    band_from_doc(&d, &b2, &e2, &back, &muted);
    CHECK(back.feel == 1 && !memcmp(back.seats, now.seats, sizeof now.seats) && back.space == now.space);
    text_of(&b, &e, &now, muted, text_a);
    band_build(&b2, &e2, 0, &back);
    text_of(&b2, &e2, &back, muted, text_b);
    CHECK(!strcmp(text_a, text_b));
    CHECK(sound_pick_change(&b2.sounds[0], &back.seats[0], b2.engine, b2.style, back.feel, REQ_STYLE_SOUND) == 1);
    band_build(&b2, &e2, 0, &back);
    CHECK(sc_seat_voice(&back.seats[0]) == stab); /* back to the feel's, not the style's first one */

    /* the lead with nobody in his chair has the feel's sound too */
    band_init(&b, SC_ENGINE_FM);
    band_restyle(&b, boogie);
    b.feel = 2;
    band_build(&b, &e, 0, &now);
    sc_seat lead;
    band_lead_make(&b, &now, &lead);
    CHECK(sc_seat_voice(&lead) == SC_VOICE_WHISTLE);
}

static void test_band(void)
{
    static sc_song was, now, back;
    static chord_edit e, e2;
    static song_doc d;
    band_state b, b2;
    for (int style = -1; style < sc_style_count(); ++style)
        for (int engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
            const int rich = engine - 1, take = style > 3 ? style : 0;
            as_before(style, engine, engine % 3, rich, engine != 2, take, &was);
            was.own_fills = 1; /* the one thing a new song has on top of that */
            chord_edit_init(&e);
            band_init(&b, engine);
            band_restyle(&b, style);
            b.tier = engine % 3;
            b.rich = rich;
            b.drums = engine != 2;
            b.take = take;
            memset(&now, 0, sizeof now);
            band_build(&b, &e, 0, &now);
            CHECK(text_of(&b, &e, &was, 0, text_a) == text_of(&b, &e, &now, 0, text_b) && !strcmp(text_a, text_b));
            band_build(&b, &e, 0, &now); /* and again: it does not build on itself */
            text_of(&b, &e, &now, 0, text_b);
            CHECK(!strcmp(text_a, text_b));
        }

    /* the drummer's switch: full, plain where the style has one, out */
    int plain_styles = 0;
    for (int style = -1; style < sc_style_count(); ++style) {
        const bool has = sc_style_has_plain_drummer(style, 0);
        plain_styles += has;
        chord_edit_init(&e);
        band_init(&b, SC_ENGINE_CHIP);
        band_restyle(&b, style);
        if (sc_style_feel_drummer_waits(style, 0)) { /* he starts out: the first press brings him in */
            CHECK(b.drums == DRUMMER_OUT);
            band_next_drummer(&b);
            CHECK(b.drums == DRUMMER_FULL);
        }
        band_build(&b, &e, 0, &was);
        const int seat = sc_song_find_seat(&was, SC_SEAT_DRUMS);
        band_next_drummer(&b);
        CHECK(b.drums == (has ? DRUMMER_PLAIN : DRUMMER_OUT));
        if (has && seat >= 0) {
            memset(&now, 0, sizeof now);
            band_build(&b, &e, 0, &now);
            const sc_seat *full = &was.seats[seat], *plain = &now.seats[seat];
            CHECK(plain->enabled && plain->feel.pattern != full->feel.pattern && plain->level == full->level);
            CHECK(plain->patch.voice == full->patch.voice && plain->feel.loose_ms == 0);
            for (int i = 0; i < SC_MAX_SEATS; ++i) /* the others play what they played */
                CHECK(i == seat || !memcmp(&was.seats[i], &now.seats[i], sizeof was.seats[i]));
            band_to_doc(&b, &e, &now, 0, "Plain", &d); /* and he comes back from a file */
            uint32_t muted;
            band_from_doc(&d, &b2, &e2, &back, &muted);
            CHECK(b2.drums == DRUMMER_PLAIN && back.seats[seat].feel.pattern == plain->feel.pattern);
            b.chair_role[seat] = SC_SEAT_DRUMS; /* seated by hand he stays the plain one */
            band_build(&b, &e, 0, &now);
            CHECK(now.seats[seat].feel.pattern == back.seats[seat].feel.pattern);
            b.chair_role[seat] = CHAIR_AS_STYLE;
            band_next_drummer(&b);
        }
        CHECK(b.drums == DRUMMER_OUT);
        band_build(&b, &e, 0, &now);
        CHECK(sc_song_find_seat(&now, SC_SEAT_DRUMS) < 0);
        band_next_drummer(&b);
        CHECK(b.drums == DRUMMER_FULL);
    }
    CHECK(plain_styles > 0);
    band_init(&b, SC_ENGINE_CHIP); /* the wish waits in a style that has none */
    band_restyle(&b, 0);
    b.drums = DRUMMER_PLAIN;
    chord_edit_init(&e);
    band_build(&b, &e, 0, &now);
    b.drums = DRUMMER_FULL;
    band_build(&b, &e, 0, &was);
    CHECK(!memcmp(now.seats, was.seats, sizeof now.seats));

    /* what a song has of its own is still there after the next press */
    band_init(&b, SC_ENGINE_FM);
    b.style = 0;
    for (int i = 0; i < sc_style_count(); ++i)
        if (sc_style_feel_count(i) > 1)
            b.style = i;
    b.feel = 1;
    b.drums_next = 1;
    b.tape = 40;
    b.vinyl = 25;
    CHECK(b.hardware == 0); /* only a new song gets it, and that is not decided here */
    b.hardware = 1;
    b.tone = 0.35f;
    b.take = 7;
    CHECK(b.frozen == 0);
    b.frozen = 1;
    b.fx_pick[FX_SPACE] = 5;
    b.fx_pick[FX_PUMP] = 2;
    b.chair_role[2] = SC_SEAT_LEAD;
    b.chair_role[4] = CHAIR_NOBODY;
    chord_edit_init(&e);
    chord_load(&e, 11);
    e.now.key_root = 9;
    memset(&now, 0, sizeof now);
    now.tempo_bpm = 93.0f;
    band_build(&b, &e, 0, &now);
    sound_pick_change(&b.sounds[0], &now.seats[0], b.engine, b.style, now.feel, REQ_SOUND);
    band_build(&b, &e, 0, &now);
    CHECK(now.feel == 1 && now.drums_next == 1 && now.tape == 40 && now.vinyl == 25 && now.hardware == 1 && now.tempo_bpm == 93.0f && now.key_root == 9);
    band_to_doc(&b, &e, &now, 0x12, "Own", &d);
    uint32_t muted = 0;
    band_from_doc(&d, &b2, &e2, &back, &muted);
    CHECK(b2.frozen == 1);
    CHECK(!memcmp(b2.fx_pick, b.fx_pick, sizeof b.fx_pick) && back.pump == now.pump && fx_step_of(fx_now(&back, FX_PUMP)) == 2);
    CHECK(muted == 0x12 && e2.now.source == 11 && e2.now.count == e.now.count && !e2.undos && !e2.redos);
    text_of(&b, &e, &now, muted, text_a);
    text_of(&b2, &e2, &back, muted, text_b);
    CHECK(!strcmp(text_a, text_b));
    band_build(&b2, &e2, 0, &back); /* the first press after it was opened */
    text_of(&b2, &e2, &back, muted, text_b);
    CHECK(!strcmp(text_a, text_b));
    CHECK(back.hardware == 1 && b2.hardware == 1);
    band_restyle(&b2, 0);
    CHECK(b2.hardware == 1 && b2.feel == 0 && b2.chair_role[4] == CHAIR_AS_STYLE && b2.take == 7);

    /* a new song has the style's own fills; one from before there were any keeps the general ones, whatever is
     * pressed in it */
    CHECK(now.own_fills == 1 && b2.own_fills == 1 && back.own_fills == 1);
    d.song.own_fills = 0;
    band_from_doc(&d, &b2, &e2, &back, &muted);
    CHECK(back.own_fills == 0);
    band_restyle(&b2, 0);
    band_build(&b2, &e2, 0, &back);
    CHECK(back.own_fills == 0);
    band_to_doc(&b2, &e2, &back, 0, "Older", &d);
    CHECK(d.song.own_fills == 0);

    CHECK(!strcmp(sc_progression_id(chord_source_find("I-V-vi-IV")), "I-V-vi-IV"));
    CHECK(chord_source_find("nothing") == CHORD_SOURCE_DEMO);

    const int count = e.now.count;
    chord_edit_open(&e, &now, 11);
    chord_load(&e, CHORD_SOURCE_EMPTY);
    CHECK(chord_edit_as_loaded(&e));
    e.detail = e.on_key = 1; /* another key is the same progression, another mode is not */
    e.column = KEY_ROOT;
    CHECK(chord_undo(&e) && chord_edit_as_loaded(&e) && chord_detail_change(&e, 1) == CHORD_DONE && chord_edit_as_loaded(&e));
    e.column = KEY_MODE;
    CHECK(chord_detail_change(&e, 1) == CHORD_DONE && !chord_edit_as_loaded(&e));
    CHECK(chord_undo(&e));
    e.detail = e.on_key = 0;
    chord_edit_open(&e, &now, 11);
    chord_load(&e, CHORD_SOURCE_EMPTY);
    CHECK(e.now.count == 0 && e.now.key_root == 9 && chord_undo(&e) && e.now.count == count && e.now.source == 11);
    char line[96];
    chord_source_text((chord_key){ 0, SC_MODE_MAJOR }, CHORD_SOURCE_DEMO, line, sizeof line);
    CHECK(!strncmp(line, "Am Fadd9 C G7", 14));
    chord_source_text((chord_key){ 0, SC_MODE_MAJOR }, CHORD_SOURCE_EMPTY, line, sizeof line);
    CHECK(!line[0]);

    /* a song without chords is kept as one, and is silent rather than broken */
    chord_load(&e, CHORD_SOURCE_EMPTY);
    band_build(&b, &e, 0, &now);
    band_to_doc(&b, &e, &now, 0, "Blank", &d);
    band_from_doc(&d, &b2, &e2, &back, &muted);
    CHECK(back.chord_count == 0 && e2.now.source == CHORD_SOURCE_EMPTY);
}

/* A style's progression in a song: as it was opened with, and in another key. */
static void test_style_song(void)
{
    static char text[SONG_TEXT_MAX];
    static chord_edit e, e2;
    static song_doc d, d2;
    static sc_song now, back;
    static chord_line l[CHORD_LINES_MAX];
    song_report r;
    band_state b, b2;
    uint32_t muted;
    fresh("", "", 0);
    for (int style = 0; style < sc_style_count(); ++style)
        for (int i = 0; i < sc_style_prog_count(style); ++i) {
            const int source = sc_style_prog_at(style, i);
            chord_edit_init(&e);
            chord_load(&e, source);
            e.now.key_root = (uint8_t)(i % 12);
            band_init(&b, i % SC_ENGINE_COUNT);
            band_restyle(&b, style);
            memset(&now, 0, sizeof now);
            now.tempo_bpm = 101.0f;
            band_build(&b, &e, 0, &now);
            band_to_doc(&b, &e, &now, 0, "One", &d);
            const size_t n = song_write(&d, text, sizeof text);
            CHECK(n > 0 && song_read(&d2, text, n, &r) && !r.warnings);
            band_from_doc(&d2, &b2, &e2, &back, &muted);
            CHECK(e2.now.source == source && chord_edit_as_loaded(&e2) && e2.now.key_root == i % 12);
            CHECK(chord_lines_at(l, chord_lines(&s, b2.style, l), &e2) == 1 + i);
        }
}

/* ---- With files -------------------------------------------------------------------------- */

typedef struct desk { /* what main.c has of a song */
    band_state band;
    chord_edit chords;
    sc_song    song;
    uint32_t   muted;
} desk;

static song_job job;

static void look(const desk *k, double now)
{
    uint64_t h = 5381;
    const size_t n = text_of(&k->band, &k->chords, &k->song, k->muted, text_a);
    for (size_t i = 0; i < n; ++i)
        h = h * 33u + (unsigned char)text_a[i];
    session_content(&s, h, now);
}

/* Lets the session do what it wants to until it wants nothing more; the last thing it had to say. */
static session_say work(desk *k, double now)
{
    session_say said = SAY_NOTHING;
    look(k, now);
    while (session_next(&s, now, 0, k->song.key_root, k->song.key_mode, &job.order) > TASK_NONE &&
           job.order.task != TASK_NEW) {
        if (job.order.task == TASK_SAVE || job.order.task == TASK_SAVE_NEW)
            band_to_doc(&k->band, &k->chords, &k->song, k->muted, job.order.name, &job.doc);
        song_job_run(&job);
        if (job.order.task == TASK_LIST)
            session_listed(&s, job.list, job.count);
        const session_say what = session_done(&s, job.result, job.info.file[0] ? &job.info : NULL, job.report.warnings, now);
        if (what == SAY_OPENED)
            band_from_doc(&job.doc, &k->band, &k->chords, &k->song, &k->muted);
        look(k, now);
        if (what != SAY_NOTHING)
            said = what;
    }
    return said;
}

static void forget(void)
{
    static const char *const file[] = { "c-major-1.song", "c-major-2.song", "d-minor-1.song", "last-song.txt",
        "broken.song", "long.song", "long-2.song", "hand.song", "slip.song.txt", "tune.song", "tune-2.song", "tune-3.song", "deleted/tune.song", "deleted/c-major-1.song", "deleted/c-major-2.song", "deleted/broken.song", "deleted/d-minor-1.song" };
    char p[256];
    for (size_t i = 0; i < sizeof file / sizeof file[0]; ++i) {
        snprintf(p, sizeof p, "%s/%s", DIR_SONGS, file[i]);
        remove(p);
    }
    rmdir(DIR_SONGS "/deleted");
    rmdir(DIR_SONGS);
}

static void leave(const char *file)
{
    char p[256];
    snprintf(p, sizeof p, "%s/%s", DIR_SONGS, file);
    FILE *f = fopen(p, "wb");
    CHECK(f != NULL);
    if (f)
        fputs("half a so", f), fclose(f);
}

static int takes_away(const char *file) /* removes it; whether it was there */
{
    char p[256];
    snprintf(p, sizeof p, "%s/%s", DIR_SONGS, file);
    return remove(p) == 0;
}

/* Saves that a power cut broke off: gone after the first list, and never in one. */
static void test_left_over(void)
{
    const unsigned long own = (unsigned long)getpid();
    char other[64], last[64], mine[64];
    snprintf(other, sizeof other, "c-major-1.song.%lu.tmp", own + 1);
    snprintf(last, sizeof last, "last-song.txt.%lu.tmp", own + 10);
    snprintf(mine, sizeof mine, "c-major-1.song.%lu.tmp", own);
    forget();
    CHECK(song_sweep(DIR_SONGS, SONG_LAST_FILE) == 0); /* no folder yet */
    CHECK(song_folder(DIR_SONGS) && song_folder(DIR_SONGS "/a.song.7.tmp"));
    leave(other), leave(last), leave(mine), leave("old.song.tmp"), leave("notes.tmp"), leave("a.7.tmp"), leave("b.song");

    static song_job j;
    memset(&j, 0, sizeof j);
    snprintf(j.dir, sizeof j.dir, "%s", DIR_SONGS);
    j.order.task = TASK_LIST;
    song_job_run(&j);
    CHECK(j.result == SONG_OK && j.count == 1 && !strcmp(j.list[0].file, "b.song"));
    CHECK(!takes_away(other) && !takes_away(last) && !takes_away("old.song.tmp"));

    leave(other); /* once is enough: nothing breaks off while the app runs */
    song_job_run(&j);
    CHECK(j.count == 1);
    CHECK(takes_away(other) && takes_away(mine) && takes_away("notes.tmp") && takes_away("a.7.tmp") && takes_away("b.song"));
    CHECK(rmdir(DIR_SONGS "/a.song.7.tmp") == 0);
    forget();
}

static size_t bytes(const char *path, unsigned char **out)
{
    FILE *f = fopen(path, "rb");
    *out = NULL;
    if (!f)
        return 0;
    fseek(f, 0, SEEK_END);
    const size_t n = (size_t)ftell(f);
    rewind(f);
    *out = malloc(n + 1);
    const size_t got = *out ? fread(*out, 1, n, f) : 0;
    fclose(f);
    return got;
}

static int same_file(const char *a, const char *b)
{
    unsigned char *x, *y;
    const size_t n = bytes(a, &x), m = bytes(b, &y);
    const int same = n > 44 && n == m && !memcmp(x, y, n);
    free(x);
    free(y);
    return same;
}

static void put_file(const char *file, const char *text)
{
    char p[256];
    snprintf(p, sizeof p, "%s/%s", DIR_SONGS, file);
    FILE *f = fopen(p, "wb");
    CHECK(f != NULL);
    if (f)
        fputs(text, f), fclose(f);
}

static int file_is(const char *file, const char *text)
{
    char p[256];
    unsigned char *x;
    snprintf(p, sizeof p, "%s/%s", DIR_SONGS, file);
    const size_t n = bytes(p, &x);
    const int same = x && n == strlen(text) && !memcmp(x, text, n);
    free(x);
    return same;
}

/* A deleted song comes back as the file it was, whatever is in it, also when its name has been taken;
 * and a song this build does not understand completely is never written over. */
static void test_whole_files(void)
{
#define NEWER "sidecartridge song 1.0\nname = Tune\ntempo = 90\nkey = C major\nglow = 7 # not known here\n\n[chords]\nchord = 1\n\nend\n"
#define PLAIN "sidecartridge song 1.0\nname = Tune\ntempo = 91\nkey = C major\n\n[chords]\nchord = 4\n\nend\n"
#define SPOILT "sidecartridge song 1.0\ntempo = lots\nend\n"
    static desk k;
    static const char *const old[] = { NEWER, PLAIN, SPOILT };
    forget();
    CHECK(song_folder(DIR_SONGS));
    snprintf(job.dir, sizeof job.dir, "%s", DIR_SONGS);
    memset(&k, 0, sizeof k);
    band_init(&k.band, SC_ENGINE_CHIP);
    chord_edit_init(&k.chords);
    band_build(&k.band, &k.chords, 0, &k.song);
    for (int i = 0; i < 3; ++i) {
        put_file("tune.song", old[i]);
        session_init(&s, 1);
        work(&k, 0.0);
        session_ask(&s, ASK_DELETE, "tune.song");
        CHECK(work(&k, 1.0) == SAY_DELETED);
        put_file("tune.song", PLAIN);
        put_file("tune-2.song", PLAIN);
        session_ask(&s, ASK_RESTORE, NULL);
        CHECK(work(&k, 2.0) == SAY_RESTORED && !strcmp(s.list[0].file, "tune-3.song") && s.list[0].bad == (i == 2));
        CHECK(file_is("tune-3.song", old[i]) && file_is("tune.song", PLAIN) && file_is("tune-2.song", PLAIN));
        CHECK(!takes_away("deleted/tune.song") && takes_away("tune-3.song") && takes_away("tune-2.song"));
    }

    /* opened and changed: it goes into a copy, and the file keeps what we do not know */
    put_file("tune.song", NEWER);
    session_ask(&s, ASK_OPEN, "tune.song");
    CHECK(work(&k, 3.0) == SAY_OPENED && s.foreign);
    k.song.tempo_bpm = 120.0f;
    look(&k, 4.0);
    CHECK(work(&k, 1e5) == SAY_KEPT && !strcmp(s.file, "tune-2.song") && file_is("tune.song", NEWER));
    CHECK(takes_away("tune-2.song") && takes_away("tune.song"));
    forget();
}

/* A file print as the Print page makes it. */
static void print_it(const desk *k, char path[PRINT_PATH_MAX])
{
    static save_job a;
    print_page p;
    print_page_init(&p);
    p.to_file = 1;
    p.loops = 0;
    p.drums = 1;
    save_job_set(&a, &p, &k->song, k->muted, sc_style_id(k->band.style), DIR_OUT);
    CHECK(save_job_run(&a) == SAVE_OK);
    snprintf(path, PRINT_PATH_MAX, "%s/%s", DIR_OUT, a.name);
}

static void test_files(const char *render)
{
    static desk k, k2;
    static const int8_t face[4] = { BTN_SOUTH, BTN_WEST, BTN_NORTH, BTN_EAST };
    char before[PRINT_PATH_MAX], after[PRINT_PATH_MAX], all[PRINT_PATH_MAX], cmd[1400];
    sc_chord heard;
    forget();
    memset(&job, 0, sizeof job);
    snprintf(job.dir, sizeof job.dir, "%s", DIR_SONGS);
    CHECK(song_job_last(&job) == LAST_FIRST_TIME && !job.count);

    /* four chords written from nothing, a style, two players muted */
    band_init(&k.band, SC_ENGINE_FM);
    for (int i = 0; i < sc_style_count(); ++i)
        if (!strcmp(sc_style_id(i), "soul"))
            k.band.style = i;
    chord_edit_init(&k.chords);
    k.song.tempo_bpm = 0.0f;
    session_init(&s, 1);
    band_build(&k.band, &k.chords, 0, &k.song);
    work(&k, 0.0);
    CHECK(s.listed && !s.file[0]);
    chord_load(&k.chords, CHORD_SOURCE_EMPTY);
    for (int i = 0; i < 4; ++i)
        CHECK(chord_place(&k.chords, face[i], 0, 0, i == 1 ? chord_colour_of(BTN_UP) : chord_colour_of(-1), &heard) == CHORD_DONE);
    k.band.take = 3;
    k.song.tempo_bpm = 97.0f;
    band_build(&k.band, &k.chords, 0, &k.song);
    print_it(&k, all);
    k.muted = 1u << SC_SEAT_BASS | 1u << 7;
    print_it(&k, before);
    CHECK(!same_file(all, before));
    CHECK(work(&k, 1000.0) == SAY_NOTHING && !s.file[0]); /* too soon */
    work(&k, 9000.0);
    CHECK(!strcmp(s.file, "c-major-1.song") && !session_dirty(&s));

    /* the next start finds it, and it is the same in every byte that is heard */
    CHECK(song_job_last(&job) == LAST_FOUND && job.count == 1 && !job.report.warnings);
    band_from_doc(&job.doc, &k2.band, &k2.chords, &k2.song, &k2.muted);
    CHECK(k2.muted == k.muted && k2.chords.now.count == 4 && !k2.chords.undos && k2.song.tempo_bpm == 97.0f);
    print_it(&k2, after);
    CHECK(same_file(before, after));
    remove(after);
    band_build(&k2.band, &k2.chords, 0, &k2.song);
    print_it(&k2, after); /* and still after the first press */
    CHECK(same_file(before, after));
    remove(after);
    if (render) {
        snprintf(cmd, sizeof cmd, "\"%s\" --song %s/%s --print loop --loops 1 --drums -o %s/other.wav", render,
                 DIR_SONGS, s.file, DIR_OUT);
        CHECK(system(cmd) == 0);
        CHECK(same_file(before, DIR_OUT "/other.wav"));
        remove(DIR_OUT "/other.wav");
    }

    /* a copy, then the first one again: the copy keeps what was changed in it */
    session_ask(&s, ASK_COPY, NULL);
    CHECK(work(&k, 10000.0) == SAY_COPIED && !strcmp(s.file, "c-major-2.song"));
    chord_load(&k.chords, 5);
    k.muted = 0;
    band_build(&k.band, &k.chords, 0, &k.song);
    session_ask(&s, ASK_OPEN, "c-major-1.song");
    CHECK(work(&k, 10001.0) == SAY_OPENED && k.muted == k2.muted && k.chords.now.count == 4);
    print_it(&k, after);
    CHECK(same_file(before, after));
    remove(after);
    CHECK(song_job_last(&job) == LAST_FOUND && !strcmp(job.info.file, "c-major-1.song"));
    session_ask(&s, ASK_OPEN, "c-major-2.song");
    CHECK(work(&k, 10002.0) == SAY_OPENED && k.muted == 0 && k.chords.now.source == 5);

    /* deleted while it is open, and back */
    session_ask(&s, ASK_DELETE, "c-major-2.song");
    CHECK(work(&k, 10003.0) == SAY_DELETED && s.count == 1 && !s.file[0]);
    CHECK(song_job_last(&job) == LAST_UNKNOWN && job.count == 1);
    session_ask(&s, ASK_RESTORE, NULL);
    CHECK(work(&k, 10004.0) == SAY_RESTORED && s.count == 2);
    session_ask(&s, ASK_DELETE, "c-major-2.song"); /* twice under one name */
    CHECK(work(&k, 10005.0) == SAY_DELETED);

    /* the chords of another song: with their lengths and its mode, in this key and band, and back again */
    CHECK(session_ask(&s, ASK_OPEN, "c-major-1.song") && work(&k, 10006.0) == SAY_OPENED);
    k.chords.now.chord[1].length_16ths = 24;
    k.chords.now.chord[2].push = SC_PUSH_8TH;
    k.chords.now.chord[2].top_tone = 1;
    k.chords.now.key_mode = SC_MODE_DORIAN;
    band_build(&k.band, &k.chords, 0, &k.song);
    session_ask(&s, ASK_SAVE, NULL);
    CHECK(work(&k, 10007.0) == SAY_SAVED && s.count == 1 && s.list[0].sixteenths == 72 && s.list[0].mode == SC_MODE_DORIAN);
    chord_edit_init(&k2.chords);
    k2.chords.now.key_root = 7;
    const chord_song was = k2.chords.now;
    chord_take(&k2.chords, s.list[0].chord, s.list[0].chords, s.list[0].mode);
    k2.song.tempo_bpm = 141.0f;
    band_build(&k2.band, &k2.chords, 0, &k2.song);
    CHECK(k2.song.chord_count == 4 && k2.song.key_root == 7 && k2.song.key_mode == SC_MODE_DORIAN && k2.song.tempo_bpm == 141.0f);
    CHECK(!memcmp(k2.song.chords, k.song.chords, 4 * sizeof k.song.chords[0]) && k2.band.take == 3);
    chord_take(&k2.chords, s.list[0].chord, 1, SC_MODE_MINOR); /* leafing through several is one step */
    CHECK(chord_undo(&k2.chords) && !memcmp(&k2.chords.now, &was, sizeof was) && !chord_undo(&k2.chords));

    /* written on a computer: nothing but tempo, key and chords. The ready band sits down to it */
    FILE *f = fopen(DIR_SONGS "/hand.song", "wb");
    if (f) {
        fputs("sidecartridge song 1.0\r\ntempo = 84\r\nkey = D minor\r\n\r\n[chords]\r\nchord = 1\r\n"
              "chord = 4 length=8\r\nchord = 5 seventh=b7 length=8\r\n\r\nend\r\n", f);
        fclose(f);
    }
    f = fopen(DIR_SONGS "/slip.song.txt", "wb");
    if (f) {
        fputs("sidecartridge song 1.0\ntempo = 84\nkey = C major\n[chords]\nchord = 1\nend\n", f);
        fclose(f);
    }
    session_reread(&s);
    work(&k, 10008.0);
    int hand = -1, slip = -1;
    for (int i = 0; i < s.count; ++i) {
        if (!strcmp(s.list[i].file, "hand.song")) hand = i;
        if (!strcmp(s.list[i].file, "slip.song.txt")) slip = i;
    }
    CHECK(s.count == 3 && hand >= 0 && slip >= 0);
    CHECK(hand >= 0 && !s.list[hand].bad && s.list[hand].sixteenths == 32 && !strcmp(s.list[hand].name, "hand"));
    CHECK(slip >= 0 && s.list[slip].bad && !strcmp(s.list[slip].name, "slip.song.txt") && !strcmp(s.list[slip].why, "rename to .song"));
    session_ask(&s, ASK_OPEN, "hand.song");
    CHECK(work(&k, 10009.0) == SAY_OPENED && k.song.tempo_bpm == 84.0f && k.song.key_root == 2 && k.song.chord_count == 3);
    CHECK(!s.foreign && !session_dirty(&s)); /* the file stays as it was typed until something is changed */
    desk ready = { .song.tempo_bpm = 84.0f };
    band_init(&ready.band, SC_ENGINE_CHIP);
    ready.band.own_fills = 0; /* a file that does not speak of them */
    chord_edit_open(&ready.chords, &k.song, -1);
    band_build(&ready.band, &ready.chords, 0, &ready.song);
    text_of(&k.band, &k.chords, &k.song, 0, text_a);
    text_of(&ready.band, &ready.chords, &ready.song, 0, text_b);
    CHECK(!strcmp(text_a, text_b) && k.song.seats[SC_SEAT_CHORDS].enabled && k.song.seats[SC_SEAT_BASS].enabled);
    session_ask(&s, ASK_OPEN, "c-major-1.song");
    work(&k, 10010.0);
    remove(DIR_SONGS "/hand.song");
    remove(DIR_SONGS "/slip.song.txt");
    /* everybody sent away by hand is another thing: they stay away */
    static song_doc nobody;
    desk *e = &ready;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        e->band.chair_role[i] = CHAIR_NOBODY;
    band_build(&e->band, &e->chords, 0, &e->song);
    band_to_doc(&e->band, &e->chords, &e->song, 0, "Nobody", &nobody);
    band_from_doc(&nobody, &e->band, &e->chords, &e->song, &e->muted);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        CHECK(!e->song.seats[i].enabled);

    /* a broken file is in the list, does not open, and does not stop the app */
    f = fopen(DIR_SONGS "/broken.song", "wb");
    if (f) {
        fputs("this is no song\n", f);
        fclose(f);
    }
    f = fopen(DIR_SONGS "/last-song.txt", "wb");
    if (f) {
        fputs("broken.song\r\n", f);
        fclose(f);
    }
    CHECK(song_job_last(&job) == LAST_BROKEN && job.count == 1);
    f = fopen(DIR_SONGS "/last-song.txt", "wb");
    if (f) {
        fputs("../elsewhere.song\n", f); /* never outside the folder */
        fclose(f);
    }
    CHECK(song_job_last(&job) == LAST_UNKNOWN);
    session_init(&s, 1);
    work(&k, 0.0);
    const int b = s.count == 2 && s.list[1].bad; /* where it is: the two may be of the same second */
    CHECK(s.count == 2 && s.list[b].bad && !strcmp(s.list[b].name, "broken") && !s.list[!b].bad && s.list[!b].chords == 4);
    CHECK(!strncmp(s.list[b].why, "line 1: ", 8) && s.list[b].why[8]);
    session_ask(&s, ASK_OPEN, "broken.song");
    CHECK(work(&k, 1.0) == SAY_NOT_OPENED && k.chords.now.count == 4);

    /* as many chords as there can be: opened whole, saved in place, and printed as before */
    song_doc_init(&job.doc);
    snprintf(job.doc.name, sizeof job.doc.name, "Long");
    job.doc.song.chord_count = SC_MAX_CHORDS;
    for (int i = 0; i < SC_MAX_CHORDS; ++i) {
        const sc_slot slot = { (uint8_t)(i % 7), 0, 0, 0, 0, 0, 0, 0 };
        job.doc.song.chords[i] = chord_make(&slot);
        job.doc.song.chords[i].length_16ths = (uint16_t)(i % 3 ? 2 : 4); /* short: it is printed three times */
    }
    sc_song_compile(&job.doc.song);
    CHECK(song_save(DIR_SONGS "/long.song", &job.doc, false) == SONG_OK);
    session_init(&s, 1);
    work(&k, 0.0);
    session_ask(&s, ASK_OPEN, "long.song");
    CHECK(work(&k, 1.0) == SAY_OPENED && !s.foreign && !session_dirty(&s));
    CHECK(k.song.chord_count == 32 && k.chords.now.count == 32);
    const sc_song opened = k.song;
    band_build(&k.band, &k.chords, 0, &k.song); /* the first press changes no chord */
    CHECK(k.song.chord_count == 32 && !memcmp(opened.chords, k.song.chords, sizeof opened.chords) &&
          !memcmp(opened.frames, k.song.frames, sizeof opened.frames));
    k.chords.cursor = 30;
    k.chords.advance = 0;
    CHECK(chord_place(&k.chords, BTN_NORTH, 0, 0, COLOUR_NINTH, &heard) == CHORD_DONE);
    band_build(&k.band, &k.chords, 0, &k.song);
    look(&k, 1000.0);
    CHECK(work(&k, 9000.0) == SAY_NOTHING && !strcmp(s.file, "long.song") && !session_dirty(&s)); /* saves itself, to its own file */
    char p1[PRINT_PATH_MAX], p2[PRINT_PATH_MAX];
    print_it(&k, p1);
    session_ask(&s, ASK_OPEN, "c-major-1.song");
    CHECK(work(&k, 9001.0) == SAY_OPENED && k.song.chord_count == 4);
    session_ask(&s, ASK_OPEN, "long.song");
    CHECK(work(&k, 9002.0) == SAY_OPENED && k.song.chord_count == 32 && k.song.chords[30].h[0] == heard.h[0]);
    print_it(&k, p2);
    CHECK(same_file(p1, p2));
    remove(p1);
    remove(p2);

    /* deleted and brought back: the next start finds the song that is open again, and only that one */
    session_ask(&s, ASK_DELETE, "long.song");
    CHECK(work(&k, 9003.0) == SAY_DELETED && !s.file[0]);
    session_ask(&s, ASK_RESTORE, NULL);
    CHECK(work(&k, 9004.0) == SAY_RESTORED && !strcmp(s.file, "long.song") && !session_dirty(&s));
    CHECK(song_job_last(&job) == LAST_FOUND && !strcmp(job.info.file, "long.song"));
    session_ask(&s, ASK_DELETE, "c-major-1.song");
    CHECK(work(&k, 9005.0) == SAY_DELETED);
    session_ask(&s, ASK_RESTORE, NULL);
    CHECK(work(&k, 9006.0) == SAY_RESTORED && !strcmp(s.file, "long.song"));
    CHECK(song_job_last(&job) == LAST_FOUND && !strcmp(job.info.file, "long.song"));

    /* another song than the open one, but the last one all the same: a new song is not one yet. The next
     * start looks for no song that is gone; brought back, it is the last one again */
    session_ask(&s, ASK_NEW, NULL);
    work(&k, 9007.0);
    session_adopt(&s, "", "", 0);
    look(&k, 9007.0);
    session_ask(&s, ASK_DELETE, "c-major-1.song");
    CHECK(work(&k, 9008.0) == SAY_DELETED && song_job_last(&job) == LAST_FOUND && !strcmp(job.info.file, "long.song"));
    session_ask(&s, ASK_DELETE, "long.song");
    CHECK(work(&k, 9009.0) == SAY_DELETED && song_job_last(&job) != LAST_BROKEN);
    session_ask(&s, ASK_RESTORE, NULL);
    CHECK(work(&k, 9010.0) == SAY_RESTORED && !s.file[0]);
    CHECK(song_job_last(&job) == LAST_FOUND && !strcmp(job.info.file, "long.song"));

    /* no folder can be made: told, and nothing is lost */
    session_init(&s, 1);
    work(&k, 0.0);
    snprintf(job.dir, sizeof job.dir, "%s/last-song.txt/songs", DIR_SONGS);
    session_ask(&s, ASK_SAVE, NULL);
    CHECK(work(&k, 2.0) == SAY_NOT_SAVED && !s.file[0]);
    remove(before);
    remove(all);
    remove(DIR_OUT "/prints.txt"); /* what the prints note about themselves */
    rmdir(DIR_OUT);
    forget();
}

/* ---- Prints of the lead's notes with nobody in his chair ------------------------------- */

static void notes_of(const sc_song *g, uint8_t what, const char *style, char path[PRINT_PATH_MAX])
{
    static save_job a;
    print_page p;
    print_page_init(&p);
    p.what = what;
    p.apart = 0;
    save_job_set(&a, &p, g, 0, style, DIR_OUT);
    CHECK(save_job_run(&a) == SAVE_OK);
    snprintf(path, PRINT_PATH_MAX, "%s", a.name); /* of a set the first: they are made in one go */
}

/* Removes the prints named in the notes, those of sc_render under the same names, and the notes. */
static void clear_prints(void)
{
    char line[512];
    FILE *f = fopen(DIR_OUT "/prints.txt", "r");
    while (f && fgets(line, sizeof line, f)) {
        char *end = strstr(line, " |"), file[PRINT_PATH_MAX];
        if (end) {
            *end = 0;
            snprintf(file, sizeof file, "%s/%.200s", DIR_OUT, line);
            remove(file);
            snprintf(file, sizeof file, "%s/%.200s", DIR_OTHER, line);
            remove(file);
        }
    }
    if (f)
        fclose(f);
    remove(DIR_OUT "/prints.txt");
}

/* Slices with sound after the bar the note has, in a file of 24-bit stereo. */
static uint32_t slices_with_tail(const char *path, const sc_shots_plan *q)
{
    FILE *f = fopen(path, "rb");
    uint32_t n = 0;
    CHECK(f != NULL);
    for (uint32_t k = 0; f && k < q->slices / q->files; ++k) {
        unsigned char x[6];
        int sound = 0;
        fseek(f, (long)(44u + 6u * (k * q->slice_frames + q->hit_frames)), SEEK_SET);
        for (uint64_t i = q->hit_frames; i < q->slice_frames && !sound && fread(x, 1, 6, f) == 6; ++i)
            sound = x[0] || x[1] || x[2] || x[3] || x[4] || x[5];
        n += (uint32_t)sound;
    }
    if (f)
        fclose(f);
    return n;
}

static int go_on(void *user, int count)
{
    (void)user;
    (void)count;
    return 1;
}

/* What West plays on the page is what is saved with a file for each, and what sc_render saves. */
static void effects_heard(const char *render, const sc_song *g, const char *style)
{
    static save_job a;
    static tryout t;
    static wav_file w;
    char sound[SC_PRINT_NAME_MAX], path[PRINT_PATH_MAX + 64], cmd[1400];
    print_page p;
    print_page_init(&p);
    p.what = WHAT_EFFECTS;
    p.apart = 1u << p.what;
    save_job_set(&a, &p, g, 0, style, DIR_OUT);
    CHECK(save_job_run(&a) == SAVE_OK && a.files == 8 && a.folders == 1);
    CHECK(tryout_set(&t, &p, g, 0, style, PRINT_FILE_RATE) && tryout_make(&t, go_on, NULL) && t.n == 8);
    if (render) {
        snprintf(cmd, sizeof cmd, "\"%s\" --song %s/empty.song --print effect-shots --separate --out-dir %s", render,
                 DIR_OUT, DIR_OTHER);
        CHECK(system(cmd) == 0);
    }
    for (int i = 0; i < t.n; ++i) {
        a.job.file = (uint32_t)i;
        print_job_name(sound, &a.job, &a.song, PRINT_FILE_RATE, NULL);
        snprintf(path, sizeof path, "%s/%s%s.wav", DIR_OUT, a.name, sound);
        CHECK(wav_open(&w, DIR_OUT "/heard.wav", PRINT_FILE_RATE, PRINT_FILE_BITS, 1) == WAV_OK);
        for (uint32_t at = 0; at < t.len[i]; at += 256u)
            CHECK(wav_put(&w, t.pcm + 2u * (t.from[i] + at), t.len[i] - at < 256u ? t.len[i] - at : 256u));
        CHECK(wav_close(&w) == 0 && same_file(path, DIR_OUT "/heard.wav"));
        remove(DIR_OUT "/heard.wav");
        if (render) {
            char other[PRINT_PATH_MAX + 64];
            snprintf(other, sizeof other, "%s/%s%s.wav", DIR_OTHER, a.name, sound);
            CHECK(same_file(path, other));
            remove(other);
        }
        remove(path);
    }
    tryout_free(&t);
    a.name[strlen(a.name) - 1] = '\0';
    snprintf(path, sizeof path, "%s/%s", DIR_OUT, a.name);
    CHECK(rmdir(path) == 0);
    snprintf(path, sizeof path, "%s/%s", DIR_OTHER, a.name);
    CHECK(!render || rmdir(path) == 0);
    clear_prints();
}

/* A live print with a phrase played on this seat: the print and the line alone, by name. */
static void live_with(const sc_song *g, int seat, const char *style, char mix[PRINT_PATH_MAX], char line[PRINT_PATH_MAX])
{
    static const uint8_t note[4] = { 72, 74, 76, 79 };
    static save_job j;
    print_page p;
    print_job want;
    print_page_init(&p);
    print_page_job(&p, g, 0, NULL, &want);
    memset(&j, 0, sizeof j);
    for (int i = 0; i < 4; ++i) {
        sc_played *k = &j.played[2 * i];
        k[0].at = 1000 + 30000 * i;
        k[1].at = k[0].at + 12000;
        k[0].type = SC_CMD_NOTE_ON;
        k[1].type = SC_CMD_NOTE_OFF;
        k[0].seat = k[1].seat = (uint8_t)seat;
        k[0].pitch = k[1].pitch = note[i];
        k[0].velocity = 50000;
    }
    CHECK(save_job_live(&j, &want, g, 48000u, 8, style, DIR_OUT));
    CHECK(save_job_run(&j) == SAVE_OK && j.line[0]);
    snprintf(mix, PRINT_PATH_MAX, "%s/%s", DIR_OUT, j.name);
    snprintf(line, PRINT_PATH_MAX, "%s/%s", DIR_OUT, j.line);
}

/* Nobody sits in the lead's chair, or a pad does: his notes and the effects print as with a lead seated, as
 * sc_render makes them from the song's file, and as he is heard when somebody plays the melody.
 * The sample is quicker songs and each thing once: lead notes and a live print with an empty chair and an echo,
 * the effects with a pad in the chair, chord notes in a style that has neither echo nor room. */
static void test_no_lead(const char *render)
{
    static const struct { const char *style; int engine, echo, room, tape, take; } k[] = {
        { "reggae", SC_ENGINE_FM, 1, 0, 0, 0 }, { "jazz", SC_ENGINE_CHIP, 0, 1, 0, 0 },
        { "synthwave", SC_ENGINE_SID, 1, 1, 40, 0 }, { "funk", SC_ENGINE_QUAD, 0, 0, 0, 0 },
        { "reggae", SC_ENGINE_WAVE, 1, 0, 40, 3 }
    };
    static const struct { uint8_t what, kind; const char *word; } kinds[] = {
        { WHAT_LEAD_NOTES, SC_SHOTS_LEAD_NOTES, "lead-notes" }, { WHAT_CHORD_NOTES, SC_SHOTS_CHORD_NOTES, "chord-notes" },
        { WHAT_EFFECTS, SC_SHOTS_EFFECTS, "effect-shots" }
    };
    static chord_edit e;
    static sc_song seated, empty, print, dry;
    static song_doc d;
    char name[PRINT_PATH_MAX], path[PRINT_PATH_MAX + 32], other[PRINT_PATH_MAX + 32], cmd[1400];
    band_state b;
    mkdir(DIR_OUT, 0777);
    mkdir(DIR_OTHER, 0777);
    chord_edit_init(&e);
    for (int turn = 0; turn < 2 * (int)(sizeof k / sizeof k[0]); ++turn) {
        const int i = turn / 2, pad = turn % 2, wet = k[i].echo || k[i].room;
        if (pad && i != 0 && i != 2) /* twice is enough */
            continue;
        if (!g_all && i != 0 && i != 3)
            continue;
        const int only = i ? 1 : pad ? 2 : 0; /* of the kinds, in the sample */
        band_init(&b, k[i].engine);
        for (int st = 0; st < sc_style_count(); ++st)
            if (!strcmp(sc_style_id(st), k[i].style))
                b.style = st;
        b.tape = k[i].tape;
        b.take = k[i].take;
        memset(&seated, 0, sizeof seated);
        memset(&empty, 0, sizeof empty);
        if (!g_all)
            seated.tempo_bpm = empty.tempo_bpm = 180.0f;
        band_build(&b, &e, 0, &seated);
        b.chair_role[SC_SEAT_LEAD] = pad ? SC_SEAT_SECTION : CHAIR_NOBODY;
        band_build(&b, &e, 0, &empty);
        CHECK(sc_song_find_seat(&empty, SC_SEAT_LEAD) < 0);
        int at = SC_SEAT_LEAD; /* the free seat he plays on */
        while (at < SC_MAX_SEATS - 1 && empty.seats[at].enabled)
            ++at;
        CHECK(!empty.seats[at].enabled && (at != SC_SEAT_LEAD) == pad);
        print = empty;
        band_lead_make(&b, &print, &print.seats[at]);
        const sc_seat *l = &print.seats[at], *was = &seated.seats[SC_SEAT_LEAD];
        CHECK(l->role == SC_SEAT_LEAD && l->enabled && !l->print && (l->echo > 0) == k[i].echo && (l->room > 0) == k[i].room);
        CHECK(l->echo == was->echo && l->room == was->room && l->level == was->level &&
              sc_seat_voice(l) == sc_seat_voice(was));
        band_to_doc(&b, &e, &empty, 0, "Empty", &d);
        CHECK(song_save(DIR_OUT "/empty.song", &d, 1) == SONG_OK);

        dry = print;
        dry.seats[at].echo = dry.seats[at].room = 0;
        for (int n = 0; n < 3; ++n) {
            const int fx = kinds[n].what == WHAT_EFFECTS;
            if (!g_all && n != only)
                continue;
            sc_shots_plan q, bare;
            CHECK(sc_shots_plan_make(&print, kinds[n].kind, PRINT_FILE_RATE, &q));
            CHECK(sc_shots_plan_make(&dry, kinds[n].kind, PRINT_FILE_RATE, &bare));
            CHECK(q.hit_frames == bare.hit_frames && bare.slice_frames == bare.hit_frames);
            CHECK((q.slice_frames > bare.slice_frames) == wet);
            notes_of(&print, kinds[n].what, k[i].style, name);
            snprintf(path, sizeof path, "%s/%s", DIR_OUT, name);
            /* the repeats are heard after the note's bar; a room alone is over before, but has its time */
            CHECK(fx || k[i].tape || slices_with_tail(path, &q) == (k[i].echo ? q.slices / q.files : 0u));
            if (render && !k[i].take) { /* it does not matter who prints the song; sc_render names the take as well */
                snprintf(cmd, sizeof cmd, "\"%s\" --song %s/empty.song --print %s --out-dir %s", render, DIR_OUT,
                         kinds[n].word, DIR_OTHER);
                CHECK(system(cmd) == 0);
                snprintf(other, sizeof other, "%s/%s", DIR_OTHER, name);
                CHECK(same_file(path, other));
            }
            notes_of(&seated, kinds[n].what, k[i].style, name); /* nor whether he has a chair */
            snprintf(other, sizeof other, "%s/%s", DIR_OUT, name);
            CHECK(strcmp(path, other) != 0 && same_file(path, other));
            clear_prints();
        }
        if (g_all || only == 2)
            effects_heard(k[i].take ? NULL : render, &print, k[i].style);

        if (!g_all && only != 0) {
            remove(DIR_OUT "/empty.song");
            continue;
        }

        /* played live: the line alone is that of a lead who is seated, and so is the whole when the band is the same */
        char mix[3][PRINT_PATH_MAX], line[3][PRINT_PATH_MAX];
        live_with(&print, at, k[i].style, mix[0], line[0]);
        live_with(&seated, SC_SEAT_LEAD, k[i].style, mix[1], line[1]);
        live_with(&dry, at, k[i].style, mix[2], line[2]);
        CHECK(same_file(mix[0], mix[1]) == !pad);
        CHECK(same_file(line[0], line[1]) || (pad && k[i].tape)); /* the tape does to a line what it does to the whole */
        CHECK(same_file(line[0], line[2]) == !wet && same_file(mix[0], mix[2]) == !wet);
        clear_prints();
        remove(DIR_OUT "/empty.song");
    }

    /* no lead's chair at all: there is nothing to say what he sends */
    b.chair_role[SC_SEAT_LEAD] = b.chair_role[6] = SC_SEAT_SECTION;
    band_build(&b, &e, 0, &empty);
    sc_seat live;
    band_lead_make(&b, &empty, &live);
    CHECK(live.role == SC_SEAT_LEAD && live.echo == 0 && live.room == 0);
    rmdir(DIR_OTHER);
    rmdir(DIR_OUT);
}

int main(int argc, char **argv)
{
    g_all = argc > 1;
    const char *render = g_all && strcmp(argv[1], "all") ? argv[1] : NULL;
    test_autosave();
    test_asking();
    test_home();
    test_leave();
    test_loose();
    test_chord_list();
    test_style_lines();
    test_names();
    test_meanwhile();
    test_sheets();
    test_feel_looks();
    test_band();
    test_style_song();
    test_left_over();
    test_whole_files();
    test_files(render);
    test_no_lead(render);
    printf("test_songs: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
