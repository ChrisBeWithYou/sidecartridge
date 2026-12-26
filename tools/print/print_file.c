/* Prints as files. See print_file.h. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L /* fileno, fsync */
#endif
#include "print_file.h"

#include <errno.h>
#include <math.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define make_dir(p) _mkdir(p)
#define drop_dir(p) _rmdir(p)
#else
#include <sys/stat.h>
#include <unistd.h>
#define make_dir(p) mkdir(p, 0777)
#define drop_dir(p) rmdir(p)
#endif

/* ---- WAV --------------------------------------------------------------------------- */

static void put_u16(unsigned char *p, unsigned v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
}

static void put_u32(unsigned char *p, unsigned long v)
{
    put_u16(p, (unsigned)(v & 0xfffful));
    put_u16(p + 2, (unsigned)((v >> 16) & 0xfffful));
}

static int write_header(FILE *f, unsigned rate, unsigned bits, unsigned long frames)
{
    unsigned char h[44];
    const unsigned frame_bytes = bits / 8u * 2u;
    const unsigned long data = frames * frame_bytes;
    memcpy(h, "RIFF", 4); put_u32(h + 4, 36ul + data);
    memcpy(h + 8, "WAVEfmt ", 8); put_u32(h + 16, 16);
    put_u16(h + 20, 1); put_u16(h + 22, 2);
    put_u32(h + 24, rate); put_u32(h + 28, (unsigned long)rate * frame_bytes);
    put_u16(h + 32, frame_bytes); put_u16(h + 34, bits);
    memcpy(h + 36, "data", 4); put_u32(h + 40, data);
    return fwrite(h, 1, sizeof h, f) == sizeof h ? 0 : -1;
}

/* To the nearest whole number, halves to the even one. Written out because the C library's
 * lrint is not among the few maths functions the application may use. */
static long nearest(double x)
{
    const double low = floor(x), over = x - low;
    const long n = (long)low;
    return over > 0.5 || (over == 0.5 && n % 2 != 0) ? n + 1 : n;
}

wav_result wav_open(wav_file *w, const char *path, unsigned rate, unsigned bits, int keep)
{
    memset(w, 0, sizeof *w);
    w->rate = rate;
    w->bits = bits;
    errno = 0;
    w->f = fopen(path, keep ? "wbx" : "wb");
    if (!w->f)
        return errno == EEXIST ? WAV_EXISTS : WAV_CANNOT_OPEN;
    w->failed = write_header(w->f, rate, bits, 0) != 0;
    return WAV_OK;
}

bool wav_put(void *wav, const float *x, uint32_t frames)
{
    wav_file *w = wav;
    unsigned char b[2u * WAV_BLOCK * 3u];
    size_t n = 0;
    for (uint32_t i = 0; i < 2u * frames; ++i) {
        float v = x[i];
        const float a = v < 0.0f ? -v : v;
        if (a > w->peak) w->peak = a;
        if (v > 1.0f) v = 1.0f;
        if (v < -1.0f) v = -1.0f;
        if (w->bits == 16) {
            const long q = nearest((double)(v * 32767.0f));
            put_u16(b + n, (unsigned)q & 0xffffu);
            n += 2;
        } else {
            const unsigned long q = (unsigned long)nearest((double)v * 8388607.0);
            put_u16(b + n, (unsigned)(q & 0xfffful));
            b[n + 2] = (unsigned char)(q >> 16);
            n += 3;
        }
    }
    w->failed = w->failed || fwrite(b, 1, n, w->f) != n;
    w->frames += frames;
    return !w->failed;
}

int wav_close(wav_file *w)
{
    if (!w->f)
        return -1;
    w->failed = w->failed || fseek(w->f, 0, SEEK_SET) != 0 ||
                write_header(w->f, w->rate, w->bits, w->frames) != 0 || fflush(w->f) != 0;
#ifndef _WIN32
    /* onto the card now: a handheld is often just switched off */
    w->failed = w->failed || (fsync(fileno(w->f)) != 0 && errno != EINVAL);
#endif
    if (fclose(w->f) != 0)
        w->failed = 1;
    w->f = NULL;
    return w->failed ? -1 : 0;
}

