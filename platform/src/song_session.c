/* The song being worked on and its file. See song_session.h. No SDL, no files. */
#include "song_session.h"
#include "chord_edit.h"

#include <stdio.h>
#include <string.h>

static void put(char *out, size_t cap, const char *s)
{
    size_t n = strlen(s);
    if (n >= cap) { /* never half a character */
        n = cap - 1;
        while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80)
            --n;
    }
    memmove(out, s, n);
    out[n] = '\0';
}

void session_init(song_session *s, int on)
{
    memset(s, 0, sizeof *s);
    s->on = on;
    s->adopt = 1;
    s->t_saved = s->t_retry = -1e9;
}

void session_adopt(song_session *s, const char *file, const char *name, int foreign)
{
    put(s->file, sizeof s->file, file);
    put(s->name, sizeof s->name, name);
    s->foreign = foreign;
    s->renamed = s->let_go = s->failed = s->orphan = s->loose = 0;
    s->t_retry = -1e9;
    s->adopt = 1;
}

void session_loose(song_session *s) { s->loose = 1; }

int session_dirty(const song_session *s)
{
    return s->on && !s->adopt && (s->now != s->saved || s->renamed);
}

/* It has something its file has not, and may be written without being asked. */
static int due(const song_session *s)
{
    return session_dirty(s) && !s->loose;
}

static int leaves(int ask) { return ask == ASK_NEW || ask == ASK_OPEN || ask == ASK_HOME; }

/* It is told now: the same again may go. */
static void told(song_session *s, int ask, const char *file)
{
    s->let_go = 1;
    s->let_ask = ask;
    put(s->let_file, sizeof s->let_file, file);
}

void session_stay(song_session *s)
{
    if (s->ask == ASK_NONE) /* else it is on its way */
        s->let_go = 0;
}

void session_leave_text(const song_session *s, char out[LEAVE_TEXT_MAX])
{
    const char *again = s->let_ask == ASK_NEW ? "NEW" : s->let_ask == ASK_HOME ? "TITLE" : "OPEN";
    char name[18];
    put(name, sizeof name, s->name[0] ? s->name : s->loose ? "THE BAND" : "THE SONG");
    if (s->loose)
        snprintf(out, LEAVE_TEXT_MAX, "%s IS NOT SAVED: %s AGAIN LEAVES IT", name, again);
    else
        snprintf(out, LEAVE_TEXT_MAX, "COULD NOT SAVE %s: %s AGAIN LEAVES IT", name, again);
}

int session_owes(const song_session *s)
{
    return due(s) && !s->let_go;
}

leave_answer session_leave(song_session *s, int ask, const char *file, int printing)
{
    if (!file)
        file = "";
    if (ask != s->let_ask || strcmp(file, s->let_file) != 0)
        session_stay(s);
    if (ask == ASK_HOME && printing)
        return LEAVE_PRINTING;
    if (!leaves(ask) || !s->loose || s->let_go || !session_dirty(s))
        return LEAVE_GO;
    told(s, ask, file);
    return LEAVE_WARN;
}

static void touched(song_session *s, int was, double now)
{
    s->t_change = now;
    s->let_go = 0;
    if (!was)
        s->t_first = now;
}

/* It is let go as it is now. */
static void let_go_now(const song_session *s, song_left *left)
{
    left->now = s->now;
    put(left->name, sizeof left->name, s->name);
}

static int changed_since(const song_session *s, const song_left *left)
{
    return session_dirty(s) && (s->now != left->now || strcmp(s->name, left->name) != 0);
}

void session_content(song_session *s, uint64_t hash, double now)
{
    if (s->adopt) {
        s->adopt = 0;
        s->now = s->saved = hash;
        return;
    }
    if (hash == s->now)
        return;
    const int was = session_dirty(s);
    s->now = hash;
    touched(s, was, now);
}

void session_rename(song_session *s, const char *name, double now)
{
    if (!name[0] || !strcmp(name, s->name))
        return;
    const int was = session_dirty(s);
    put(s->name, sizeof s->name, name);
    s->renamed = 1;
    touched(s, was, now);
}

