/* Work on song files. See song_job.h. No SDL. */
#include "song_job.h"
#include "chord_edit.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ASIDE "deleted" /* folder in the folder: deleted songs wait here, on the card too */
#define PATH_ROOM (SONG_DIR_MAX + SONG_FILE_MAX + 16)

static void path_to(char out[PATH_ROOM], const song_job *j, const char *folder, const char *file)
{
    snprintf(out, PATH_ROOM, "%s/%s%s%s", j->dir, folder, folder[0] ? "/" : "", file);
}

/* A name in the folder and nothing else: the text comes from a file. */
static int plain(const char *file)
{
    return file[0] && file[0] != '.' && !strpbrk(file, "/\\:");
}

static int last_read(const song_job *j, char file[SONG_FILE_MAX])
{
    char path[PATH_ROOM];
    path_to(path, j, "", SONG_LAST_FILE);
    file[0] = '\0';
    FILE *f = fopen(path, "rb");
    if (!f)
        return 0;
    if (!fgets(file, SONG_FILE_MAX, f))
        file[0] = '\0';
    fclose(f);
    file[strcspn(file, "\r\n")] = '\0';
    return plain(file);
}

/* If this fails the song is safe all the same; the next start only does not find it by itself. */
static void last_write(const song_job *j, const char *file)
{
    char path[PATH_ROOM], text[SONG_FILE_MAX + 2], was[SONG_FILE_MAX];
    if (last_read(j, was) && !strcmp(was, file))
        return;
    path_to(path, j, "", SONG_LAST_FILE);
    const int n = snprintf(text, sizeof text, "%s\n", file);
    if (song_put(path, text, (size_t)n, true) != SONG_OK)
        printf("songs: cannot write %s\n", path);
}

static void info_of(song_job *j, const char *path)
{
    const char *a = strrchr(path, '/');
    song_info_make(&j->info, a ? a + 1 : path, &j->doc);
}

static void list(song_job *j)
{
    song_entry *e = calloc(SONGS_MAX, sizeof *e);
    song_doc *d = malloc(sizeof *d);
    song_report report;
    char path[PATH_ROOM];
    if (!j->swept) {
        const int gone = song_sweep(j->dir, SONG_LAST_FILE);
        j->swept = 1;
        if (gone)
            printf("songs: %d unfinished file%s of an earlier run removed\n", gone, gone == 1 ? "" : "s");
    }
    j->count = e && d ? song_list_newest(j->dir, e, SONGS_MAX) : 0;
    for (int i = 0; i < j->count; ++i) {
        song_info *o = &j->list[i];
        if (song_file_ends(e[i].file, SONG_FILE_SLIP)) { /* perhaps a song, but it was not named one */
            song_info_make(o, e[i].file, NULL);
            snprintf(o->name, sizeof o->name, "%s", e[i].file);
            snprintf(o->why, sizeof o->why, "rename to .song");
            continue;
        }
        path_to(path, j, "", e[i].file);
        const bool good = song_load(path, d, &report) == SONG_OK;
        song_info_make(o, e[i].file, good ? d : NULL);
        if (!good && report.error.line > 0)
            snprintf(o->why, sizeof o->why, "line %d: %.56s", report.error.line, report.error.text);
        else if (!good)
            snprintf(o->why, sizeof o->why, "%.70s", report.error.text[0] ? report.error.text : "the card does not give it");
    }
    j->result = SONG_OK;
    free(d);
    free(e);
}

/* The one that was put aside before under this name goes for good. */
static void set_aside(song_job *j)
{
    char from[PATH_ROOM], folder[PATH_ROOM], to[PATH_ROOM];
    path_to(from, j, "", j->order.file);
    path_to(folder, j, "", ASIDE);
    path_to(to, j, ASIDE, j->order.file);
    if (!song_folder(folder)) {
        j->result = SONG_CANNOT_OPEN;
        return;
    }
    j->result = song_move(from, to);
    if (j->result == SONG_EXISTS && remove(to) == 0)
        j->result = song_move(from, to);
    char last[SONG_FILE_MAX];
    if (j->result == SONG_OK && last_read(j, last) && !strcmp(last, j->order.file)) {
        path_to(to, j, "", SONG_LAST_FILE);
        remove(to);
        memcpy(j->was_last, last, sizeof last);
    }
}

static void bring_back(song_job *j)
{
    char from[PATH_ROOM], to[PATH_ROOM];
    path_to(from, j, ASIDE, j->order.file);
    path_to(to, j, "", j->order.file);
    j->result = song_load(from, &j->doc, &j->report);
    if (j->result == SONG_CANNOT_OPEN)
        return;
    const int read = j->result == SONG_OK; /* one that cannot be read comes back all the same */
    char name[SONG_FILE_MAX], file[SONG_FILE_MAX];
    snprintf(name, sizeof name, "%s", j->order.file);
    name[strcspn(name, ".")] = '\0';
    j->result = song_move(from, to);
    /* Somebody has its name by now: the next one that is free. The file itself comes back, never a new one
     * with what we made of it, which need not be all that is in it. */
    for (int n = 2; n < 1000 && j->result == SONG_EXISTS; ++n) {
        song_file_name(file, name, n);
        path_to(to, j, "", file);
        j->result = song_move(from, to);
    }
    const char *a = strrchr(to, '/');
    song_info_make(&j->info, a ? a + 1 : to, read ? &j->doc : NULL);
    char last[SONG_FILE_MAX];
    if (j->result == SONG_OK && read &&
        (j->order.current || (!strcmp(j->was_last, j->order.file) && !last_read(j, last))))
        last_write(j, j->info.file); /* and no other has become it since */
}

void song_job_run(song_job *j)
{
    char path[PATH_ROOM];
    memset(&j->report, 0, sizeof j->report);
    memset(&j->info, 0, sizeof j->info);
    path_to(path, j, "", j->order.file);
    switch (j->order.task) {
    case TASK_LIST:
        list(j);
        break;
    case TASK_SAVE:
    case TASK_SAVE_NEW:
        snprintf(j->doc.name, sizeof j->doc.name, "%s", j->order.name);
        if (j->order.task == TASK_SAVE)
            j->result = song_folder(j->dir) ? song_save(path, &j->doc, true) : SONG_CANNOT_OPEN;
        else
            j->result = song_save_new(j->dir, &j->doc, path, sizeof path);
        break;
    case TASK_LOAD:
        j->result = song_load(path, &j->doc, &j->report);
        break;
    case TASK_DELETE:
        set_aside(j);
        return;
    case TASK_RESTORE:
        bring_back(j);
        return;
    case TASK_HOME:
        j->last = song_job_last(j);
        j->order.task = TASK_HOME;
        j->result = SONG_OK; /* whatever there is */
        return;
    default:
        j->result = SONG_FAILED;
        return;
    }
    if (j->result == SONG_OK && j->order.task != TASK_LIST) {
        info_of(j, path);
        last_write(j, j->info.file);
    }
}

last_song song_job_last(song_job *j)
{
    char path[PATH_ROOM], file[SONG_FILE_MAX];
    song_entry any;
    memset(&j->order, 0, sizeof j->order);
    j->count = song_list_newest(j->dir, &any, 1) > 0;
    if (!last_read(j, file))
        return j->count ? LAST_UNKNOWN : LAST_FIRST_TIME;
    path_to(path, j, "", file);
    j->result = song_load(path, &j->doc, &j->report);
    if (j->result != SONG_OK)
        return LAST_BROKEN;
    info_of(j, path);
    return LAST_FOUND;
}
