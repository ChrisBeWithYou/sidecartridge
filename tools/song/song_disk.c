/* Songs in files: see song_file.h. A song is written beside the old one, forced onto the card and
 * then renamed over it, so there is a whole song under the name at any moment. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L /* fileno, fsync, strcasecmp */
#endif
#include "song_file.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#include <io.h>
#define make_dir(p)      _mkdir(p)
#define same_letters(a, b) _stricmp(a, b)
#else
#include <dirent.h>
#include <fcntl.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#define make_dir(p)      mkdir(p, 0777)
#define same_letters(a, b) strcasecmp(a, b)
#endif

#define PATH_ROOM 1024

/* ---- What differs between systems ------------------------------------------------------ */

static bool there(const char *path)
{
#ifdef _WIN32
    return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
#else
    struct stat st;
    return lstat(path, &st) == 0;
#endif
}

static bool onto_card(FILE *f)
{
#ifdef _WIN32
    return _commit(_fileno(f)) == 0;
#else
    return fsync(fileno(f)) == 0 || errno == EINVAL; /* EINVAL: a file system without it */
#endif
}

/* No two running programs share it, so a second one that saves the same song has a file of its own. */
static unsigned long program_number(void)
{
#ifdef _WIN32
    return (unsigned long)GetCurrentProcessId();
#else
    return (unsigned long)getpid();
#endif
}

song_result song__take_place(const char *from, const char *to, bool replace)
{
#ifdef _WIN32
    if (MoveFileExA(from, to, MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0)))
        return SONG_OK;
    const DWORD why = GetLastError();
    return !replace && (why == ERROR_ALREADY_EXISTS || why == ERROR_FILE_EXISTS) ? SONG_EXISTS : SONG_FAILED;
#else
    /* A second name for the file, unlike a rename, never replaces another. The cards have file systems
     * without links; there it is a look and a rename, and only a second program that saves the same name
     * right between the two could be hit. */
    if (!replace && link(from, to) == 0) {
        if (unlink(from) != 0) {
            (void)unlink(to);
            return SONG_FAILED;
        }
    } else {
        if (!replace && (errno == EEXIST || there(to)))
            return SONG_EXISTS;
        if (rename(from, to) != 0)
            return SONG_FAILED;
    }
    char dir[PATH_ROOM];
    const char *slash = strrchr(to, '/');
    const size_t n = slash ? (size_t)(slash - to) + 1 : 0;
    if (n < sizeof dir) { /* the new name onto the card too; if not now, then a little later */
        memcpy(dir, to, n);
        dir[n] = 0;
        const int fd = open(n ? dir : ".", O_RDONLY);
        if (fd >= 0) {
            (void)fsync(fd);
            close(fd);
        }
    }
    return SONG_OK;
#endif
}

/* ---- One song -------------------------------------------------------------------------- */

song_result song_put(const char *path, const char *text, size_t len, bool replace)
{
    char temp[PATH_ROOM];
    const int k = snprintf(temp, sizeof temp, "%s.%lu.tmp", path, program_number());
    if (k < 0 || (size_t)k >= sizeof temp)
        return SONG_CANNOT_OPEN;
    if (!replace && there(path))
        return SONG_EXISTS;
    FILE *f = fopen(temp, "wb"); /* one left behind by a crash is of no use to anybody */
    if (!f)
        return SONG_CANNOT_OPEN;
    bool ok = fwrite(text, 1, len, f) == len && fflush(f) == 0 && onto_card(f);
    ok = fclose(f) == 0 && ok;
    const song_result res = ok ? song__take_place(temp, path, replace) : SONG_FAILED;
    if (res != SONG_OK)
        remove(temp);
    return res;
}

song_result song_save(const char *path, const song_doc *d, bool replace)
{
    if (!replace && there(path))
        return SONG_EXISTS;
    char *text = malloc(SONG_TEXT_MAX);
    const size_t len = text ? song_write(d, text, SONG_TEXT_MAX) : 0;
    const song_result res = len ? song_put(path, text, len, replace) : SONG_FAILED;
    free(text);
    return res;
}

song_result song_load(const char *path, song_doc *d, song_report *report)
{
    if (report)
        memset(report, 0, sizeof *report);
    FILE *f = fopen(path, "rb");
    if (!f)
        return SONG_CANNOT_OPEN;
    char *text = malloc(SONG_TEXT_MAX + 1u); /* one more, to see that there is more */
    const size_t len = text ? fread(text, 1, SONG_TEXT_MAX + 1u, f) : 0;
    const bool whole = text && !ferror(f);
    fclose(f);
    const bool good = whole && song_read(d, text, len, report);
    free(text);
    return good ? SONG_OK : whole ? SONG_BAD : SONG_CANNOT_OPEN;
}