/* ---- Jobs --------------------------------------------------------------------------- */

int print_job_shots(print_kind kind, uint8_t *shots)
{
    switch (kind) {
    case PRINT_DRUM_SHOTS:  *shots = SC_SHOTS_DRUMS; return 1;
    case PRINT_CHORD_SHOTS: *shots = SC_SHOTS_CHORDS; return 1;
    case PRINT_LEAD_NOTES:  *shots = SC_SHOTS_LEAD_NOTES; return 1;
    case PRINT_CHORD_NOTES: *shots = SC_SHOTS_CHORD_NOTES; return 1;
    case PRINT_EFFECTS:     *shots = SC_SHOTS_EFFECTS; return 1;
    case PRINT_EFFECT_BARS: *shots = SC_SHOTS_TIMED; return 1;
    case PRINT_PERC_SHOTS:  *shots = SC_SHOTS_PERC; return 1;
    default:                return 0;
    }
}

/* Chord notes stay a file per chord: they could be 256. */
static bool apart(const print_job *j)
{
    uint8_t shots;
    return j->apart && print_job_shots(j->kind, &shots) && shots != SC_SHOTS_CHORD_NOTES;
}

/* The effects are two sets, one after the other, because their slices differ in length. */
static uint32_t job_sets(const print_job *j) { return j->kind == PRINT_EFFECTS && !j->effect ? 2u : 1u; }

static uint8_t set_kind(const print_job *j, uint32_t set)
{
    uint8_t shots = SC_SHOTS_COUNT;
    (void)print_job_shots(j->kind, &shots);
    return j->kind != PRINT_EFFECTS ? shots : j->effect ? j->effect : set ? (uint8_t)SC_SHOTS_TIMED : shots;
}

/* What an effect print is called: "fx", "rise", or the effect. */
static const char *effect_word(uint8_t kind)
{
    if (kind == SC_SHOTS_EFFECTS)
        return "fx";
    if (kind == SC_SHOTS_TIMED)
        return "rise";
    for (int e = 0; e < SC_ENGINE_COUNT; ++e)
        if (sc_fx_name((uint8_t)e, kind))
            return sc_fx_name((uint8_t)e, kind);
    return NULL;
}

/* The one-shots of the job's take, which has chords voiced in its own way. */
static void shots_song(const print_job *j, const sc_song *song, sc_song *out)
{
    *out = *song;
    sc_song_set_take(out, j->take);
}

static bool set_plan(const print_job *j, uint32_t set, const sc_song *song, uint32_t rate, sc_shots_plan *out)
{
    sc_song take;
    shots_song(j, song, &take);
    if (!sc_shots_plan_make(&take, set_kind(j, set), rate, out))
        return false;
    if (apart(j) && j->kind == PRINT_LEAD_NOTES && j->note) {
        out->slices = out->hits = 1;
        out->frames = out->slice_frames;
    }
    return true;
}

static uint32_t set_files(const print_job *j, const sc_shots_plan *p) { return apart(j) ? p->hits : p->files; }

/* The set the job's file is of, and its place in it. */
static uint32_t file_set(const print_job *j, const sc_song *song, uint32_t rate, uint32_t *place)
{
    sc_shots_plan p;
    *place = j->file;
    if (job_sets(j) < 2u || !set_plan(j, 0, song, rate, &p) || j->file < set_files(j, &p))
        return 0;
    *place -= set_files(j, &p);
    return 1;
}

bool print_job_shots_plan(const print_job *j, const sc_song *song, uint32_t rate, sc_shots_plan *out)
{
    uint8_t kind;
    uint32_t place;
    return print_job_shots(j->kind, &kind) && set_plan(j, file_set(j, song, rate, &place), song, rate, out);
}

