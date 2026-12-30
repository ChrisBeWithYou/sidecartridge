#include "note_script.h"

#include "song_file.h"

#include <stdlib.h>
#include <string.h>

#define FIRST_MELODY_KEY 60
#define MS_MAX 1.0e9 /* either way; eleven days */

typedef struct state {
    note_script *n;
    double       ms;
    int          pedal, held, waits; /* waits: the chord is let go when the pedal comes up */
    uint8_t      kept[128];          /* keys let go while the pedal was down */
    uint8_t      down[128];
} state;

static bool add(state *s, uint8_t type, uint8_t pitch, uint16_t velocity)
{
    if (s->n->count == NOTE_SCRIPT_MAX)
        return false;
    sc_cmd *c = &s->n->cmd[s->n->count];
    memset(c, 0, sizeof *c);
    c->type = type;
    c->u.live.pitch = pitch;
    c->u.live.velocity = velocity;
    s->n->ms[s->n->count++] = s->ms;
    return true;
}

static bool release(state *s)
{
    if (!s->held)
        return true;
    if (s->pedal) {
        s->waits = 1;
        return true;
    }
    s->held = s->waits = 0;
    return add(s, SC_CMD_RELEASE_CHORD, 0, 0);
}

static bool pedal(state *s, int down)
{
    s->pedal = down;
    if (down)
        return true;
    for (int k = 0; k < 128; ++k)
        if (s->kept[k]) {
            s->kept[k] = 0;
            if (!add(s, SC_CMD_NOTE_OFF, (uint8_t)k, 0))
                return false;
        }
    return !s->waits || release(s);
}

static bool key(state *s, int k, int velocity)
{
    if (k < FIRST_MELODY_KEY) {
        s->n->chord_keys += velocity > 0;
        return true;
    }
    if (velocity) {
        s->down[k] = 1;
        s->kept[k] = 0;
        return add(s, SC_CMD_NOTE_ON, (uint8_t)k, (uint16_t)(velocity * 65535 / 127));
    }
    if (!s->down[k])
        return true;
    s->down[k] = 0;
    if (s->pedal) {
        s->kept[k] = 1;
        return true;
    }
    return add(s, SC_CMD_NOTE_OFF, (uint8_t)k, 0);
}

static bool all_go(state *s)
{
    s->pedal = 1; /* so that everything ends in one place */
    for (int k = 0; k < 128; ++k)
        if (s->down[k] && !key(s, k, 0))
            return false;
    return release(s) && pedal(s, 0);
}

static bool bytes(state *s, char *text)
{
    uint8_t status = 0, first = 0;
    int have = 0;
    for (char *t = strtok(text, " \t"); t; t = strtok(NULL, " \t")) {
        char *end;
        const unsigned long b = strtoul(t, &end, 16);
        if (*end || end - t != 2)
            return false;
        if (b >= 0xF8u)
            continue;
        if (b >= 0x80u) {
            status = b < 0xF0u ? (uint8_t)b : 0u;
            have = 0;
            continue;
        }
        const uint8_t what = status & 0xF0u;
        if (!status || what == 0xC0u || what == 0xD0u)
            continue;
        if (!have) {
            first = (uint8_t)b;
            have = 1;
            continue;
        }
        have = 0;
        if ((status & 0x0Fu) == 9u) /* pads */
            continue;
        bool ok = true;
        if (what == 0x90u || what == 0x80u)
            ok = key(s, first, what == 0x90u ? (int)b : 0);
        else if (what == 0xB0u && first == 64u)
            ok = pedal(s, b >= 64u);
        else if (what == 0xB0u && (first == 120u || first == 123u))
            ok = all_go(s);
        if (!ok)
            return false;
    }
    return true;
}

static bool event(state *s, char *text, char why[160])
{
    if (!strcmp(text, "gone"))
        return all_go(s);
    if (!strcmp(text, "release"))
        return release(s);
    if (!strcmp(text, "pedal down") || !strcmp(text, "pedal up"))
        return pedal(s, text[6] == 'd');
    if (!strncmp(text, "hold ", 5)) {
        sc_chord c;
        song_note bad;
        if (!song_chord_read(text + 5, &c, &bad)) {
            snprintf(why, 160, "%s", bad.text);
            return false;
        }
        s->held = 1;
        s->waits = 0;
        if (!add(s, SC_CMD_HOLD_CHORD, 0, 0))
            return false;
        sc_cmd *cmd = &s->n->cmd[s->n->count - 1];
        memset(&cmd->u, 0, sizeof cmd->u);
        memcpy(cmd->u.hold.h, c.h, sizeof cmd->u.hold.h);
        return true;
    }
    return bytes(s, text);
}