song_result song_move(const char *from, const char *to)
{
    return !there(from) ? SONG_CANNOT_OPEN : song__take_place(from, to, false);
}

/* ---- A folder of songs ------------------------------------------------------------------ */

void song_file_name(char out[SONG_FILE_MAX], const char *name, int n)
{
    static const char *const taken[] = { "con", "prn", "aux", "nul" }; /* no file may be called that on some
                                                                          of the computers it is copied to */
    char s[33], number[16] = "";
    size_t k = 0;
    for (; *name && k < 32; ++name) {
        const char c = *name >= 'A' && *name <= 'Z' ? (char)(*name + 32) : *name;
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
            s[k++] = c;
        else if (k > 0 && s[k - 1] != '-' && c != '\'')
            s[k++] = '-';
    }
    while (k > 0 && s[k - 1] == '-')
        --k;
    s[k] = 0;
    bool bad = k == 0 || (k == 4 && (!strncmp(s, "com", 3) || !strncmp(s, "lpt", 3)));
    for (size_t i = 0; i < sizeof taken / sizeof taken[0]; ++i)
        bad = bad || !strcmp(s, taken[i]);
    if (n > 1)
        snprintf(number, sizeof number, "-%d", n);
    snprintf(out, SONG_FILE_MAX, "%s%s%s%s", bad ? "song" : "", bad && k ? "-" : "", s, number);
    strncat(out, SONG_FILE_EXT, SONG_FILE_MAX - 1 - strlen(out));
}

bool song_folder(const char *dir)
{
    return make_dir(dir) == 0 || errno == EEXIST;
}

song_result song_save_new(const char *dir, const song_doc *d, char *path, size_t cap)
{
    song_result res = SONG_EXISTS;
    if (!song_folder(dir))
        return SONG_CANNOT_OPEN;
    for (int n = 1; n < 1000 && res == SONG_EXISTS; ++n) {
        char file[SONG_FILE_MAX];
        song_file_name(file, d->name, n);
        const int k = snprintf(path, cap, "%s/%s", dir, file);
        if (k < 0 || (size_t)k >= cap)
            return SONG_CANNOT_OPEN;
        res = song_save(path, d, false);
    }
    return res;
}

/* Puts a name in its place in the list, if it is a song and there is room for it. */
static int insert(song_entry *out, int count, int max, const char *file)
{
    const size_t n = strlen(file), ext = strlen(SONG_FILE_EXT);
    if (n <= ext || n >= SONG_FILE_MAX || file[0] == '.' || same_letters(file + n - ext, SONG_FILE_EXT) != 0)
        return count;
    int at = count;
    while (at > 0) {
        const int order = same_letters(file, out[at - 1].file);
        if (order > 0 || (order == 0 && strcmp(file, out[at - 1].file) > 0))
            break;
        --at;
    }
    if (at >= max)
        return count;
    if (count == max)
        --count;
    memmove(&out[at + 1], &out[at], (size_t)(count - at) * sizeof out[0]);
    memcpy(out[at].file, file, n + 1);
    return count + 1;
}

int song_list(const char *dir, song_entry *out, int max)
{
    int count = 0;
#ifdef _WIN32
    char all[PATH_ROOM];
    struct _finddata_t found;
    const int k = snprintf(all, sizeof all, "%s/*", dir);
    if (k < 0 || (size_t)k >= sizeof all)
        return 0;
    const intptr_t h = _findfirst(all, &found);
    if (h == -1)
        return 0;
    do {
        if (!(found.attrib & _A_SUBDIR))
            count = insert(out, count, max, found.name);
    } while (_findnext(h, &found) == 0);
    _findclose(h);
#else
    DIR *folder = opendir(dir);
    if (!folder)
        return 0;
    for (const struct dirent *e = readdir(folder); e; e = readdir(folder)) {
        char path[PATH_ROOM];
        struct stat st;
        const int k = snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
        if (k > 0 && (size_t)k < sizeof path && stat(path, &st) == 0 && !S_ISDIR(st.st_mode))
            count = insert(out, count, max, e->d_name);
    }
    closedir(folder);
#endif
    return count;
}

/* ---- The newest first ------------------------------------------------------------------ */