uint32_t print_job_files(const print_job *j, const sc_song *song, uint32_t rate)
{
    sc_shots_plan shots;
    uint8_t kind;
    uint32_t n = 0;
    if (!print_job_shots(j->kind, &kind))
        return 1;
    for (uint32_t set = 0; set < job_sets(j); ++set)
        if (set_plan(j, set, song, rate, &shots))
            n += set_files(j, &shots);
    return n || apart(j) ? n : 1u;
}

/* The symbol of the chord the job's file is for. Returns its slot; -1: it is not for one chord. */
static int file_chord(const print_job *j, const sc_song *song, char sym[SC_SYMBOL_MAX])
{
    uint8_t pitch[SC_SHOTS_NOTES_MAX];
    int slot = -1;
    if (j->kind == PRINT_CHORD_NOTES && sc_shots_notes(song, SC_SHOTS_CHORD_NOTES, j->file, pitch, &slot) > 0)
        sc_chord_symbol(&song->chords[slot], song->key_root, song->key_mode, SC_SYMBOL_FULL, sym, NULL);
    return slot;
}

/* How long the whole file is, a ringing end not counted. */
static uint32_t file_16ths(const print_job *j, const sc_print_plan *plan)
{
    if (j->cut_16ths)
        return j->cut_16ths;
    return plan->loop_16ths * plan->loops * (j->kind == PRINT_SESSION ? j->takes : 1u);
}

/* A sound's name in its folder. */
static void sound_name(char out[SC_PRINT_NAME_MAX], const print_job *j, const sc_song *song, uint32_t rate)
{
    char all[SC_PRINT_NAME_MAX], word[PRINT_SOUND_LEN + 1];
    sc_print_name name;
    sc_song take;
    uint32_t place;
    const uint8_t kind = set_kind(j, file_set(j, song, rate, &place));
    shots_song(j, song, &take);
    memset(&name, 0, sizeof name);
    name.style = "x";
    name.tempo_bpm = song->tempo_bpm;
    name.key_root = song->key_root;
    name.key_mode = song->key_mode;
    name.take = -1;
    sc_print_name_make(all, &name);
    const char *const rest = all + 1; /* "_90_Cmin", at most ten */
    if (!sc_shots_word(&take, kind, place, j->note, word, (size_t)(PRINT_SOUND_LEN + 1 - 3 - (int)strlen(rest))))
        snprintf(word, sizeof word, "sound");
    snprintf(out, SC_PRINT_NAME_MAX, "%02u-%.17s%.11s", (unsigned)(j->file + 1u) % 100u, word, rest);
}

static void set_name(char out[SC_PRINT_NAME_MAX], const print_job *j, const sc_song *song, uint32_t rate,
                     const char *seat);

void print_job_name(char out[SC_PRINT_NAME_MAX], const print_job *j, const sc_song *song, uint32_t rate,
                    const char *seat)
{
    if (apart(j))
        sound_name(out, j, song, rate);
    else
        set_name(out, j, song, rate, seat);
}

