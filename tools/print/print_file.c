/* Prints as files. See print_file.h. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L /* fileno, fsync */
#endif
#include "print_file.h"

#include <errno.h>
#include <math.h>
#include <string.h>
#ifndef _WIN32
#include <unistd.h>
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
    default:                return 0;
    }
}

/* The same for a job, which may be one effect. */
static int job_shots(const print_job *j, uint8_t *shots)
{
    if (!print_job_shots(j->kind, shots))
        return 0;
    if (j->kind == PRINT_EFFECTS && j->effect)
        *shots = j->effect;
    return 1;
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

bool print_job_shots_plan(const print_job *j, const sc_song *song, uint32_t rate, sc_shots_plan *out)
{
    sc_song take;
    uint8_t kind = 0;
    if (!job_shots(j, &kind))
        return false;
    shots_song(j, song, &take);
    return sc_shots_plan_make(&take, kind, rate, out);
}

uint32_t print_job_files(const print_job *j, const sc_song *song, uint32_t rate)
{
    sc_shots_plan shots;
    return print_job_shots_plan(j, song, rate, &shots) ? shots.files : 1u;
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

void print_job_name(char out[SC_PRINT_NAME_MAX], const print_job *j, const sc_song *song,
                    uint32_t rate, const char *seat)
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
    if (job_shots(j, &kind)) {
        if (print_job_shots_plan(j, song, rate, &shots))
            name.slices = shots.slices / shots.files;
        name.seat = kind == SC_SHOTS_DRUMS ? "drum" : kind == SC_SHOTS_CHORDS ? "chrd"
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
    if (job_shots(j, &kind))
        return print_job_shots_plan(j, song, rate, &shots) ? shots.frames : 0;
    if (!sc_print_plan_make(song, &j->p, rate, &plan))
        return 0;
    if (j->cut_16ths && plan.loop_16ths) {
        const uint64_t cut = plan.loop_frames * j->cut_16ths / plan.loop_16ths;
        return cut < plan.frames ? cut : plan.frames;
    }
    return plan.frames * (j->kind == PRINT_SESSION ? j->takes : 1u);
}

uint64_t print_job_render(const print_job *j, sc_engine *e, const sc_song *song,
                          sc_print_sink sink, void *user)
{
    uint8_t kind = 0;
    if (job_shots(j, &kind)) {
        sc_song take;
        shots_song(j, song, &take);
        return sc_shots_render(e, &take, kind, sink, user);
    }
    return sc_print_session(e, song, &j->p, j->take, j->kind == PRINT_SESSION ? j->takes : 1u, sink,
                            user);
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
    const bool one_shots = job_shots(j, &kind) != 0;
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
    if (one_shots) {
        const unsigned n = print_job_shots_plan(j, song, rate, &shots) ? (unsigned)(shots.slices / shots.files) : 0;
        if (kind == SC_SHOTS_DRUMS) {
            add_count(&t, n, "slice, drum hits", "slices, drum hits");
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