bool song_file_ends(const char *file, const char *end)
{
    const size_t n = strlen(file), k = strlen(end);
    return n > k && same_letters(file + n - k, end) == 0;
}

/* "NAME.song.N.tmp" of another process, or the same without a number. */
static bool left_over(const char *file, const char *also)
{
    char base[SONG_FILE_MAX + 32], own[24];
    size_t n = strlen(file);
    if (n >= sizeof base || !song_file_ends(file, ".tmp"))
        return false;
    memcpy(base, file, n + 1);
    base[n -= 4] = 0;
    snprintf(own, sizeof own, ".%lu", program_number());
    if (song_file_ends(base, own))
        return false;
    size_t k = n;
    while (k > 0 && base[k - 1] >= '0' && base[k - 1] <= '9')
        --k;
    if (k > 0 && k < n && base[k - 1] == '.')
        base[k - 1] = 0;
    return song_file_ends(base, SONG_FILE_EXT) || !strcmp(base, also);
}

static int sweep_one(const char *dir, const char *file, const char *also)
{
    char path[PATH_ROOM];
    const int k = snprintf(path, sizeof path, "%s/%s", dir, file);
    return k > 0 && (size_t)k < sizeof path && left_over(file, also) && remove(path) == 0;
}

int song_sweep(const char *dir, const char *also)
{
    int gone = 0;
#ifdef _WIN32
    char all[PATH_ROOM];
    struct _finddata_t found = { 0 };
    const int k = snprintf(all, sizeof all, "%s/*", dir);
    const intptr_t h = k < 0 || (size_t)k >= sizeof all ? -1 : _findfirst(all, &found);
    if (h != -1) {
        do {
            if (!(found.attrib & _A_SUBDIR))
                gone += sweep_one(dir, found.name, also);
        } while (_findnext(h, &found) == 0);
        _findclose(h);
    }
#else
    DIR *folder = opendir(dir);
    for (const struct dirent *e = folder ? readdir(folder) : NULL; e; e = readdir(folder)) {
        char path[PATH_ROOM];
        struct stat st;
        const int k = snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
        if (k > 0 && (size_t)k < sizeof path && lstat(path, &st) == 0 && S_ISREG(st.st_mode))
            gone += sweep_one(dir, e->d_name, also);
    }
    if (folder)
        closedir(folder);
#endif
    return gone;
}

typedef struct dated { long long time; } dated;

static int insert_dated(song_entry *out, dated *when, int count, int max, const char *file, long long time)
{
    if (file[0] == '.' || strlen(file) >= SONG_FILE_MAX ||
        (!song_file_ends(file, SONG_FILE_EXT) && !song_file_ends(file, SONG_FILE_SLIP)))
        return count;
    int at = count;
    while (at > 0 && (time > when[at - 1].time || (time == when[at - 1].time && strcmp(file, out[at - 1].file) < 0)))
        --at;
    if (at >= max)
        return count;
    if (count == max)
        --count;
    memmove(&out[at + 1], &out[at], (size_t)(count - at) * sizeof out[0]);
    memmove(&when[at + 1], &when[at], (size_t)(count - at) * sizeof when[0]);
    snprintf(out[at].file, sizeof out[at].file, "%s", file);
    when[at].time = time;
    return count + 1;
}

int song_list_newest(const char *dir, song_entry *out, int max)
{
    int count = 0;
    dated *when = max > 0 ? malloc((size_t)max * sizeof *when) : NULL;
    if (!when)
        return 0;
#ifdef _WIN32
    char all[PATH_ROOM];
    struct _finddata_t found = { 0 };
    const int k = snprintf(all, sizeof all, "%s/*", dir);
    const intptr_t h = k < 0 || (size_t)k >= sizeof all ? -1 : _findfirst(all, &found);
    if (h != -1) {
        do {
            if (!(found.attrib & _A_SUBDIR))
                count = insert_dated(out, when, count, max, found.name, (long long)found.time_write);
        } while (_findnext(h, &found) == 0);
        _findclose(h);
    }
#else
    DIR *folder = opendir(dir);
    for (const struct dirent *e = folder ? readdir(folder) : NULL; e; e = readdir(folder)) {
        char path[PATH_ROOM];
        struct stat st;
        const int k = snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
        if (k > 0 && (size_t)k < sizeof path && stat(path, &st) == 0 && !S_ISDIR(st.st_mode))
            count = insert_dated(out, when, count, max, e->d_name, (long long)st.st_mtime);
    }
    if (folder)
        closedir(folder);
#endif
    free(when);
    return count;
}