/* The name of a file, or of the folder of a print with apart. */
static void set_name(char out[SC_PRINT_NAME_MAX], const print_job *j, const sc_song *song, uint32_t rate,
                     const char *seat)
{
    sc_print_name name;
    sc_print_plan plan;
    sc_shots_plan shots;
    uint8_t kind = 0;
    char sym[SC_SYMBOL_MAX];
    memset(&name, 0, sizeof name);
    name.style = j->style;
    name.tempo_bpm = song->tempo_bpm;
    name.key_root = song->key_root;
    name.key_mode = song->key_mode;
    name.seat = seat;
    name.hand = j->hand != 0;
    name.take = j->take > 0 ? (int32_t)j->take : -1;
    if (print_job_shots(j->kind, &kind)) {
        uint32_t place;
        const uint32_t set = file_set(j, song, rate, &place);
        kind = set_kind(j, set);
        if (!apart(j) && set_plan(j, set, song, rate, &shots))
            name.slices = shots.slices / shots.files;
        name.seat = kind == SC_SHOTS_DRUMS ? "drum" : kind == SC_SHOTS_PERC ? "perc" : kind == SC_SHOTS_CHORDS ? "chrd"
                    : kind == SC_SHOTS_LEAD_NOTES ? "lead" : effect_word(kind);
        if (j->effect)
            name.slices = 0;
        const int slot = file_chord(j, song, sym);
        if (slot >= 0) {
            name.chord = sym;
            name.place = (uint32_t)slot + 1u;
        }
        if (kind != SC_SHOTS_CHORDS && !song->tape && !song->vinyl)
            name.take = -1; /* every take has the same drums and the same notes */
    } else {
        const uint32_t bars16 = sc_print_plan_make(song, &j->p, rate, &plan) ? file_16ths(j, &plan) : 0;
        name.bars = bars16 % 16u == 0 && bars16 < 16u * 1000u ? bars16 / 16u : 0; /* three digits fit */
        if (j->kind == PRINT_CHOP && !j->cut_16ths)
            name.slices = j->p.regions;
        if (j->kind == PRINT_SESSION) {
            name.slices = j->takes;
            name.seat = "takes"; /* not to be taken for a chop print with as many regions */
            name.take = -1;
        }
    }
    sc_print_name_make(out, &name);
}

uint64_t print_job_frames(const print_job *j, const sc_song *song, uint32_t rate)
{
    sc_print_plan plan;
    sc_shots_plan shots;
    uint8_t kind = 0;
    if (print_job_shots(j->kind, &kind)) {
        uint64_t n = 0;
        for (uint32_t set = 0; set < job_sets(j); ++set)
            if (set_plan(j, set, song, rate, &shots))
                n += apart(j) ? shots.hits * shots.slice_frames : shots.frames;
        return n;
    }
    if (!sc_print_plan_make(song, &j->p, rate, &plan))
        return 0;
    if (j->cut_16ths && plan.loop_16ths) {
        const uint64_t cut = plan.loop_frames * j->cut_16ths / plan.loop_16ths;
        return cut < plan.frames ? cut : plan.frames;
    }
    return plan.frames * (j->kind == PRINT_SESSION ? j->takes : 1u);
}

/* Between the engine and the caller: tells it where a file begins. */
typedef struct split {
    print_begin   begin;
    sc_print_sink sink;
    void         *user;
    uint32_t      file, files;
    uint64_t      each, at;    /* frames of a file of this set, 0: each its own; how far into one */
    bool          stopped;
} split;

static bool split_begin(split *s)
{
    s->stopped = s->stopped || (s->begin && !s->begin(s->user, s->file++, s->files));
    return !s->stopped;
}

static bool split_apart(void *user, uint32_t number, uint32_t of)
{
    (void)number;
    (void)of;
    return split_begin(user);
}

static bool split_put(void *user, const float *x, uint32_t n)
{
    split *s = user;
    if (s->each) { /* files of equal length */
        if (n && s->at == 0 && !split_begin(s))
            return false;
        s->at = s->at + n < s->each ? s->at + n : 0;
    }
    s->stopped = s->stopped || !s->sink(s->user, x, n);
    return !s->stopped;
}

uint64_t print_job_render(const print_job *j, sc_engine *e, const sc_song *song, uint32_t rate,
                          print_begin begin, sc_print_sink sink, void *user)
{
    split s = { begin, sink, user, 0, print_job_files(j, song, rate), UINT64_MAX, 0, false };
    uint8_t kind = 0;
    if (!print_job_shots(j->kind, &kind))
        return sc_print_session(e, song, &j->p, j->take, j->kind == PRINT_SESSION ? j->takes : 1u, split_put, &s);
    sc_song take;
    uint64_t n = 0;
    shots_song(j, song, &take);
    for (uint32_t set = 0; set < job_sets(j) && !s.stopped; ++set) {
        sc_shots_plan p;
        if (!set_plan(j, set, song, rate, &p) || !p.slices)
            continue;
        s.each = apart(j) ? 0 : p.frames / p.files;
        if (apart(j))
            n += sc_shots_render_apart(e, &take, set_kind(j, set), j->kind == PRINT_LEAD_NOTES ? j->note : 0, split_apart,
                                       split_put, &s);
        else
            n += sc_shots_render(e, &take, set_kind(j, set), split_put, &s);
    }
    return n;
}