file_state session_state(const song_session *s)
{
    if (!s->on)
        return FILE_OFF;
    if (s->task == TASK_SAVE || s->task == TASK_SAVE_NEW)
        return FILE_SAVING;
    if (s->loose)
        return s->failed ? FILE_FAILED : FILE_LOOSE;
    if (session_dirty(s))
        return s->failed ? FILE_FAILED : FILE_CHANGED;
    return s->file[0] ? FILE_SAVED : FILE_NEVER;
}

const char *session_word(file_state f)
{
    static const char *const word[] = { "SAVING IS OFF", "NOT SAVED YET", "SAVES ITSELF SOON", "SAVING", "SAVED",
                                        "NOT SAVED: CARD FULL?", "SAVE KEEPS IT" };
    return word[f];
}

int session_ask(song_session *s, int ask, const char *file)
{
    if (s->ask != ASK_NONE)
        return 0;
    s->ask = ask;
    put(s->ask_file, sizeof s->ask_file, file ? file : "");
    if (ask == ASK_NEW || ask == ASK_OPEN || ask == ASK_HOME)
        let_go_now(s, &s->left);
    return 1;
}

/* ---- Names ------------------------------------------------------------------------- */

static int lower(int c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

static int same_name(const char *a, const char *b)
{
    while (*a && lower((unsigned char)*a) == lower((unsigned char)*b))
        ++a, ++b;
    return *a == *b;
}

static void number(const song_session *s, const char *base, int from, char out[SONG_NAME_MAX])
{
    for (int n = from;; ++n) {
        snprintf(out, SONG_NAME_MAX, "%s %d", base, n);
        int taken = same_name(out, s->name);
        for (int i = 0; i < s->count && !taken; ++i)
            taken = same_name(out, s->list[i].name);
        if (!taken)
            return;
    }
}

void session_new_name(const song_session *s, int root, int mode, char out[SONG_NAME_MAX])
{
    /* in words: a file name has no place for a sharp, and a flat is only a letter there */
    static const char *const note[12] = { "C", "D flat", "D", "E flat", "E", "F", "F sharp", "G", "A flat", "A",
                                          "B flat", "B" };
    static const char *const scale[SC_MODE_COUNT] = { "major", "minor", "dorian", "mixolydian", "phrygian", "lydian",
                                                      "harmonic minor", "melodic minor", "locrian" };
    char base[SONG_NAME_MAX];
    snprintf(base, sizeof base, "%s %s", note[((root % 12) + 12) % 12],
             scale[mode >= 0 && mode < SC_MODE_COUNT ? mode : 0]);
    number(s, base, 1, out);
}

void session_copy_name(const song_session *s, const char *name, char out[SONG_NAME_MAX])
{
    char base[SONG_NAME_MAX - 8]; /* room for the number */
    put(base, sizeof base, name);
    size_t n = strlen(base), k = n;
    while (k > 0 && base[k - 1] >= '0' && base[k - 1] <= '9')
        --k;
    if (k < n && k > 1 && base[k - 1] == ' ')
        base[k - 1] = '\0';
    number(s, base, 2, out);
}

/* ---- The list ------------------------------------------------------------------------ */

void song_info_make(song_info *o, const char *file, const song_doc *d)
{
    memset(o, 0, sizeof *o);
    put(o->file, sizeof o->file, file);
    if (d && d->name[0]) {
        put(o->name, sizeof o->name, d->name);
    } else {
        put(o->name, sizeof o->name, file);
        char *dot = strrchr(o->name, '.');
        if (dot && dot != o->name)
            *dot = '\0';
    }
    if (!d) {
        o->bad = 1;
        return;
    }
    o->root = d->song.key_root;
    o->mode = d->song.key_mode;
    o->chords = d->song.chord_count;
    o->tempo = (int)(d->song.tempo_bpm + 0.5f);
    for (int i = 0; i < d->song.chord_count && i < SC_MAX_CHORDS; ++i)
        o->chord[i] = d->song.chords[i];
    o->sixteenths = chord_loop_16ths(d->song.chords, d->song.chord_count);
}

static void list_remove(song_session *s, const char *file)
{
    for (int i = 0; i < s->count; ++i)
        if (!strcmp(s->list[i].file, file)) {
            memmove(&s->list[i], &s->list[i + 1], (size_t)(s->count - i - 1) * sizeof s->list[0]);
            --s->count;
            return;
        }
}

static void list_put(song_session *s, const song_info *info)
{
    const int at = 0; /* just written, so the newest */
    list_remove(s, info->file);
    if (s->count == SONGS_MAX)
        --s->count;
    memmove(&s->list[at + 1], &s->list[at], (size_t)(s->count - at) * sizeof s->list[0]);
    s->list[at] = *info;
    ++s->count;
}

/* The same without its becoming the newest. */
static void list_renew(song_session *s, const song_info *info)
{
    for (int i = 0; i < s->count; ++i)
        if (!strcmp(s->list[i].file, info->file)) {
            s->list[i] = *info;
            return;
        }
    list_put(s, info);
}

void session_reread(song_session *s) { s->listed = 0; }

void session_listed(song_session *s, const song_info *list, int count)
{
    s->count = count > SONGS_MAX ? SONGS_MAX : count;
    memcpy(s->list, list, (size_t)s->count * sizeof s->list[0]);
    s->listed = 1;
}

/* ---- What to do ----------------------------------------------------------------------- */

static int begin(song_session *s, song_order *o, int task, const char *file, const char *name, int told)
{
    memset(o, 0, sizeof *o);
    o->task = task;
    put(o->file, sizeof o->file, file);
    put(o->name, sizeof o->name, name);
    s->task = task;
    s->told = told;
    put(s->task_file, sizeof s->task_file, file);
    return task;
}

static int save(song_session *s, song_order *o, int copy, int told, int root, int mode)
{
    char name[SONG_NAME_MAX] = "";
    int task = TASK_SAVE_NEW;
    if ((copy && s->file[0]) || s->foreign) { /* without a file there is nothing to copy: saved */
        if (s->name[0])
            session_copy_name(s, s->name, name);
    } else {
        put(name, sizeof name, s->name);
        if (s->file[0])
            task = TASK_SAVE;
    }
    if (!name[0])
        session_new_name(s, root, mode, name);
    s->writing = s->now;
    put(s->writing_name, sizeof s->writing_name, name);
    put(s->name_then, sizeof s->name_then, s->name);
    return begin(s, o, task, s->file, name, told);
}

/* The song that is open is the one deleted last. */
static int orphan(const song_session *s)
{
    return s->orphan && !s->file[0] && !s->name[0];
}

int session_next(song_session *s, double now, int hold, int root, int mode, song_order *o)
{
    const int ask = s->ask;
    memset(o, 0, sizeof *o);
    if (s->task != TASK_NONE || (s->on && s->adopt)) /* without files nobody looks at what it is */
        return TASK_NONE;
    if (!s->on) {
        s->ask = ASK_NONE;
        return o->task = ask == ASK_NEW ? TASK_NEW : ask == ASK_HOME ? TASK_HOME : TASK_NONE;
    }
    if (!s->listed)
        return begin(s, o, TASK_LIST, "", "", 0);
    switch (ask) {
    case ASK_NONE:
        break;
    case ASK_NEW:
    case ASK_OPEN:
    case ASK_HOME:
        if (session_owes(s))
            return save(s, o, 0, 0, root, mode); /* the wish stays and is carried out after it */
        s->ask = ASK_NONE;
        if (s->loose && changed_since(s, &s->left)) {
            told(s, ask, s->ask_file);
            return o->task = TASK_STAY;
        }
        let_go_now(s, &s->task_left);
        if (ask == ASK_NEW)
            return o->task = TASK_NEW;
        if (ask == ASK_HOME)
            return begin(s, o, TASK_HOME, "", "", 1);
        return begin(s, o, TASK_LOAD, s->ask_file, "", 1);
    case ASK_DELETE:
        s->ask = ASK_NONE;
        begin(s, o, TASK_DELETE, s->ask_file, "", 1);
        o->current = !strcmp(s->ask_file, s->file);
        return o->task;
    case ASK_RESTORE:
        s->ask = ASK_NONE;
        if (!s->deleted[0])
            return TASK_NONE;
        begin(s, o, TASK_RESTORE, s->deleted, "", 1);
        o->current = orphan(s);
        return o->task;
    default: /* save, copy */
        s->ask = ASK_NONE;
        return save(s, o, ask == ASK_COPY, 1, root, mode);
    }
    if (!due(s) || hold || now < s->t_retry || now - s->t_saved < SESSION_GAP_MS)
        return TASK_NONE;
    if (now - s->t_change < SESSION_SETTLE_MS && now - s->t_first < SESSION_LATEST_MS)
        return TASK_NONE;
    return save(s, o, 0, 0, root, mode);
}

int session_last(song_session *s, int root, int mode, song_order *o)
{
    memset(o, 0, sizeof *o);
    s->ask = ASK_NONE;
    return due(s) ? save(s, o, 0, 0, root, mode) : TASK_NONE;
}

static session_say save_done(song_session *s, song_result result, const song_info *info, double now)
{
    const int leaving = leaves(s->ask);
    if (result != SONG_OK || !info) {
        const int again = s->failed;
        s->failed = 1;
        s->t_retry = now + SESSION_RETRY_MS;
        if (leaving) {
            told(s, s->ask, s->ask_file);
            s->ask = ASK_NONE;
            return SAY_NOT_LEFT;
        }
        return again && !s->told ? SAY_NOTHING : SAY_NOT_SAVED;
    }
    const int kept = s->foreign, fresh = strcmp(info->file, s->file) != 0, had = s->file[0] != 0;
    s->saved = s->writing;
    if (fresh) {
        put(s->file, sizeof s->file, info->file);
        if (!strcmp(s->name, s->name_then)) /* else the player has given it another since */
            put(s->name, sizeof s->name, s->writing_name);
    }
    s->renamed = strcmp(s->name, s->writing_name) != 0;
    s->foreign = s->failed = s->let_go = s->loose = 0;
    s->t_saved = now;
    if (session_dirty(s)) /* it went on while it was being written */
        s->t_first = s->t_change;
    list_put(s, info);
    return kept ? SAY_KEPT : !s->told ? SAY_NOTHING : fresh && had ? SAY_COPIED : SAY_SAVED;
}

/* The other song is there, but this one may not go yet. */
static session_say stay(song_session *s, int ask)
{
    if (s->ask == ASK_SAVE || s->ask == ASK_COPY) /* it was meant for this one */
        return SAY_STAYED;
    if (!changed_since(s, &s->task_left))
        return SAY_NOTHING;
    if (s->ask != ASK_NONE) /* something else is wanted by now */
        return SAY_STAYED;
    if (s->loose) {
        told(s, ask, s->task_file);
        return SAY_CHANGED;
    }
    session_ask(s, ask, s->task_file);
    return SAY_STAYED;
}

session_say session_done(song_session *s, song_result result, const song_info *info, int warnings, double now)
{
    const int task = s->task, good = result == SONG_OK;
    session_say what;
    s->task = TASK_NONE;
    switch (task) {
    case TASK_SAVE:
    case TASK_SAVE_NEW:
        return save_done(s, result, info, now);
    case TASK_LOAD:
        if (!good || !info) {
            for (int i = 0; i < s->count; ++i)
                s->list[i].bad |= !strcmp(s->list[i].file, s->task_file);
            return SAY_NOT_OPENED;
        }
        if ((what = stay(s, ASK_OPEN)) != SAY_NOTHING)
            return what;
        session_adopt(s, info->file, info->name, warnings > 0);
        list_renew(s, info);
        return SAY_OPENED;
    case TASK_DELETE:
        if (!good)
            return SAY_NOT_DELETED;
        list_remove(s, s->task_file);
        put(s->deleted, sizeof s->deleted, s->task_file);
        s->orphan = 0;
        if (!strcmp(s->file, s->task_file)) { /* still open, without a file until it is changed */
            const uint64_t was = s->saved;
            session_adopt(s, "", "", s->foreign);
            s->orphan = 1;
            s->orphan_saved = was;
        }
        return SAY_DELETED;
    case TASK_RESTORE:
        if (!good || !info)
            return SAY_NOT_RESTORED;
        list_put(s, info);
        s->deleted[0] = '\0';
        if (orphan(s)) { /* the open song has its file again */
            put(s->file, sizeof s->file, info->file);
            put(s->name, sizeof s->name, info->name);
            if (!s->adopt)
                s->saved = s->orphan_saved;
        }
        s->orphan = 0;
        return SAY_RESTORED;
    case TASK_HOME:
        return stay(s, ASK_HOME);
    default:
        return SAY_NOTHING;
    }
}