static bool blank(char c) { return c == ' ' || c == '\t' || !c; }

/* Reads a line and takes the comment and the blanks at its end away. 0: there is none; -1: too long. */
static int next_line(char *line, int size, FILE *f)
{
    bool comment = false;
    if (!fgets(line, size, f))
        return 0;
    const bool whole = strchr(line, '\n') != NULL;
    line[strcspn(line, "\r\n")] = 0;
    for (char *p = line; !comment && *p; ++p) { /* as in a song file: "#4" and "#11" belong to a chord */
        comment = *p == '#' && (p == line + strspn(line, " \t") || (blank(p[-1]) && blank(p[1])));
        if (comment)
            *p = 0;
    }
    for (size_t k = strlen(line); k > 0 && blank(line[k - 1]); --k)
        line[k - 1] = 0;
    bool more = false;
    for (int c; !whole && (c = fgetc(f)) != EOF && c != '\n';)
        more = true;
    return more && !comment ? -1 : 1;
}

bool note_script_read(note_script *n, FILE *f, char why[160])
{
    char line[256];
    static state s;
    memset(&s, 0, sizeof s);
    memset(n, 0, sizeof *n);
    s.n = n;
    double last = -MS_MAX;
    for (int number = 1, got; (got = next_line(line, sizeof line, f)) != 0; ++number) {
        char say[160] = "not an event, or too many of them";
        char *text = line + strspn(line, " \t"), *end;
        if (!*text)
            continue;
        s.ms = strtod(text, &end);
        const char *bad = got < 0 ? "the line is too long" : end == text || (*end != ' ' && *end != '\t') ? "a line starts with a time in ms"
                          : !(s.ms >= -MS_MAX && s.ms <= MS_MAX) ? "a time that cannot be" /* nan too */
                          : s.ms < last ? "the times go back" : NULL;
        if (!bad && !event(&s, end + strspn(end, " \t"), say))
            bad = say;
        if (bad) {
            char all[160];
            snprintf(all, sizeof all, "line %d: %.120s", number, bad);
            memcpy(why, all, sizeof all);
            return false;
        }
        last = s.ms;
    }
    return true;
}

static int64_t to_frame(const note_timing *t, double ms)
{
    const double f = ms * (double)t->rate / 1000.0;
    return t->zero + (int64_t)(f < 0.0 ? f - 0.5 : f + 0.5);
}

void note_script_time(note_script *n, const note_timing *t, const sc_song *song, uint8_t seat)
{
    int64_t known = 1; /* a chord is let go after it was known, never before */
    for (int i = 0; i < n->count; ++i) {
        sc_cmd *c = &n->cmd[i];
        int64_t at = to_frame(t, n->ms[i]);
        if (c->type == SC_CMD_HOLD_CHORD) {
            c->u.hold.pressed = at > 1 ? at : 1;
            c->u.hold.key_root = song->key_root;
            c->u.hold.key_mode = song->key_mode;
            c->u.hold.late_ms = t->late_ms;
            at = known = to_frame(t, n->ms[i] + t->settle_ms);
        } else if (c->type == SC_CMD_RELEASE_CHORD) {
            at = at > known ? at : known;
        } else {
            c->u.live.seat = seat;
        }
        c->frame = (uint64_t)(at > 1 ? at : 1);
    }
    for (int i = 1; i < n->count; ++i) { /* a chord's settling may take it past the notes after it */
        const sc_cmd c = n->cmd[i];
        const double ms = n->ms[i];
        int k = i;
        for (; k > 0 && n->cmd[k - 1].frame > c.frame; --k) {
            n->cmd[k] = n->cmd[k - 1];
            n->ms[k] = n->ms[k - 1];
        }
        n->cmd[k] = c;
        n->ms[k] = ms;
    }
}