/* ---- Folders -------------------------------------------------------------------------- */

int print_make_dir(const char *path)
{
    errno = 0;
    return make_dir(path) == 0 ? 0 : errno == EEXIST ? 1 : -1;
}

void print_folders_name(print_folders *f, const print_job *j, const sc_song *song, uint32_t rate, int counter)
{
    char base[SC_PRINT_NAME_MAX], part[16] = "", count[8] = "";
    print_job first = *j;
    first.file = 0;
    set_name(base, &first, song, rate, NULL);
    f->files = print_job_files(j, song, rate);
    f->n = (int)((f->files + PRINT_FOLDER_FILES - 1u) / PRINT_FOLDER_FILES);
    if (f->n > PRINT_FOLDERS_MAX)
        f->n = PRINT_FOLDERS_MAX;
    if (counter > 1)
        snprintf(count, sizeof count, "-%d", counter % 1000);
    for (int i = 0; i < f->n; ++i) {
        const unsigned from = (unsigned)i * PRINT_FOLDER_FILES, to = from + PRINT_FOLDER_FILES;
        if (f->n > 1)
            snprintf(part, sizeof part, "_%u-%u", from + 1u, to < f->files ? to : (unsigned)f->files);
        snprintf(f->name[i], sizeof f->name[i], "%s%s%s", base, part, count);
    }
}

bool print_folders_make(print_folders *f, const char *dir, const print_job *j, const sc_song *song, uint32_t rate)
{
    char path[1024];
    for (int counter = 1; counter < 1000; ++counter) {
        int made = 0, how = 0;
        print_folders_name(f, j, song, rate, counter);
        for (; made < f->n && how == 0; made += how == 0) {
            const int k = snprintf(path, sizeof path, "%s/%s", dir, f->name[made]);
            how = k < 0 || (size_t)k >= sizeof path ? -1 : print_make_dir(path);
        }
        if (made == f->n)
            return f->n > 0;
        f->n = made; /* one is taken: back to the start with the next counter */
        print_folders_remove(f, dir);
        if (how < 0)
            return false;
    }
    return false;
}

void print_folders_remove(const print_folders *f, const char *dir)
{
    char path[1024];
    for (int i = 0; i < f->n; ++i) {
        snprintf(path, sizeof path, "%s/%s", dir, f->name[i]);
        (void)drop_dir(path);
    }
}

/* ---- Notes --------------------------------------------------------------------------- */

typedef struct note_text { char *s; size_t n, cap; } note_text;

static void add(note_text *t, const char *s)
{
    const size_t k = strlen(s);
    if (t->n + k >= t->cap)
        return;
    memcpy(t->s + t->n, s, k + 1);
    t->n += k;
}

static void add_count(note_text *t, unsigned n, const char *one, const char *more)
{
    char s[64];
    snprintf(s, sizeof s, " | %u %s", n, n == 1 ? one : more);
    add(t, s);
}

/* What is in the folder the job's file is in. */
static void folder_note(note_text *t, const print_job *j, const sc_song *song, uint32_t rate)
{
    static const char *const what[PRINT_KINDS] = { [PRINT_DRUM_SHOTS] = "drum hits", [PRINT_CHORD_SHOTS] = "chord hits",
        [PRINT_LEAD_NOTES] = "lead notes", [PRINT_EFFECTS] = "effect hits", [PRINT_EFFECT_BARS] = "riser and fall",
        [PRINT_PERC_SHOTS] = "percussion hits" };
    const uint32_t files = print_job_files(j, song, rate), from = j->file / PRINT_FOLDER_FILES * PRINT_FOLDER_FILES;
    const uint32_t n = files - from < PRINT_FOLDER_FILES ? files - from : PRINT_FOLDER_FILES;
    char line[64], word[24], sym[SC_SYMBOL_MAX];
    snprintf(line, sizeof line, " | %u %s, %s", (unsigned)n, n == 1u ? "file" : "files", what[j->kind] ? what[j->kind] : "sounds");
    add(t, line);
    if (j->kind != PRINT_EFFECTS || j->effect)
        return;
    for (uint32_t k = 0; sc_shots_word(song, SC_SHOTS_EFFECTS, k, 0, word, sizeof word) > 0; ++k)
        for (int i = 0; i < song->chord_count && !strcmp(word, "sparkle"); ++i)
            if (song->chords[i].length_16ths > 0) {
                sc_chord_symbol(&song->chords[i], song->key_root, song->key_mode, SC_SYMBOL_GRID, sym, NULL);
                add(t, ", sparkle on ");
                add(t, sym);
                return;
            }
}

size_t print_job_note(char *out, size_t cap, const print_job *j, const sc_song *song, uint32_t rate,
                      const char *seat, const char *file)
{
    static const char *const mode[SC_MODE_COUNT] = { "major", "minor", "dorian", "mixolydian", "phrygian", "lydian",
                                                     "harmonic minor", "melodic minor", "locrian" };
    note_text t = { out, 0, cap };
    char sym[SC_SYMBOL_MAX], line[80];
    sc_print_plan plan;
    sc_shots_plan shots;
    sc_slot root;
    sc_chord tonic;
    uint8_t kind = 0;
    const bool one_shots = print_job_shots(j->kind, &kind) != 0;
    if (one_shots) {
        uint32_t place;
        kind = set_kind(j, file_set(j, song, rate, &place));
    }
    memset(&plan, 0, sizeof plan);
    const bool planned = !one_shots && sc_print_plan_make(song, &j->p, rate, &plan);
    if (cap)
        out[0] = 0;
    add(&t, file);
    add(&t, " |");
    if (j->by_hand && *j->by_hand) {
        add(&t, " by hand: ");
        add(&t, j->by_hand);
        add(&t, " | written:");
    }
    for (int i = 0; i < song->chord_count; ++i) {
        sc_chord_symbol(&song->chords[i], song->key_root, song->key_mode, SC_SYMBOL_GRID, sym, NULL);
        add(&t, " ");
        add(&t, sym);
    }
    if (!song->chord_count)
        add(&t, " no chords");

    memset(&root, 0, sizeof root); /* the name of a major chord is that of its root */
    memset(&tonic, 0, sizeof tonic);
    root.triad_explicit = 1;
    root.triad = SC_TRIAD_MAJ;
    sc_slot_pack(tonic.h, &root);
    sc_chord_symbol(&tonic, song->key_root, song->key_mode, SC_SYMBOL_FULL, sym, NULL);
    snprintf(line, sizeof line, " | %s %s | %.7g BPM", sym, mode[song->key_mode < SC_MODE_COUNT ? song->key_mode : 0],
             (double)(planned ? plan.tempo_bpm : song->tempo_bpm));
    add(&t, line);
    if (one_shots && apart(j)) {
        folder_note(&t, j, song, rate);
    } else if (one_shots) {
        const unsigned n = print_job_shots_plan(j, song, rate, &shots) ? (unsigned)(shots.slices / shots.files) : 0;
        if (kind == SC_SHOTS_DRUMS) {
            add_count(&t, n, "slice, drum hits", "slices, drum hits");
        } else if (kind == SC_SHOTS_PERC) {
            add_count(&t, n, "slice, percussion hits", "slices, percussion hits");
        } else if (kind == SC_SHOTS_CHORDS) {
            add_count(&t, n, "slice, chord hits", "slices, chord hits");
        } else if (kind == SC_SHOTS_LEAD_NOTES) {
            add_count(&t, n, "slice, lead notes", "slices, lead notes");
        } else if (kind == SC_SHOTS_EFFECTS) {
            add_count(&t, n, "slice, effect hits", "slices, effect hits");
        } else if (kind == SC_SHOTS_TIMED) {
            add_count(&t, n, "slice, riser and fall", "slices, riser and fall");
        } else if (kind != SC_SHOTS_CHORD_NOTES) {
            add(&t, " | one ");
            for (const char *c = effect_word(kind); c && *c; ++c) {
                const char one[2] = { (char)(*c + ('a' - 'A')), 0 };
                add(&t, one);
            }
        } else {
            const int slot = file_chord(j, song, sym);
            add_count(&t, n, "slice, notes for ", "slices, notes for ");
            add(&t, slot >= 0 ? sym : "no chord");
            snprintf(line, sizeof line, ", chord %d", slot + 1);
            if (slot >= 0)
                add(&t, line);
        }
    } else if (planned) {
        const uint32_t n16 = file_16ths(j, &plan);
        snprintf(line, sizeof line, " | %.6g %s", n16 / 16.0, n16 == 16 ? "bar" : "bars");
        add(&t, line);
        if (j->cut_16ths)
            add(&t, " | stopped there");
        else if (j->kind == PRINT_SESSION)
            add_count(&t, j->takes, "take", "takes");
        else
            add_count(&t, plan.loops, "loop", "loops");
        if (j->p.regions > 1 && !j->cut_16ths)
            add_count(&t, j->p.regions, "slice", "slices");
    }
    if (j->take > 0) {
        snprintf(line, sizeof line, " | take %u", (unsigned)j->take);
        add(&t, line);
    }
    if (seat) {
        snprintf(line, sizeof line, " | only %s", seat);
        add(&t, line);
    }
    return t.n;
}

void print_hand_add(print_hand *h, const sc_held_chord *c, uint32_t beat)
{
    char sym[SC_SYMBOL_MAX] = "loop", s[SC_SYMBOL_MAX + 24];
    sc_chord k;
    if (++h->n > PRINT_HAND_MAX) { /* the count at the end is written over */
        char *more = strstr(h->s, " and ");
        snprintf(s, sizeof s, " and %d more", h->n - PRINT_HAND_MAX);
        if (more)
            *more = 0;
    } else {
        if (c) {
            memset(&k, 0, sizeof k);
            memcpy(k.h, c->h, sizeof k.h);
            sc_chord_symbol(&k, c->key_root, c->key_mode, SC_SYMBOL_GRID, sym, NULL);
        }
        snprintf(s, sizeof s, "%s%s %u.%u", h->n > 1 ? ", " : "", sym, (unsigned)(beat / 4u) + 1u, (unsigned)(beat % 4u) + 1u);
    }
    note_text t = { h->s, strlen(h->s), sizeof h->s };
    add(&t, s);
}

bool print_note_add(const char *dir, const char *line, bool create)
{
    char path[1024], text[PRINT_NOTE_MAX + 2];
    const int k = snprintf(path, sizeof path, "%s/%s", dir, PRINT_NOTES);
    if (k < 0 || (size_t)k >= sizeof path)
        return false;
    int last = 0x0A;
    FILE *f = fopen(path, "rb");
    if (f) {
        if (fseek(f, -1, SEEK_END) == 0)
            last = fgetc(f);
        fclose(f);
    } else if (errno != ENOENT) { /* it is there and cannot be read: how its last line ends is not known */
        return false;
    } else if (!create) {
        return true;
    }
    const int n = snprintf(text, sizeof text, "%s%s\n", last == 0x0A ? "" : "\n", line);
    if (n < 0 || (size_t)n >= sizeof text)
        return false;
    f = fopen(path, "ab");
    if (!f)
        return false;
    bool ok = fwrite(text, 1, (size_t)n, f) == (size_t)n && fflush(f) == 0;
#ifndef _WIN32
    ok = ok && (fsync(fileno(f)) == 0 || errno == EINVAL);
#endif
    return fclose(f) == 0 && ok;
}
